#include "clipboardstart.h"
#include "httpclipboardtransport.h"

#include "backend/identitymanager.h"
#include "backend/nvhttp.h"

#include <QElapsedTimer>
#include <QLoggingCategory>
#include <QMutex>
#include <QProcess>
#include <QSslServer>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>

using Reply = ClipboardTransport::Reply;
using Status = ClipboardTransport::Status;

// The parts of the app that NvHTTP needs, without its settings and keys

// Not a global variable, because Qt's TLS support needs the application object
static QSslConfiguration& clientConfig()
{
    static QSslConfiguration config;
    return config;
}

IdentityManager::IdentityManager() {}
IdentityManager* IdentityManager::get()
{
    static IdentityManager identityManager;
    return &identityManager;
}
QString IdentityManager::getUniqueId() { return "0"; }
QSslConfiguration IdentityManager::getSslConfig() { return clientConfig(); }
extern "C" const char* LiGetLaunchUrlQueryParameters() { return ""; }

namespace {

QMutex s_LogLock;
QString s_Log;

void logHandler(QtMsgType, const QMessageLogContext&, const QString& message)
{
    QMutexLocker locker(&s_LogLock);
    s_Log += message + '\n';
}

class FakeServer : public QSslServer
{
public:
    FakeServer()
    {
        connect(this, &QTcpServer::pendingConnectionAvailable, this, [this]() {
            QTcpSocket* socket = nextPendingConnection();
            if (!socket) {
                return;
            }
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                request += socket->readAll();
                const qsizetype headerEnd = request.indexOf("\r\n\r\n");
                if (headerEnd < 0) {
                    return;
                }
                static const QRegularExpression length("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption);
                const int bodySize = length.match(request.left(headerEnd)).captured(1).toInt();
                if (request.size() < headerEnd + 4 + bodySize) {
                    return;
                }
                requests++;
                if (!response.isEmpty()) {
                    socket->write(response);
                    if (close) {
                        socket->disconnectFromHost();
                    }
                }
            });
        });
    }

    // Like Simple-Web-Server
    void respond(const char* status, const QByteArray& body)
    {
        request.clear();
        requests = 0;
        response = QByteArray("HTTP/1.1 ") + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        close = false;
    }

    QByteArray request;
    QByteArray response;
    bool close = false;
    std::atomic<int> requests { 0 };
};

}

class TransportTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_Dir;
    FakeServer m_Server;
    QSslCertificate m_Certificate, m_OtherCertificate;

    bool createCertificate(const QString& name, QSslCertificate& certificate, QSslKey& key)
    {
        const QString keyPath = m_Dir.filePath(name + ".key"), certPath = m_Dir.filePath(name + ".crt");
        QProcess::execute("openssl", { "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=" + name,
                                       "-addext", "subjectAltName=IP:127.0.0.1", "-keyout", keyPath, "-out", certPath,
                                       "-quiet" });
        QFile keyFile(keyPath), certFile(certPath);
        if (!keyFile.open(QIODevice::ReadOnly) || !certFile.open(QIODevice::ReadOnly)) {
            return false;
        }
        key = QSslKey(keyFile.readAll(), QSsl::Rsa);
        certificate = QSslCertificate(certFile.readAll());
        return !key.isNull() && !certificate.isNull();
    }

    NvAddress address() const { return NvAddress(QHostAddress(QHostAddress::LocalHost), 1); }

    std::shared_ptr<HttpClipboardTransport> transport(const QSslCertificate& pinned)
    {
        return std::make_shared<HttpClipboardTransport>(address(), m_Server.serverPort(), pinned);
    }

    std::shared_ptr<HttpClipboardTransport> transport() { return transport(m_Certificate); }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable("openssl").isEmpty()) {
            QSKIP("Needs the openssl tool");
        }

        QSslKey key, otherKey;
        QVERIFY(createCertificate("host", m_Certificate, key));
        QVERIFY(createCertificate("other", m_OtherCertificate, otherKey));

        QSslConfiguration serverConfig = QSslConfiguration::defaultConfiguration();
        serverConfig.setLocalCertificate(m_Certificate);
        serverConfig.setPrivateKey(key);
        m_Server.setSslConfiguration(serverConfig);
        QVERIFY(m_Server.listen(QHostAddress::LocalHost));
    }

    void init() { clientConfig() = QSslConfiguration::defaultConfiguration(); }

    void exactBytes()
    {
        const QByteArray body = QByteArray("h\xC3\xA9 \xF0\x9F\x98\x80\r\nx\n") + QByteArray("\0\xFF", 2);

        m_Server.respond("200 OK", body);
        Reply reply = transport()->get();
        QCOMPARE(reply.status, Status::Ok);
        QCOMPARE(reply.body, body);
        QVERIFY(m_Server.request.startsWith("GET /actions/clipboard?type=text HTTP/1.1\r\n"));

        m_Server.respond("200 OK", "");
        reply = transport()->post(body);
        QCOMPARE(reply.status, Status::Ok);
        QVERIFY(reply.body.isEmpty());
        QVERIFY(m_Server.request.startsWith("POST /actions/clipboard?type=text HTTP/1.1\r\n"));
        QVERIFY(m_Server.request.endsWith("\r\n\r\n" + body));
        QVERIFY(m_Server.request.toLower().contains("content-type: text/plain"));

        // An empty clipboard
        reply = transport()->get();
        QCOMPARE(reply.status, Status::Ok);
    }

    void refusals()
    {
        // Apollo sends 401 without WWW-Authenticate, and Qt must not wait for a password
        const char* const statuses[] = { "400 Bad Request", "401 Unauthorized", "403 Forbidden", "404 Not Found" };
        for (const char* status : statuses) {
            for (const bool post : { false, true }) {
                m_Server.respond(status, "");
                m_Server.close = true;
                const Reply reply = post ? transport()->post("text") : transport()->get();
                QCOMPARE(reply.status, QByteArray(status).startsWith("404") ? Status::Unknown : Status::Denied);
                QCOMPARE(m_Server.requests, 1);
            }
        }
    }

    void failures()
    {
        // Apollo writes a second response after a 500
        m_Server.respond("500 Internal Server Error", "");
        m_Server.response += "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n";
        m_Server.close = true;
        QCOMPARE(transport()->post("text").status, Status::Failed);

        // A redirect isn't followed
        m_Server.respond("307 Temporary Redirect", "elsewhere");
        m_Server.response.replace("\r\n\r\n", "\r\nLocation: /elsewhere\r\n\r\n");
        const Reply reply = transport()->post("text");
        QCOMPARE(reply.status, Status::Failed);
        QVERIFY(reply.body.isEmpty());
        QCOMPARE(m_Server.requests, 1);

        // The connection ends early
        m_Server.respond("200 OK", "text");
        m_Server.response.chop(2);
        m_Server.close = true;
        QCOMPARE(transport()->get().status, Status::Failed);

        // Nobody listens
        HttpClipboardTransport nobody(address(), 1, m_Certificate);
        QCOMPARE(nobody.get().status, Status::Failed);
    }

    void sizeLimit()
    {
        constexpr int MAX = ClipboardSync::MAX_TRANSFER_BYTES;

        m_Server.respond("200 OK", QByteArray(MAX, 'x'));
        QCOMPARE(transport()->get().body.size(), MAX);

        m_Server.respond("200 OK", QByteArray(MAX + 1, 'x'));
        QCOMPARE(transport()->get().status, Status::TooLarge);

        // Stops during the download: this one never ends
        m_Server.response = "HTTP/1.1 200 OK\r\n\r\n" + QByteArray(2 * MAX, 'x');
        QElapsedTimer timer;
        timer.start();
        const Reply reply = transport()->get();
        QCOMPARE(reply.status, Status::TooLarge);
        QVERIFY(reply.body.isEmpty());
        QVERIFY(timer.elapsed() < 3000);
    }

    void wrongCertificate()
    {
        m_Server.respond("200 OK", "");
        QCOMPARE(transport(m_OtherCertificate)->post("text").status, Status::Failed);
        QCOMPARE(m_Server.requests, 0);

        // Not even if the system trusts it, where NvHTTP alone would accept it
        clientConfig().setCaCertificates({ m_Certificate });
        QCOMPARE(transport(m_OtherCertificate)->post("text").status, Status::Failed);
        QCOMPARE(m_Server.requests, 0);
        QVERIFY(m_Server.request.isEmpty());

        QCOMPARE(transport()->post("text").status, Status::Ok);
        QCOMPARE(m_Server.requests, 1);
    }

    void cancelling()
    {
        // During a request, from another thread
        m_Server.respond("200 OK", "");
        m_Server.response.clear();
        auto slow = transport();
        Reply reply { Status::Ok, "x" };
        std::unique_ptr<QThread> thread(QThread::create([&]() { reply = slow->post("text"); }));
        thread->start();
        QTRY_COMPARE(m_Server.requests, 1);
        QElapsedTimer timer;
        timer.start();
        slow->cancel();
        QVERIFY(timer.elapsed() < 100);
        QVERIFY(thread->wait(1000));
        QCOMPARE(reply.status, Status::Failed);

        // Before a request
        m_Server.respond("200 OK", "");
        QCOMPARE(slow->post("text").status, Status::Failed);
        QCOMPARE(m_Server.requests, 0);
    }

    // The contents must not reach a log, whatever happens and however much is logged
    void nothingInTheLog()
    {
        const QByteArray secret = "hunter2";
        QLoggingCategory::setFilterRules("*=true");
        s_Log.clear();
        const auto oldHandler = qInstallMessageHandler(logHandler);

        QStringList errors;
        const char* const statuses[] = { "200 OK", "400 Bad Request", "401 Unauthorized", "403 Forbidden", "404 Not Found",
                                         "500 Internal Server Error", "302 Found" };
        for (const char* status : statuses) {
            for (const bool brokenReply : { false, true }) {
                m_Server.respond(status, secret + "<html>");
                if (brokenReply) {
                    m_Server.response.chop(2);
                    m_Server.close = true;
                }

                transport()->get();
                transport()->post(secret);

                // The levels that we don't use
                for (const auto level : { NvHTTP::NVLL_ERROR, NvHTTP::NVLL_VERBOSE }) {
                    for (const QByteArray* body : { static_cast<const QByteArray*>(nullptr), &secret }) {
                        try {
                            NvHTTP http(address(), m_Server.serverPort(), m_Certificate, true);
                            QUrl url(http.m_BaseUrlHttps);
                            url.setPath("/actions/clipboard");
                            http.openConnectionToByteArray(url, body, "text/plain", 5000, level);
                        } catch (const std::exception& e) {
                            errors += e.what();
                        }
                    }
                }
            }
        }

        qInstallMessageHandler(oldHandler);
        QLoggingCategory::setFilterRules(QString());

        QVERIFY(s_Log.contains("Executing request:"));
        QVERIFY(s_Log.contains("Clipboard sync: the host refused to take text (HTTP 401)"));
        QVERIFY(!s_Log.contains(secret));
        QVERIFY(!errors.isEmpty());
        QVERIFY(!errors.join('\n').contains(secret));
    }

    void failuresAreLoggedOnce()
    {
        s_Log.clear();
        const auto oldHandler = qInstallMessageHandler(logHandler);
        HttpClipboardTransport nobody(address(), 1, m_Certificate);
        for (int i = 0; i < 3; i++) {
            nobody.get();
        }
        qInstallMessageHandler(oldHandler);
        QCOMPARE(s_Log.count("Clipboard sync"), 1);
    }

    void permissions()
    {
        const quint32 set = ApolloHost::PERM_CLIPBOARD_SET, read = ApolloHost::PERM_CLIPBOARD_READ;
        struct { quint32 permissions; bool confirmed, canSend, canFetch; } const cases[] = {
            { set | read | ApolloHost::PERM_VIEW, true, true, true },
            { set | read | ApolloHost::PERM_LAUNCH, true, true, true },
            { set | ApolloHost::PERM_VIEW, true, true, false },
            { read | ApolloHost::PERM_VIEW, true, false, true },
            { set | read | ApolloHost::PERM_LIST, true, false, false },
            { ApolloHost::PERM_VIEW | ApolloHost::PERM_LAUNCH, true, false, false },
            { set | read | ApolloHost::PERM_VIEW, false, false, false },
        };
        for (const auto& c : cases) {
            ApolloHost host;
            host.isApollo = true;
            host.isConfirmed = c.confirmed;
            host.permissions = c.permissions;
            const auto config = clipboardConfig(host);
            QCOMPARE(config.canSend, c.canSend);
            QCOMPARE(config.canFetch, c.canFetch);
        }
    }
};

QTEST_GUILESS_MAIN(TransportTest)
#include "tst_transport.moc"

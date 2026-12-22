#include "tst_updatedownloader.h"

#include "updatedownloader.h"

#include <QPointer>
#include <QSignalSpy>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <openssl/pem.h>
#include <openssl/x509.h>

#include <algorithm>
#include <functional>
#include <memory>

#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/resource.h>
#endif

namespace {

constexpr int k_TestStallTimeoutMs = 400;
const QUrl k_Url("https://github.com/file");

using Handler = std::function<void(QTcpSocket*)>;

// Answers each request with the handler of its path
class TestServer
{
public:
    explicit TestServer(QTcpServer* server = new QTcpServer()) : m_Server(server)
    {
        QObject::connect(server, &QTcpServer::pendingConnectionAvailable, server, [this] {
            while (QTcpSocket* socket = m_Server->nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { read(socket); });
                read(socket);
            }
        });
        if (!server->listen(QHostAddress::LocalHost)) {
            qFatal("Could not start the test server");
        }
    }

    quint16 port() const { return m_Server->serverPort(); }

    QHash<QByteArray, Handler> handlers;
    QList<QByteArray> requests;

private:
    void read(QTcpSocket* socket)
    {
        const QByteArray request = socket->peek(socket->bytesAvailable());
        if (!request.contains("\r\n\r\n")) {
            return;
        }
        socket->readAll();
        requests += request;
        const Handler handler = handlers.value(request.split(' ').value(1));
        if (handler) {
            handler(socket);
        }
    }

    std::unique_ptr<QTcpServer> m_Server;
};

// Sends the requests for https://<any host>/ to the test server instead. This is below the code under test: the
// client still sees, checks and follows the https://github.com URLs. Production code can't get here, because only a
// subclass can give the client another network manager.
class TestNetwork : public QNetworkAccessManager
{
public:
    TestNetwork(quint16 port, const QString& scheme) : m_Port(port), m_Scheme(scheme) {}

protected:
    QNetworkReply* createRequest(Operation operation, const QNetworkRequest& original, QIODevice* data) override
    {
        QNetworkRequest request(original);
        QUrl url = original.url();
        url.setScheme(m_Scheme);
        url.setHost("127.0.0.1");
        url.setPort(m_Port);
        request.setUrl(url);
        request.setRawHeader("X-Original-Host", original.url().host().toLatin1());
        return QNetworkAccessManager::createRequest(operation, request, data);
    }

private:
    quint16 m_Port;
    QString m_Scheme;
};

class TestDownloader : public UpdateDownloader
{
public:
    explicit TestDownloader(const TestServer& server, const QString& scheme = "http")
        : UpdateDownloader(new TestNetwork(server.port(), scheme), k_TestStallTimeoutMs, nullptr),
          succeededSpy(this, &UpdateDownloader::succeeded),
          failedSpy(this, &UpdateDownloader::failed)
    {
    }

    // Waits for the end and returns the error, or an empty string on success
    QString wait()
    {
        const bool ended = QTest::qWaitFor([this] { return succeededSpy.count() + failedSpy.count() > 0; }, 10000);
        QTest::qWait(20);
        if (!ended || succeededSpy.count() + failedSpy.count() != 1) {
            return "not exactly one result";
        }
        return failedSpy.isEmpty() ? QString() : failedSpy[0][0].toString();
    }

    QByteArray data() const { return succeededSpy.value(0).value(0).toByteArray(); }

    QSignalSpy succeededSpy;
    QSignalSpy failedSpy;
};

// A new file name in a directory that must be empty again after a failure
class TestFile
{
public:
    QString path() const { return m_Dir.filePath("setup.exe"); }
    bool isGone() const { return QDir(m_Dir.path()).isEmpty(); }

    QByteArray read() const
    {
        QFile file(path());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private:
    QTemporaryDir m_Dir;
};

Handler reply(const QByteArray& bytes, bool close = true)
{
    return [=](QTcpSocket* socket) {
        socket->write(bytes);
        if (close) {
            socket->disconnectFromHost();
        }
    };
}

Handler ok(const QByteArray& body)
{
    return reply("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
}

Handler redirect(const QByteArray& location)
{
    return reply("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\nContent-Length: 4\r\n\r\nbody");
}

// Sends the header, then blocks of the body until the client hangs up
Handler endless(const QByteArray& header, const QByteArray& block, int intervalMs = 0)
{
    return [=](QTcpSocket* socket) {
        socket->write(header);
        auto* timer = new QTimer(socket);
        QObject::connect(timer, &QTimer::timeout, socket, [=] {
            if (socket->bytesToWrite() < 1000000) {
                socket->write(block);
            }
        });
        timer->start(intervalMs);
    };
}

}

void TestUpdateDownloader::allowedUrls_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<bool>("first");
    QTest::addColumn<bool>("redirect");

    auto row = [](const char* url, bool first, bool redirect) { QTest::newRow(url) << QString(url) << first << redirect; };
    row("https://github.com/a/b?c=d", true, true);
    row("https://github.com:443/a", true, true);
    row("https://GitHub.com/a", true, true);
    row("https://objects.githubusercontent.com/a", true, true);
    row("https://release-assets.githubusercontent.com/a?sig=b%2Fc", true, true);
    row("https://api.github.com/repos", true, false);
    for (const char* url : { "", "/a", "//github.com/a", "http://github.com/a", "http://objects.githubusercontent.com/a",
                             "ftp://github.com/a", "file:///etc/passwd", "file://github.com/a", "data:text/plain,a",
                             "https:///a", "https://example.com/a", "https://github.com.example.com/a",
                             "https://github.com./a", "https://evilgithub.com/a", "https://gist.github.com/a",
                             "https://githubusercontent.com/a", "https://evilgithubusercontent.com/a",
                             "https://a.githubusercontent.com.example.com/a", "https://github.com@example.com/a",
                             "https://user@github.com/a", "https://user:pass@github.com/a", "https://github.com:80/a",
                             "https://github.com:8443/a", "https://127.0.0.1/a", "https://localhost/a" }) {
        row(url, false, false);
    }
}

void TestUpdateDownloader::allowedUrls()
{
    QFETCH(QString, url);
    QFETCH(bool, first);
    QFETCH(bool, redirect);
    QCOMPARE(UpdateDownloader::isAllowedUrl(QUrl(url), false), first);
    QCOMPARE(UpdateDownloader::isAllowedUrl(QUrl(url), true), redirect);
}

void TestUpdateDownloader::refusesFirstUrl()
{
    TestServer server;
    TestFile file;
    for (const char* url : { "http://github.com/file", "https://example.com/file" }) {
        TestDownloader client(server);
        client.downloadToFile(QUrl(url), 100, file.path());
        QVERIFY(client.wait().contains("not allowed"));
        QVERIFY(file.isGone());
    }
    QVERIFY(server.requests.isEmpty());
}

void TestUpdateDownloader::memoryDownload()
{
    TestServer server;
    server.handlers["/file"] = ok("hello");
    TestDownloader client(server);
    client.downloadToMemory(k_Url, 5);
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), "hello");

    // Nothing is left over from the last download
    client.succeededSpy.clear();
    client.downloadToMemory(k_Url, 5);
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), "hello");
}

void TestUpdateDownloader::fileDownload()
{
    // More than the read buffer
    QByteArray body(5000001, '\0');
    for (int i = 0; i < body.size(); i++) {
        body[i] = static_cast<char>(i * 7 % 251);
    }

    TestServer server;
    server.handlers["/file"] = ok(body);
    TestDownloader client(server);
    QSignalSpy progress(&client, &UpdateDownloader::progress);
    TestFile file;
    client.downloadToFile(k_Url, body.size(), file.path());
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), "");
    QVERIFY(file.read() == body);

    QVERIFY(progress.count() > 1);
    for (int i = 1; i < progress.count(); i++) {
        QVERIFY(progress[i][0].toLongLong() >= progress[i - 1][0].toLongLong());
    }
    QVERIFY(progress.last()[0].toLongLong() <= body.size());
}

void TestUpdateDownloader::requestHasNoUserData()
{
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 302 Found\r\nLocation: /next\r\nSet-Cookie: id=1; Path=/\r\n"
                                     "Content-Length: 0\r\n\r\n");
    server.handlers["/next"] = ok("");
    TestDownloader client(server);
    client.downloadToMemory(k_Url, 5);
    QCOMPARE(client.wait(), "");

    QCOMPARE(server.requests.size(), 2);
    const char* const paths[] = { "/file", "/next" };
    for (int i = 0; i < 2; i++) {
        QByteArrayList lines = server.requests[i].trimmed().split('\n');
        for (QByteArray& line : lines) {
            line = line.trimmed().toLower();
        }
        std::sort(lines.begin(), lines.end());
        QByteArrayList expected = { QByteArray("get ") + paths[i] + " http/1.1",
                                    "host: 127.0.0.1:" + QByteArray::number(server.port()),
                                    "x-original-host: github.com",
                                    "connection: keep-alive",
                                    "user-agent: moonlightdesktoplts-updater",
                                    "accept-language: en",
                                    "accept-encoding: identity" };
        std::sort(expected.begin(), expected.end());
        QCOMPARE(lines, expected);
    }
}

void TestUpdateDownloader::doesNotDecompress()
{
    // "hello" compressed with gzip -n
    const QByteArray packed = QByteArray::fromHex("1f8b0800000000000003cb48cdc9c9070086a6103605000000");
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: " +
                                     QByteArray::number(packed.size()) + "\r\n\r\n" + packed);
    TestDownloader client(server);
    client.downloadToMemory(k_Url, 100);
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), packed);
}

void TestUpdateDownloader::followsRedirects()
{
    TestServer server;
    server.handlers["/file"] = redirect("https://github.com/second");
    server.handlers["/second"] = redirect("https://objects.githubusercontent.com/third?a=b%2Fc");
    server.handlers["/third?a=b%2Fc"] = redirect("fourth");
    server.handlers["/fourth"] = ok("hello");
    TestDownloader client(server);
    TestFile file;
    client.downloadToFile(k_Url, 5, file.path());
    QCOMPARE(client.wait(), "");
    QCOMPARE(file.read(), "hello");
    QCOMPARE(server.requests.size(), 4);

    // The relative one stays on the host that sent it
    QVERIFY(server.requests[3].toLower().contains("x-original-host: objects.githubusercontent.com\r\n"));
}

void TestUpdateDownloader::refusesRedirects_data()
{
    QTest::addColumn<QByteArray>("header");
    QTest::newRow("http") << QByteArray("Location: http://github.com/next\r\n");
    QTest::newRow("other host") << QByteArray("Location: https://example.com/next\r\n");
    QTest::newRow("other host without scheme") << QByteArray("Location: //example.com/next\r\n");
    QTest::newRow("API") << QByteArray("Location: https://api.github.com/next\r\n");
    QTest::newRow("port") << QByteArray("Location: https://github.com:444/next\r\n");
    QTest::newRow("file") << QByteArray("Location: file:///next\r\n");
    QTest::newRow("invalid") << QByteArray("Location: https://github.com:next/\r\n");
    QTest::newRow("empty") << QByteArray("Location: \r\n");
    QTest::newRow("missing") << QByteArray();
}

void TestUpdateDownloader::refusesRedirects()
{
    QFETCH(QByteArray, header);
    for (const char* status : { "301", "302", "303", "307", "308" }) {
        TestServer server;
        server.handlers["/file"] = reply(QByteArray("HTTP/1.1 ") + status + " x\r\n" + header + "Content-Length: 0\r\n\r\n");
        server.handlers["/next"] = ok("evil");
        TestDownloader client(server);
        TestFile file;
        client.downloadToFile(k_Url, 100, file.path());
        QVERIFY(client.wait().contains("redirect target"));
        QVERIFY(file.isGone());
        QCOMPARE(server.requests.size(), 1);
    }
}

void TestUpdateDownloader::limitsRedirects()
{
    TestServer server;
    for (int i = 0; i < 10; i++) {
        server.handlers["/" + QByteArray::number(i)] = redirect("/" + QByteArray::number(i + 1));
    }
    server.handlers["/10"] = ok("hello");

    TestDownloader allowed(server);
    allowed.downloadToMemory(QUrl("https://github.com/5"), 100);
    QCOMPARE(allowed.wait(), "");

    server.requests.clear();
    TestDownloader refused(server);
    refused.downloadToMemory(QUrl("https://github.com/4"), 100);
    QVERIFY(refused.wait().contains("too many redirects"));
    QCOMPARE(server.requests.size(), 6);
}

void TestUpdateDownloader::ignoresRedirectBody()
{
    // The redirect is followed without waiting for the end of its body, which never comes
    TestServer server;
    server.handlers["/file"] = endless("HTTP/1.1 302 Found\r\nLocation: /next\r\n\r\n", QByteArray(10000, 'x'));
    server.handlers["/next"] = ok("hello");
    TestDownloader client(server);
    client.downloadToMemory(k_Url, 5);
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), "hello");
}

void TestUpdateDownloader::limitsSize_data()
{
    const QByteArray block(10000, 'x');
    QTest::addColumn<Handler>("handler");
    QTest::newRow("one byte too many") << ok(QByteArray(100001, 'x'));
    QTest::newRow("endless with a huge length")
        << endless("HTTP/1.1 200 OK\r\nContent-Length: 99999999999\r\n\r\n", block);
    QTest::newRow("endless without a length") << endless("HTTP/1.1 200 OK\r\n\r\n", block);
    QTest::newRow("endless in chunks")
        << endless("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", "2710\r\n" + block + "\r\n");
}

void TestUpdateDownloader::limitsSize()
{
    QFETCH(Handler, handler);
    TestServer server;
    server.handlers["/file"] = handler;

    TestDownloader toMemory(server);
    toMemory.downloadToMemory(k_Url, 100000);
    QVERIFY(toMemory.wait().contains("larger than allowed"));

    TestDownloader toFile(server);
    QSignalSpy progress(&toFile, &UpdateDownloader::progress);
    TestFile file;
    toFile.downloadToFile(k_Url, 100000, file.path());
    QVERIFY(toFile.wait().contains("larger than allowed"));
    QVERIFY(file.isGone());
    for (const auto& arguments : progress) {
        QVERIFY(arguments[0].toLongLong() <= 100000);
    }
}

void TestUpdateDownloader::refusesOtherStatus_data()
{
    QTest::addColumn<int>("status");
    for (int status : { 201, 203, 206, 300, 304, 400, 401, 403, 404, 407, 429, 500, 503 }) {
        QTest::addRow("%d", status) << status;
    }
}

void TestUpdateDownloader::refusesOtherStatus()
{
    QFETCH(int, status);
    const QByteArray body = status == 304 ? "" : "Content-Length: 5\r\n\r\nhello";
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 " + QByteArray::number(status) + " x\r\n" + (body.isEmpty() ? "\r\n" : body));
    TestDownloader client(server);
    TestFile file;
    client.downloadToFile(k_Url, 100, file.path());
    const QString error = client.wait();
    QVERIFY2(error.contains(QString::number(status)), qPrintable(error));
    QVERIFY(file.isGone());
}

void TestUpdateDownloader::refusesTruncatedReply()
{
    for (const char* bytes : { "", "garbage", "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nhello",
                               "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\nhello" }) {
        TestServer server;
        server.handlers["/file"] = reply(bytes);
        TestDownloader client(server);
        TestFile file;
        client.downloadToFile(k_Url, 100, file.path());
        const QString error = client.wait();
        QVERIFY2(!error.isEmpty() && !error.contains("exactly one"), bytes);
        QVERIFY(file.isGone());
    }
}

void TestUpdateDownloader::stalls_data()
{
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("no reply") << QByteArray();
    QTest::newRow("in the header") << QByteArray("HTTP/1.1 200 OK\r\nConte");
    QTest::newRow("after the header") << QByteArray("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n");
    QTest::newRow("in the body") << QByteArray("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nhello");
}

void TestUpdateDownloader::stalls()
{
    QFETCH(QByteArray, bytes);
    TestServer server;
    server.handlers["/file"] = reply(bytes, false);
    TestDownloader client(server);
    TestFile file;
    client.downloadToFile(k_Url, 100, file.path());
    QVERIFY(client.wait().contains("stalled"));
    QVERIFY(file.isGone());
}

void TestUpdateDownloader::slowIsNotStalled()
{
    // 15 blocks, 100 ms apart: longer than the timeout as a whole, but never without data for that long
    TestServer server;
    server.handlers["/file"] = endless("HTTP/1.1 200 OK\r\nContent-Length: 15\r\n\r\n", "x", 100);
    TestDownloader client(server);
    client.downloadToMemory(k_Url, 15);
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), QByteArray(15, 'x'));
}

void TestUpdateDownloader::cancels()
{
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nhello", false);
    TestDownloader client(server);
    client.cancel();
    QCOMPARE(client.failedSpy.count(), 0);

    TestFile file;
    client.downloadToFile(k_Url, 100, file.path());
    QTRY_COMPARE(file.read(), "hello");
    client.cancel();
    QCOMPARE(client.failedSpy.count(), 1);
    QVERIFY(file.isGone());
    client.cancel();
    QCOMPARE(client.wait(), "cancelled");
}

void TestUpdateDownloader::cancelsFromProgress()
{
    TestServer server;
    server.handlers["/file"] = ok(QByteArray(5000000, 'x'));
    TestDownloader client(server);
    connect(&client, &UpdateDownloader::progress, &client, &UpdateDownloader::cancel);
    TestFile file;
    client.downloadToFile(k_Url, 5000000, file.path());
    QCOMPARE(client.wait(), "cancelled");
    QVERIFY(file.isGone());
}

void TestUpdateDownloader::restartsFromFailed()
{
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 404 x\r\nContent-Length: 0\r\n\r\n");
    server.handlers["/next"] = ok("hello");
    TestDownloader client(server);
    TestFile file;
    connect(&client, &UpdateDownloader::failed, &client, [&] {
        client.downloadToFile(QUrl("https://github.com/next"), 100, file.path());
    });
    client.downloadToFile(k_Url, 100, file.path());
    QTRY_COMPARE(client.succeededSpy.count(), 1);
    QCOMPARE(client.failedSpy.count(), 1);
    QCOMPARE(file.read(), "hello");
}

void TestUpdateDownloader::oneAtATime()
{
    TestServer server;
    server.handlers["/file"] = ok("hello");
    TestDownloader client(server);
    TestFile file;
    client.downloadToMemory(k_Url, 100);
    QTest::ignoreMessage(QtWarningMsg, "An update download is already running");
    client.downloadToMemory(k_Url, 1);
    QTest::ignoreMessage(QtWarningMsg, "An update download is already running");
    client.downloadToFile(k_Url, 1, file.path());
    QCOMPARE(client.wait(), "");
    QCOMPARE(client.data(), "hello");
    QVERIFY(file.isGone());
    QCOMPARE(server.requests.size(), 1);
}

void TestUpdateDownloader::removesFileWhenDestroyed()
{
    TestServer server;
    server.handlers["/file"] = reply("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\nhello", false);
    auto client = std::make_unique<TestDownloader>(server);
    int signalCount = 0;
    connect(client.get(), &UpdateDownloader::failed, this, [&] { signalCount++; });
    connect(client.get(), &UpdateDownloader::succeeded, this, [&] { signalCount++; });
    TestFile file;
    client->downloadToFile(k_Url, 100, file.path());
    QTRY_COMPARE(file.read(), "hello");
    client.reset();
    QVERIFY(file.isGone());
    QCOMPARE(signalCount, 0);

    // Finished downloads belong to the caller
    server.handlers["/file"] = ok("hello");
    client = std::make_unique<TestDownloader>(server);
    client->downloadToFile(k_Url, 100, file.path());
    QCOMPARE(client->wait(), "");
    client.reset();
    QCOMPARE(file.read(), "hello");
}

void TestUpdateDownloader::keepsExistingFile()
{
    TestServer server;
    server.handlers["/file"] = ok("hello");
    TestFile file;
    QFile existing(file.path());
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.write("mine");
    existing.close();

    TestDownloader client(server);
    client.downloadToFile(k_Url, 100, file.path());
    QVERIFY(client.wait().contains("could not create the file"));
    QCOMPARE(file.read(), "mine");
    QVERIFY(server.requests.isEmpty());

    TestDownloader noDirectory(server);
    noDirectory.downloadToFile(k_Url, 100, file.path() + "/missing");
    QVERIFY(noDirectory.wait().contains("could not create the file"));
}

void TestUpdateDownloader::reportsWriteErrors()
{
#ifdef Q_OS_LINUX
    TestServer server;
    server.handlers["/file"] = ok(QByteArray(5000000, 'x'));
    TestDownloader client(server);
    TestFile file;

    // Makes writing fail like on a full disk
    rlimit saved;
    QCOMPARE(getrlimit(RLIMIT_FSIZE, &saved), 0);
    rlimit limited = saved;
    limited.rlim_cur = 3000000;
    const auto savedHandler = signal(SIGXFSZ, SIG_IGN);
    QCOMPARE(setrlimit(RLIMIT_FSIZE, &limited), 0);
    client.downloadToFile(k_Url, 5000000, file.path());
    const QString error = client.wait();
    setrlimit(RLIMIT_FSIZE, &saved);
    signal(SIGXFSZ, savedHandler);

    QVERIFY2(error.contains("could not write the file"), qPrintable(error));
    QVERIFY(file.isGone());
#else
    QSKIP("Needs a Linux file size limit");
#endif
}

void TestUpdateDownloader::refusesUntrustedCertificate()
{
    // A self-signed certificate for the address of the server, with a key that only exists while the test runs
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "P-256"),
                                                            EVP_PKEY_free);
    std::unique_ptr<X509, decltype(&X509_free)> certificate(X509_new(), X509_free);
    X509_gmtime_adj(X509_getm_notBefore(certificate.get()), -3600);
    X509_gmtime_adj(X509_getm_notAfter(certificate.get()), 3600);
    X509_set_pubkey(certificate.get(), key.get());
    X509_NAME_add_entry_by_txt(X509_get_subject_name(certificate.get()), "CN", MBSTRING_ASC,
                               reinterpret_cast<const unsigned char*>("127.0.0.1"), -1, -1, 0);
    X509_set_issuer_name(certificate.get(), X509_get_subject_name(certificate.get()));
    QVERIFY(X509_sign(certificate.get(), key.get(), EVP_sha256()) > 0);

    auto toPem = [](auto write) {
        std::unique_ptr<BIO, decltype(&BIO_free)> bio(BIO_new(BIO_s_mem()), BIO_free);
        write(bio.get());
        char* data = nullptr;
        const long size = BIO_get_mem_data(bio.get(), &data);
        return QByteArray(data, size);
    };
    const QByteArray certificatePem = toPem([&](BIO* bio) { PEM_write_bio_X509(bio, certificate.get()); });
    const QByteArray keyPem = toPem([&](BIO* bio) {
        PEM_write_bio_PrivateKey(bio, key.get(), nullptr, nullptr, 0, nullptr, nullptr);
    });

    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
    configuration.setLocalCertificate(QSslCertificate(certificatePem));
    configuration.setPrivateKey(QSslKey(keyPem, QSsl::Ec));
    auto* sslServer = new QSslServer();
    sslServer->setSslConfiguration(configuration);
    TestServer server(sslServer);
    server.handlers["/file"] = ok("evil");

    TestDownloader client(server, "https");
    QStringList sslErrors;
    connect(client.findChild<QNetworkAccessManager*>(), &QNetworkAccessManager::sslErrors, this,
            [&](QNetworkReply*, const QList<QSslError>& errors) {
        for (const QSslError& error : errors) {
            sslErrors += error.errorString();
        }
    });
    client.downloadToMemory(k_Url, 100);
    const QString error = client.wait();
    QVERIFY2(!sslErrors.isEmpty() && !error.isEmpty() && !error.contains("exactly one"), qPrintable(error));
    QVERIFY(client.data().isEmpty());
    QVERIFY(server.requests.isEmpty());
}

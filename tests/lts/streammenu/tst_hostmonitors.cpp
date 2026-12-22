#include "lts/streammenu/hostmonitors.h"

#include "backend/identitymanager.h"
#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"

#include <QProcess>
#include <QSslServer>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QtTest>

// The parts of the app that NvHTTP needs, without its settings and keys
IdentityManager::IdentityManager() {}
IdentityManager* IdentityManager::get()
{
    static IdentityManager identityManager;
    return &identityManager;
}
QString IdentityManager::getUniqueId() { return "0"; }
QSslConfiguration IdentityManager::getSslConfig() { return QSslConfiguration::defaultConfiguration(); }
extern "C" const char* LiGetLaunchUrlQueryParameters() { return ""; }

namespace {

// Two monitors, like apollo-lts
class FakeHost : public QSslServer
{
public:
    FakeHost()
    {
        connect(this, &QTcpServer::pendingConnectionAvailable, this, [this]() {
            QTcpSocket* socket = nextPendingConnection();
            if (!socket) {
                return;
            }
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
                const QByteArray request = socket->readAll();
                const QByteArray line = request.left(request.indexOf("\r\n"));
                requests += line;

                QByteArray body;
                QByteArray code = status;
                if (!status.startsWith("200")) {
                    body = "{\"error\":\"not_streaming\",\"message\":\"text\"}";
                }
                else if (line.startsWith("POST")) {
                    code = "202 Accepted";
                    body = "{\"id\":\"{b}\"}";
                    if (switches) {
                        active = "{b}";
                    }
                }
                else {
                    body = "{\"displays\":[{\"id\":\"{a}\",\"label\":\"LG\",\"capturing\":" + QByteArray(active == "{a}" ? "true" : "false") +
                            "},{\"id\":\"{b}\",\"label\":\"Dell\",\"capturing\":" + QByteArray(active == "{b}" ? "true" : "false") + "}]}";
                }
                if (silent) {
                    return;
                }
                socket->write("HTTP/1.1 " + code + "\r\nContent-Type: application/json\r\nContent-Length: " +
                              QByteArray::number(body.size()) + "\r\n\r\n" + body);
            });
        });
    }

    QByteArrayList requests;
    QByteArray status = "200 OK";
    QByteArray active = "{a}";
    bool switches = true;
    bool silent = false;
};

const HostMonitor DELL = { "{b}", "Dell", false };

}

class HostMonitorsTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_Dir;
    QSslConfiguration m_ServerConfig;
    QSharedPointer<NvComputer> m_Computer;
    std::unique_ptr<FakeHost> m_Host;
    std::unique_ptr<HostMonitors> m_Monitors;
    int m_Loaded = 0;
    int m_Failed = 0;
    QVector<HostMonitor> m_List;

    // What the session's event loop does
    void pump(int ms)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < ms) {
            QTest::qWait(10);
            SDL_Event event;
            while (SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_USEREVENT, SDL_USEREVENT) > 0) {
                QCOMPARE(int(event.user.code), SDL_CODE_HOST_MONITORS);
                if (m_Monitors) {
                    m_Monitors->handleUserEvent();
                }
            }
        }
    }

    bool waitFor(const int& counter, int ms = 5000)
    {
        for (int i = 0; i < ms / 50 && counter == 0; i++) {
            pump(50);
        }
        return counter == 1;
    }

private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable("openssl").isEmpty()) {
            QSKIP("Needs the openssl tool");
        }
        QCOMPARE(SDL_Init(SDL_INIT_EVENTS), 0);

        const QString keyPath = m_Dir.filePath("key"), certPath = m_Dir.filePath("crt");
        QProcess::execute("openssl", { "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=host",
                                       "-addext", "subjectAltName=IP:127.0.0.1", "-keyout", keyPath, "-out", certPath,
                                       "-quiet" });
        QFile keyFile(keyPath), certFile(certPath);
        QVERIFY(keyFile.open(QIODevice::ReadOnly) && certFile.open(QIODevice::ReadOnly));
        m_ServerConfig = QSslConfiguration::defaultConfiguration();
        m_ServerConfig.setPrivateKey(QSslKey(keyFile.readAll(), QSsl::Rsa));
        m_ServerConfig.setLocalCertificate(QSslCertificate(certFile.readAll()));
    }

    void init()
    {
        m_Host = std::make_unique<FakeHost>();
        m_Host->setSslConfiguration(m_ServerConfig);
        QVERIFY(m_Host->listen(QHostAddress::LocalHost));

        m_Computer.reset(new NvComputer);
        m_Computer->activeAddress = NvAddress(QHostAddress(QHostAddress::LocalHost), 1);
        m_Computer->activeHttpsPort = m_Host->serverPort();
        m_Computer->serverCert = m_ServerConfig.localCertificate();
        m_Computer->apolloHost.displaySwitchCapable = true;

        m_Loaded = m_Failed = 0;
        m_List.clear();
        m_Monitors = std::make_unique<HostMonitors>(m_Computer, HostMonitors::Callbacks {
            [this](const QVector<HostMonitor>& monitors) { m_Loaded++; m_List = monitors; },
            [this](const HostMonitor& monitor) { m_Failed++; QCOMPARE(monitor.label, DELL.label); }
        });
    }

    void cleanup()
    {
        m_Monitors.reset();
        // The server must answer until all tasks are done
        while (!QThreadPool::globalInstance()->waitForDone(0)) {
            pump(20);
        }
        m_Host.reset();
    }

    void availability()
    {
        QVERIFY(m_Monitors->isAvailable());
        m_Computer->apolloHost.displaySwitchCapable = false;
        QVERIFY(!m_Monitors->isAvailable());
    }

    void loads()
    {
        m_Monitors->load();
        QVERIFY(waitFor(m_Loaded));
        QCOMPARE(int(m_List.size()), 2);
        QCOMPARE(m_List.at(0).label, QStringLiteral("LG"));
        QVERIFY(m_List.at(0).capturing);
        QCOMPARE(m_Host->requests, QByteArrayList { "GET /actions/displays HTTP/1.1" });
    }

    void loadingFails()
    {
        for (const char* status : { "401 Unauthorized", "403 Forbidden", "404 Not Found", "500 Error" }) {
            m_Loaded = 0;
            m_Host->status = status;
            m_Monitors->load();
            QVERIFY(waitFor(m_Loaded));
            QVERIFY(m_List.isEmpty());
        }
    }

    void cancelledLoading()
    {
        m_Monitors->load();
        m_Monitors->cancelLoading();
        pump(500);
        QCOMPARE(m_Loaded, 0);
    }

    void switches_data()
    {
        QTest::addColumn<bool>("center");
        QTest::addColumn<QByteArray>("request");
        QTest::newRow("center") << true << QByteArray("POST /actions/displays?id=%7Bb%7D&centerCursor=1 HTTP/1.1");
        QTest::newRow("leave") << false << QByteArray("POST /actions/displays?id=%7Bb%7D HTTP/1.1");
    }

    // One request to switch, and one to see that it worked
    void switches()
    {
        QFETCH(bool, center);
        QFETCH(QByteArray, request);
        m_Monitors->switchTo(DELL, center);
        pump(2500);
        QCOMPARE(m_Host->requests, (QByteArrayList { request, "GET /actions/displays HTTP/1.1" }));
        QCOMPARE(m_Failed, 0);
    }

    void switchRefused()
    {
        m_Host->status = "404 Not Found";
        m_Monitors->switchTo(DELL, true);
        QVERIFY(waitFor(m_Failed));
        QCOMPARE(m_Host->requests.size(), 1);
    }

    // The host accepted it, but the stream stayed on the other monitor
    void switchHasNoEffect()
    {
        m_Host->switches = false;
        m_Monitors->switchTo(DELL, true);
        QVERIFY(waitFor(m_Failed, 12000));
        // It never asks twice
        QVERIFY(m_Host->requests.takeFirst().startsWith("POST"));
        for (const QByteArray& request : std::as_const(m_Host->requests)) {
            QVERIFY(request.startsWith("GET"));
        }
    }

    void forgottenSwitch()
    {
        m_Host->switches = false;
        m_Monitors->switchTo(DELL, true);
        pump(500);
        m_Monitors->keySwitchRequested();
        pump(7000);
        QCOMPARE(m_Failed, 0);
        QCOMPARE(m_Host->requests.size(), 1);
    }

    // Going back while the host still reports the old monitor
    void activeMonitorDuringSwitch()
    {
        m_Monitors->load();
        QVERIFY(waitFor(m_Loaded));
        QVERIFY(!m_Monitors->needsSwitch(m_List.at(0)));
        QVERIFY(m_Monitors->needsSwitch(m_List.at(1)));

        m_Host->switches = false;
        m_Monitors->switchTo(DELL, true);
        m_Loaded = 0;
        m_Monitors->load();
        QVERIFY(waitFor(m_Loaded));
        QVERIFY(m_List.at(0).capturing && m_Monitors->needsSwitch(m_List.at(0)));

        // The switch finishes, but the list on the screen is still the old one
        m_Host->active = "{b}";
        pump(2500);
        QVERIFY(m_Monitors->needsSwitch(m_List.at(0)));

        // A new list can be trusted again
        m_Loaded = 0;
        m_Monitors->load();
        QVERIFY(waitFor(m_Loaded));
        QVERIFY(m_List.at(1).capturing && !m_Monitors->needsSwitch(m_List.at(1)));
        QCOMPARE(m_Failed, 0);

        // The same after a switch with keys
        m_Monitors->keySwitchRequested();
        m_Loaded = 0;
        m_Monitors->load();
        QVERIFY(waitFor(m_Loaded));
        QVERIFY(m_Monitors->needsSwitch(m_List.at(1)));
    }

    // The stream ends while the host doesn't answer
    void destroyedDuringRequests()
    {
        m_Host->silent = true;
        m_Monitors->load();
        m_Monitors->switchTo(DELL, true);
        pump(500);
        QCOMPARE(m_Host->requests.size(), 2);

        QElapsedTimer timer;
        timer.start();
        m_Monitors.reset();
        QVERIFY(timer.elapsed() < 500);
        while (!QThreadPool::globalInstance()->waitForDone(0)) {
            pump(20);
        }
        QCOMPARE(m_Loaded + m_Failed, 0);
        QVERIFY(!SDL_HasEvent(SDL_USEREVENT));
    }
};

QTEST_GUILESS_MAIN(HostMonitorsTest)
#include "tst_hostmonitors.moc"

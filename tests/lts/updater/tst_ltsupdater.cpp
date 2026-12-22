#include "tst_ltsupdater.h"

#include "ltsupdater.h"
#include "testserver.h"
#include "updatedownloader.h"

#include <QDir>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

namespace {

const QByteArray k_ApiPath = "/repos/Adam4125-officiel/moonlight-desktop-lts/releases?per_page=100";
const QByteArray k_InstallerPath = "/Adam4125-officiel/moonlight-desktop-lts/releases/download/v1.0.0-rc.2/"
                                   "MoonlightDesktopLTS-Setup-1.0.0-rc.2.exe";

QByteArray releaseList(const QByteArray& tag)
{
    const QByteArray name = "MoonlightDesktopLTS-Setup-" + tag.mid(1) + ".exe";
    const QByteArray url = "https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/download/" + tag + "/" + name;
    return "[{\"tag_name\":\"" + tag + "\",\"draft\":false,\"assets\":["
           "{\"name\":\"" + name + "\",\"size\":9,\"browser_download_url\":\"" + url + "\"},"
           "{\"name\":\"" + name + ".sig\",\"size\":129,\"browser_download_url\":\"" + url + ".sig\"}]}]";
}

class TestServerDownloader : public UpdateDownloader
{
public:
    explicit TestServerDownloader(const TestServer& server)
        : UpdateDownloader(new TestNetwork(server.port(), "http"), 5000, nullptr) {}
};

struct ReleaseServer : TestServer
{
    ReleaseServer()
    {
        handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.2"));
        handlers[k_InstallerPath + ".sig"] = ok("signature");
        handlers[k_InstallerPath] = ok("installer");
    }
};

class TestUpdater : public LtsUpdater
{
public:
    explicit TestUpdater(const TestServer& server, const QString& installed = "1.0.0-rc.1")
        : LtsUpdater(installed, [this] { return sessionExists; }, new TestServerDownloader(server), 50, nullptr),
          started(this, &LtsUpdater::installerStarted)
    {
        QObject::connect(this, &LtsUpdater::phaseChanged, this, [this] {
            if (phases.isEmpty() || phases.last() != phase()) {
                phases += phase();
            }
        });
    }

    // Finds the update and starts installing it
    bool begin()
    {
        check();
        if (!QTest::qWaitFor([this] { return phase() == "available"; })) {
            return false;
        }
        install();
        return true;
    }

    bool sessionExists = false;
    bool canInstallHere = true;
    bool otherInstance = false;
    bool installerRuns = true;
    UpdateLauncher::CheckResult checkResult = UpdateLauncher::CheckResult::Valid;
    UpdateLauncher::StartResult startResult = UpdateLauncher::StartResult::Started;
    std::function<void()> onChecked;

    // What the Windows parts were called with
    QByteArray checkedFile;
    QByteArray checkedSignature;
    QString checkedVersion;
    int startCount = 0;

    QStringList phases;
    QSignalSpy started;

protected:
    bool canSelfInstall() const override { return canInstallHere; }
    bool otherInstanceRuns() const override { return otherInstance; }

    UpdateLauncher::CheckResult checkInstaller(const QString& path, const UpdateVersion& version,
                                               const QByteArray& signatureFile, QString* error) override
    {
        QFile file(path);
        checkedFile = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        checkedSignature = signatureFile;
        checkedVersion = version.toString();
        *error = "test";
        if (onChecked) {
            onChecked();
        }
        return checkResult;
    }

    UpdateLauncher::StartResult startInstaller(QString* error) override
    {
        startCount++;
        *error = "test";
        return startResult;
    }

    bool isInstallerRunning() const override { return installerRuns; }
};

int folderCount()
{
    return static_cast<int>(QDir::temp().entryList(QDir::Dirs | QDir::NoDotAndDotDot).size());
}

}

void TestLtsUpdater::init()
{
    // The updater uses the user's temporary folder
    for (const char* name : { "TMPDIR", "TMP", "TEMP" }) {
        m_SavedVariables[name] = qgetenv(name);
        qputenv(name, QDir::toNativeSeparators(m_Temp.path()).toLocal8Bit());
    }
    QCOMPARE(QDir(QDir::tempPath()).canonicalPath(), QDir(m_Temp.path()).canonicalPath());
    QCOMPARE(folderCount(), 0);
}

void TestLtsUpdater::cleanup()
{
    for (const QString& name : QDir::temp().entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir(QDir::temp().filePath(name)).removeRecursively();
    }
    for (auto it = m_SavedVariables.cbegin(); it != m_SavedVariables.cend(); ++it) {
        if (it.value().isEmpty()) {
            qunsetenv(it.key().constData());
        }
        else {
            qputenv(it.key().constData(), it.value());
        }
    }
}

void TestLtsUpdater::installs()
{
    ReleaseServer server;

    // Left over from the last update
    const QString old = QDir::temp().filePath("MoonlightDesktopLTS-Update-0123456789abcdef");
    QVERIFY(QDir().mkpath(old));

    auto updater = std::make_unique<TestUpdater>(server);
    QSignalSpy available(updater.get(), &LtsUpdater::updateAvailable);
    QCOMPARE(updater->installedVersion(), "1.0.0-rc.1");
    updater->check();
    QVERIFY(!QDir(old).exists());
    QTRY_COMPARE(available.count(), 1);
    QCOMPARE(available[0][0].toString(), "1.0.0-rc.2");
    QCOMPARE(available[0][1].toUrl(),
             QUrl("https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases/tag/v1.0.0-rc.2"));
    QVERIFY(updater->canInstall());

    // Nothing is downloaded without the user
    QTest::qWait(50);
    QCOMPARE(server.requests.size(), 1);

    updater->install();
    QTRY_COMPARE(updater->started.count(), 1);
    QCOMPARE(updater->phases, QStringList({ "available", "downloading", "checking", "starting", "started" }));
    QCOMPARE(updater->checkedFile, "installer");
    QCOMPARE(updater->checkedSignature, "signature");
    QCOMPARE(updater->checkedVersion, "1.0.0-rc.2");
    QCOMPARE(updater->progress(), 1.0);
    QCOMPARE(updater->startCount, 1);

    // There is no way back, and the installer needs its file after we quit
    updater->cancel();
    updater->install();
    QCOMPARE(updater->phase(), "started");
    updater.reset();
    QCOMPARE(folderCount(), 1);
}

void TestLtsUpdater::noUpdate_data()
{
    QTest::addColumn<Handler>("api");
    QTest::addColumn<QString>("installed");
    QTest::newRow("same version") << ok(releaseList("v1.0.0-rc.2")) << "1.0.0-rc.2";
    QTest::newRow("RC for a stable install") << ok(releaseList("v1.0.1-rc.1")) << "1.0.0";
    QTest::newRow("junk") << ok("junk") << "1.0.0-rc.1";
    QTest::newRow("server error") << reply("HTTP/1.1 500 x\r\nContent-Length: 0\r\n\r\n") << "1.0.0-rc.1";
    QTest::newRow("cut off") << reply("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n[") << "1.0.0-rc.1";
}

void TestLtsUpdater::noUpdate()
{
    QFETCH(Handler, api);
    QFETCH(QString, installed);
    ReleaseServer server;
    server.handlers[k_ApiPath] = api;
    TestUpdater updater(server, installed);
    QSignalSpy available(&updater, &LtsUpdater::updateAvailable);
    updater.check();
    QTRY_COMPARE(server.requests.size(), 1);
    QTest::qWait(100);

    // Silent
    QVERIFY(updater.phases.isEmpty());
    QCOMPARE(available.count(), 0);
    updater.install();
    updater.cancel();
    QCOMPARE(updater.phase(), "");
    QCOMPARE(server.requests.size(), 1);
}

void TestLtsUpdater::copyThatCannotInstall()
{
    ReleaseServer server;
    TestUpdater updater(server);
    updater.canInstallHere = false;
    QVERIFY(updater.begin());
    QVERIFY(!updater.canInstall());
    QVERIFY(updater.releasePage().isValid());
    QTest::qWait(50);
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(server.requests.size(), 1);

    // Not a version of ours
    TestUpdater unknown(server, "6.x");
    unknown.check();
    QTest::qWait(50);
    QCOMPARE(server.requests.size(), 1);
}

void TestLtsUpdater::failures_data()
{
    using Prepare = std::function<void(TestServer&, TestUpdater&)>;
    QTest::addColumn<Prepare>("prepare");
    QTest::addColumn<QString>("message");
    QTest::addColumn<int>("startCount");

    const Handler notFound = reply("HTTP/1.1 404 x\r\nContent-Length: 0\r\n\r\n");
    QTest::newRow("no signature")
        << Prepare([=](TestServer& server, TestUpdater&) { server.handlers[k_InstallerPath + ".sig"] = notFound; })
        << "could not be downloaded" << 0;
    QTest::newRow("signature too large")
        << Prepare([](TestServer& server, TestUpdater&) {
               server.handlers[k_InstallerPath + ".sig"] = ok(QByteArray(1025, 'a'));
           })
        << "could not be downloaded" << 0;
    QTest::newRow("no installer")
        << Prepare([=](TestServer& server, TestUpdater&) { server.handlers[k_InstallerPath] = notFound; })
        << "could not be downloaded" << 0;
    QTest::newRow("unreadable")
        << Prepare([](TestServer&, TestUpdater& updater) {
               updater.checkResult = UpdateLauncher::CheckResult::Unreadable;
           })
        << "could not be opened" << 0;
    QTest::newRow("bad signature")
        << Prepare([](TestServer&, TestUpdater& updater) {
               updater.checkResult = UpdateLauncher::CheckResult::Invalid;
           })
        << "not genuine" << 0;
    QTest::newRow("administrator rights declined")
        << Prepare([](TestServer&, TestUpdater& updater) {
               updater.startResult = UpdateLauncher::StartResult::Declined;
           })
        << "was cancelled" << 1;
    QTest::newRow("not started")
        << Prepare([](TestServer&, TestUpdater& updater) {
               updater.startResult = UpdateLauncher::StartResult::Failed;
           })
        << "could not be started" << 1;
    QTest::newRow("ended at once")
        << Prepare([](TestServer&, TestUpdater& updater) { updater.installerRuns = false; })
        << "stopped right after" << 1;
}

void TestLtsUpdater::failures()
{
    using Prepare = std::function<void(TestServer&, TestUpdater&)>;
    QFETCH(Prepare, prepare);
    QFETCH(QString, message);
    QFETCH(int, startCount);

    ReleaseServer server;
    TestUpdater updater(server);
    prepare(server, updater);
    QVERIFY(updater.begin());
    QTRY_COMPARE(updater.phase(), "failed");
    QVERIFY2(updater.message().contains(message), qPrintable(updater.message()));
    QCOMPARE(updater.startCount, startCount);
    QCOMPARE(folderCount(), 0);

    // The app stays open
    QTest::qWait(100);
    QCOMPARE(updater.started.count(), 0);
    updater.cancel();
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(updater.message(), "");
}

void TestLtsUpdater::triesAgain()
{
    ReleaseServer server;
    TestUpdater updater(server);
    updater.startResult = UpdateLauncher::StartResult::Declined;
    QVERIFY(updater.begin());
    QTRY_COMPARE(updater.phase(), "failed");
    updater.startResult = UpdateLauncher::StartResult::Started;
    updater.install();
    QTRY_COMPARE(updater.started.count(), 1);
    QCOMPARE(updater.checkedFile, "installer");
}

void TestLtsUpdater::cancelsDownload()
{
    ReleaseServer server;
    server.handlers[k_InstallerPath] = reply("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\ninst", false);
    TestUpdater updater(server);
    QVERIFY(updater.begin());
    QTRY_VERIFY(updater.progress() > 0);
    QCOMPARE(folderCount(), 1);
    updater.cancel();
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(updater.message(), "");
    QCOMPARE(folderCount(), 0);

    // Also between the download and the check
    server.handlers[k_InstallerPath] = ok("installer");
    updater.install();
    QTRY_COMPARE(updater.phase(), "checking");
    updater.cancel();
    QTest::qWait(200);
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(updater.checkedFile, "");
    QCOMPARE(folderCount(), 0);
}

void TestLtsUpdater::refusesDuringStream()
{
    // The GUI knows of a stream
    ReleaseServer server;
    TestUpdater updater(server);
    updater.check();
    QTRY_COMPARE(updater.phase(), "available");
    updater.setStreaming(true);
    updater.install();
    QCOMPARE(updater.phase(), "failed");
    QVERIFY(updater.message().contains("while streaming"));
    updater.setStreaming(false);

    // Only the streaming code does
    updater.sessionExists = true;
    updater.install();
    QCOMPARE(updater.phase(), "failed");
    QCOMPARE(server.requests.size(), 1);

    // It started during the download
    updater.sessionExists = false;
    updater.onChecked = [&] { updater.sessionExists = true; };
    updater.install();
    QTRY_COMPARE(updater.phase(), "failed");
    QCOMPARE(updater.checkedFile, "installer");
    QCOMPARE(updater.startCount, 0);
    QCOMPARE(folderCount(), 0);
}

void TestLtsUpdater::refusesWithOtherInstance()
{
    // The other one may be using its folder
    const QString old = QDir::temp().filePath("MoonlightDesktopLTS-Update-0123456789abcdef");
    QVERIFY(QDir().mkpath(old));

    ReleaseServer server;
    TestUpdater updater(server);
    updater.otherInstance = true;
    QVERIFY(updater.begin());
    QCOMPARE(updater.phase(), "failed");
    QVERIFY(updater.message().contains("Another copy"));
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(QDir(old).exists());

    updater.otherInstance = false;
    updater.onChecked = [&] { updater.otherInstance = true; };
    updater.install();
    QTRY_COMPARE(updater.phase(), "failed");
    QCOMPARE(updater.checkedFile, "installer");
    QCOMPARE(updater.startCount, 0);
}

void TestLtsUpdater::streamStopsDownload()
{
    ReleaseServer server;
    server.handlers[k_InstallerPath] = reply("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\ninst", false);
    TestUpdater updater(server);
    QVERIFY(updater.begin());
    QTRY_VERIFY(updater.progress() > 0);
    updater.setStreaming(true);
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(folderCount(), 0);

    // It doesn't go on by itself afterwards
    updater.setStreaming(false);
    QTest::qWait(200);
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(server.requests.size(), 3);
}

void TestLtsUpdater::streamPostponesCheck()
{
    // Interrupted
    ReleaseServer server;
    TestUpdater updater(server);
    updater.check();
    updater.setStreaming(true);
    QTest::qWait(100);
    QCOMPARE(updater.phase(), "");
    updater.setStreaming(false);
    QTRY_COMPARE(updater.phase(), "available");

    // Not started yet
    TestUpdater second(server);
    server.requests.clear();
    second.setStreaming(true);
    second.check();
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 0);
    second.setStreaming(false);
    QTRY_COMPARE(second.phase(), "available");
}

void TestLtsUpdater::removesFolderWhenDestroyed()
{
    ReleaseServer server;
    server.handlers[k_InstallerPath] = reply("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\ninst", false);
    auto updater = std::make_unique<TestUpdater>(server);
    QVERIFY(updater->begin());
    QTRY_VERIFY(updater->progress() > 0);
    QCOMPARE(folderCount(), 1);
    updater.reset();
    QCOMPARE(folderCount(), 0);
}

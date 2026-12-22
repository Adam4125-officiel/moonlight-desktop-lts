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

constexpr int k_CheckPause = 400;

class TestUpdater : public LtsUpdater
{
public:
    explicit TestUpdater(const TestServer& server, const QString& installed = "1.0.0-rc.1")
        : LtsUpdater(installed, [this] { return sessionExists; }, new TestServerDownloader(server), 50, 10, k_CheckPause,
                     nullptr),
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

    qint64 time = 1'800'000'000'000;
    bool sessionExists = false;
    bool canInstallHere = true;
    bool otherInstance = false;
    bool installerRuns = true;
    bool canRestartHere = true;
    bool restarterStarts = true;
    UpdateLauncher::CheckResult checkResult = UpdateLauncher::CheckResult::Valid;
    UpdateLauncher::StartResult startResult = UpdateLauncher::StartResult::Started;
    std::function<void()> onChecked;

    // What the Windows parts were called with
    QByteArray checkedFile;
    QByteArray checkedSignature;
    QString checkedVersion;
    int startCount = 0;
    int restarterCount = 0;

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
    bool canRestart() const override { return canRestartHere; }
    bool startRestarter(QString* error) override
    {
        // Right after the installer
        restarterCount += phase() == "starting" && startCount > 0 && started.isEmpty() ? 1 : 100;
        *error = "test";
        return restarterStarts;
    }
    void stopRestarter() override { restarterCount--; }
    qint64 currentTime() const override { return time; }
};

constexpr qint64 k_Hour = 60 * 60 * 1000;
constexpr qint64 k_Day = 24 * k_Hour;
constexpr qint64 k_Week = 7 * k_Day;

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

    // A restarter that was started must be gone, or it would open Moonlight much later
    QCOMPARE(updater.restarterCount, 0);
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

// The updater looks at the clock every 10 ms here, and the tests set the clock
void TestLtsUpdater::checksWeekly()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("[]");
    TestUpdater updater(server);
    updater.time += k_Week;
    QTest::qWait(50);
    QCOMPARE(server.requests.size(), 0);

    updater.check();
    for (int week = 1; week <= 3; week++) {
        QTRY_COMPARE(server.requests.size(), week);
        updater.time += k_Week - 1;
        QTest::qWait(100);
        QCOMPARE(server.requests.size(), week);
        updater.time += 1;
    }
    QTRY_COMPARE(server.requests.size(), 4);
    QVERIFY(updater.phases.isEmpty());

    // The computer slept for months: one check, not one per week
    updater.time += 20 * k_Week;
    QTRY_COMPARE(server.requests.size(), 5);
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 5);

    // Found while the app was open
    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.2"));
    updater.time += k_Week;
    QTRY_COMPARE(updater.phase(), "available");
    QCOMPARE(updater.newVersion(), "1.0.0-rc.2");
}

void TestLtsUpdater::showsEachVersionOnce()
{
    ReleaseServer server;
    TestUpdater updater(server);
    QSignalSpy available(&updater, &LtsUpdater::updateAvailable);
    QSignalSpy phaseChanged(&updater, &LtsUpdater::phaseChanged);
    updater.check();
    QTRY_COMPARE(available.count(), 1);
    QCOMPARE(phaseChanged.count(), 1);

    // The same one, none, or a lower one because the newest was withdrawn
    int requests = 1;
    for (const QByteArray& list : { releaseList("v1.0.0-rc.2"), QByteArray("[]"), releaseList("v1.0.0-rc.1") }) {
        server.handlers[k_ApiPath] = ok(list);
        updater.time += k_Week;
        requests++;
        QTRY_COMPARE(server.requests.size(), requests);
        QTest::qWait(100);
        QCOMPARE(available.count(), 1);
        QCOMPARE(phaseChanged.count(), 1);
        QCOMPARE(updater.newVersion(), "1.0.0-rc.2");
    }

    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0"));
    updater.time += k_Week;
    QTRY_COMPARE(available.count(), 2);
    QCOMPARE(available[1][0].toString(), "1.0.0");
    QCOMPARE(updater.newVersion(), "1.0.0");
}

void TestLtsUpdater::failedCheckWaits()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = reply("HTTP/1.1 500 x\r\nContent-Length: 0\r\n\r\n");
    TestUpdater updater(server);
    updater.check();
    QTRY_COMPARE(server.requests.size(), 1);
    QTest::qWait(100);
    updater.time += k_Day - 1;
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 1);
    updater.time += 1;
    QTRY_COMPARE(server.requests.size(), 2);

    // After a good one it is a week again
    server.handlers[k_ApiPath] = ok("[]");
    QTest::qWait(100);
    updater.time += k_Day;
    QTRY_COMPARE(server.requests.size(), 3);
    QTest::qWait(100);
    updater.time += k_Day;
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 3);
}

void TestLtsUpdater::noWeeklyCheckDuringStream()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("[]");
    TestUpdater updater(server);
    updater.check();
    QTRY_COMPARE(server.requests.size(), 1);
    QTest::qWait(100);

    // Whoever knows about the stream
    updater.setStreaming(true);
    updater.time += k_Week;
    QTest::qWait(100);
    updater.sessionExists = true;
    updater.setStreaming(false);
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 1);
    updater.sessionExists = false;
    QTRY_COMPARE(server.requests.size(), 2);
    QTest::qWait(100);

    // A stream that started during the check. The result is not shown, but not forgotten either.
    server.handlers[k_ApiPath] = [&](QTcpSocket* socket) {
        updater.sessionExists = true;
        ok(releaseList("v1.0.0-rc.2"))(socket);
    };
    updater.time += k_Week;
    QTRY_COMPARE(server.requests.size(), 3);
    QTest::qWait(100);
    QCOMPARE(updater.phase(), "");
    QCOMPARE(server.requests.size(), 3);
    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.2"));
    updater.sessionExists = false;
    QTRY_COMPARE(updater.phase(), "available");
}

void TestLtsUpdater::clockSetBack()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("[]");
    TestUpdater updater(server);
    updater.check();
    QTRY_COMPARE(server.requests.size(), 1);
    updater.time -= 1000 * k_Day;
    QTest::qWait(100);
    updater.time += k_Week - 1;
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 1);
    updater.time += 1;
    QTRY_COMPARE(server.requests.size(), 2);
}

void TestLtsUpdater::dialogDuringWeeklyCheck()
{
    ReleaseServer server;
    TestUpdater updater(server);
    updater.check();
    QTRY_COMPARE(updater.phase(), "available");

    // The user closes the dialog, and the check goes on
    const Handler hanging = reply("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\n[", false);
    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.3"));
    updater.time += k_Week;
    QTRY_COMPARE(server.requests.size(), 2);
    updater.cancel();
    QTRY_COMPARE(updater.newVersion(), "1.0.0-rc.3");

    // Or its timer would delete the folder of the second one
    updater.otherInstance = true;

    // The user starts the update, and its download doesn't mix with the check
    TestUpdater second(server);
    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.2"));
    second.check();
    QTRY_COMPARE(second.phase(), "available");
    server.handlers[k_ApiPath] = hanging;
    server.requests.clear();
    second.time += k_Week;
    QTRY_COMPARE(server.requests.size(), 1);
    second.install();
    QTRY_COMPARE(second.started.count(), 1);
    QCOMPARE(second.checkedSignature, "signature");
    QCOMPARE(second.checkedFile, "installer");

    // No check while the installer runs
    second.time += k_Week;
    QTest::qWait(100);
    QCOMPARE(server.requests.size(), 3);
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

void TestLtsUpdater::removesRestarterLater()
{
    // When Moonlight starts after an update, the restarter may still run and lock its file
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("[]");
    TestUpdater updater(server);
    updater.check();
    const QString folder = QDir::temp().filePath("MoonlightDesktopLTS-Update-0123456789abcdef");
    QVERIFY(QDir().mkpath(folder));
    QFile file(folder + "/MoonlightRestart.exe");
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    QTRY_VERIFY(!QDir(folder).exists());
}

void TestLtsUpdater::restarts_data()
{
    QTest::addColumn<bool>("canRestart");
    QTest::addColumn<bool>("starts");
    QTest::addColumn<int>("count");
    QTest::newRow("yes") << true << true << 1;
    QTest::newRow("restarter fails") << true << false << 1;
    QTest::newRow("not possible") << false << true << 0;
}

void TestLtsUpdater::restarts()
{
    QFETCH(bool, canRestart);
    QFETCH(bool, starts);
    ReleaseServer server;
    TestUpdater updater(server);
    updater.canRestartHere = canRestart;
    updater.restarterStarts = starts;
    QVERIFY(updater.begin());
    QCOMPARE(updater.restarts(), canRestart);

    // The update goes on in any case
    QTRY_COMPARE(updater.started.count(), 1);
    QCOMPARE(updater.phase(), "started");
    QTEST(updater.restarterCount, "count");
}

void TestLtsUpdater::checksByHand()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("[]");
    TestUpdater updater(server);
    updater.canInstallHere = false; // Portable copies can check too
    QSignalSpy changed(&updater, &LtsUpdater::checkStateChanged);
    QCOMPARE(updater.checkState(), "");
    updater.checkNow();
    QCOMPARE(updater.checkState(), "checking");
    QVERIFY(changed.count() > 0);

    // Clicking again doesn't ask again
    updater.checkNow();
    QVERIFY(!updater.checkedTooSoon());
    QTRY_COMPARE(updater.checkState(), "upToDate");
    updater.checkNow();
    updater.checkNow();
    QVERIFY(updater.checkedTooSoon());
    QCOMPARE(updater.checkState(), "upToDate");
    changed.clear();
    QTRY_VERIFY(!updater.checkedTooSoon());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(server.requests.size(), 1);
    QVERIFY(updater.phases.isEmpty());

    server.handlers[k_ApiPath] = ok(releaseList("v1.0.0-rc.2"));
    updater.checkNow();
    QCOMPARE(updater.checkState(), "checking");
    QTRY_COMPARE(updater.checkState(), "available");
    QCOMPARE(updater.phase(), "available");
    QCOMPARE(updater.newVersion(), "1.0.0-rc.2");
    QCOMPARE(server.requests.size(), 2);
}

void TestLtsUpdater::checksByHandFailure_data()
{
    QTest::addColumn<Handler>("api");
    QTest::addColumn<QString>("state");
    QTest::newRow("junk") << ok("junk") << "failed";
    QTest::newRow("not a list") << ok("{\"message\":\"x\"}") << "failed";
    QTest::newRow("too many requests") << reply("HTTP/1.1 403 x\r\nContent-Length: 0\r\n\r\n") << "rateLimited";
    QTest::newRow("too many requests, 429") << reply("HTTP/1.1 429 x\r\nContent-Length: 0\r\n\r\n") << "rateLimited";
    QTest::newRow("server error") << reply("HTTP/1.1 500 x\r\nContent-Length: 0\r\n\r\n") << "failed";
    QTest::newRow("cut off") << reply("HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n[") << "failed";
}

void TestLtsUpdater::checksByHandFailure()
{
    QFETCH(Handler, api);
    QFETCH(QString, state);
    ReleaseServer server;
    server.handlers[k_ApiPath] = api;
    TestUpdater updater(server);
    updater.checkNow();
    QTRY_COMPARE(updater.checkState(), state);
    QCOMPARE(updater.phase(), "");

    // It works again
    server.handlers[k_ApiPath] = ok("[]");
    updater.checkNow();
    QVERIFY(updater.checkedTooSoon());
    QCOMPARE(updater.checkState(), state);
    QTRY_VERIFY(!updater.checkedTooSoon());
    updater.checkNow();
    QTRY_COMPARE(updater.checkState(), "upToDate");
    QCOMPARE(server.requests.size(), 2);
}

void TestLtsUpdater::checksByHandShowsAutomaticFailure()
{
    ReleaseServer server;
    server.handlers[k_ApiPath] = ok("junk");
    TestUpdater updater(server);
    updater.check();
    QCOMPARE(updater.checkState(), "checking");
    QTRY_COMPARE(updater.checkState(), "");
    updater.checkNow();
    QCOMPARE(updater.checkState(), "failed");
    QCOMPARE(server.requests.size(), 1);

    // The next automatic one is silent again
    updater.time += k_Day;
    QTRY_COMPARE(server.requests.size(), 2);
    QTRY_COMPARE(updater.checkState(), "");

    // Not a version of ours
    TestUpdater unknown(server, "6.x");
    unknown.checkNow();
    QCOMPARE(unknown.checkState(), "failed");
    QCOMPARE(server.requests.size(), 2);
}

void TestLtsUpdater::checksByHandNotDuringStream()
{
    ReleaseServer server;
    TestUpdater updater(server);
    updater.setStreaming(true);
    updater.checkNow();
    updater.setStreaming(false);
    updater.sessionExists = true;
    updater.checkNow();
    QTest::qWait(100);
    QCOMPARE(updater.checkState(), "");
    QCOMPARE(server.requests.size(), 0);

    // A stream stops it, and it goes on afterwards
    updater.sessionExists = false;
    updater.checkNow();
    updater.setStreaming(true);
    QCOMPARE(updater.checkState(), "");
    updater.setStreaming(false);
    QTRY_COMPARE(updater.checkState(), "available");

    // Nor while an update is installed
    updater.install();
    updater.checkNow();
    QCOMPARE(updater.phase(), "downloading");
    QTRY_COMPARE(updater.started.count(), 1);

    // The stopped check may not have reached the server. The last two are the signature and the installer.
    const int checks = static_cast<int>(server.requests.size()) - 2;
    QVERIFY(checks == 1 || checks == 2);
}

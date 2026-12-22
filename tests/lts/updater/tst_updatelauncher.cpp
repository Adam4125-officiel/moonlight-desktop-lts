#include "tst_updatelauncher.h"

#include "testkey.h"
#include "updatelauncher.h"
#include "updatepubkeys.h"
#include "updatesignature.h"

#include <QCoreApplication>
#include <QDir>
#include <QSslSocket>
#include <QTemporaryDir>
#include <QTest>

#include <openssl/crypto.h>
#include <openssl/opensslv.h>

#include <windows.h>

namespace {

using CheckResult = UpdateLauncher::CheckResult;
using StartResult = UpdateLauncher::StartResult;

const wchar_t* wide(const QString& text)
{
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

QString fakeSetup()
{
    return QCoreApplication::applicationDirPath() + "/fakesetup/fakesetup.exe";
}

// A downloaded installer in its own folder, signed with a throwaway key
struct Download
{
    explicit Download(const char* versionText = "1.0.1")
        : version(*UpdateVersion::parse(versionText)), path(folder.filePath("setup-" + version.toString() + ".exe"))
    {
        if (!QFile::copy(fakeSetup(), path)) {
            qFatal("Could not copy %s", qPrintable(fakeSetup()));
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            qFatal("Could not read the copy");
        }
        signatureFile = key.sign(buildUpdateMessage(hashUpdateInstaller(file), version)).toHex() + "\n";
    }

    CheckResult check(UpdateLauncher& launcher)
    {
        return launcher.checkWithKeys(path, version, signatureFile, key.publicHex(), "", &error);
    }

    QTemporaryDir folder;
    TestKey key;
    UpdateVersion version;
    QString path;
    QByteArray signatureFile;
    QString error;
};

// While this exists, fakesetup.exe keeps running
class KeepRunning
{
public:
    KeepRunning() : m_Event(CreateEventW(nullptr, TRUE, FALSE, L"Local\\MoonlightDesktopLtsFakeSetup")) {}
    ~KeepRunning() { SetEvent(m_Event); CloseHandle(m_Event); }
    void stop() { SetEvent(m_Event); }

private:
    HANDLE m_Event;
};

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}

void TestUpdateLauncher::initTestCase()
{
    QVERIFY(QFile::exists(fakeSetup()));

    // If this process is elevated already, starting the installer shows no administrator prompt
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    QVERIFY(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));
    QVERIFY(GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size));
    CloseHandle(token);
    if (!elevation.TokenIsElevated) {
        QSKIP("Needs an administrator, or every start would open a prompt");
    }
    qInfo("Runs as administrator: the administrator prompt itself is not tested");
}

void TestUpdateLauncher::locksTheFile()
{
    Download download;
    const QString other = download.folder.filePath("other.exe");
    const QString movedFolder = download.folder.path() + "-moved";
    {
        UpdateLauncher launcher;
        QVERIFY2(download.check(launcher) == CheckResult::Valid, qPrintable(download.error));

        const HANDLE writer = CreateFileW(wide(download.path), GENERIC_WRITE,
                                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                          OPEN_EXISTING, 0, nullptr);
        QCOMPARE(writer, INVALID_HANDLE_VALUE);
        QCOMPARE(GetLastError(), DWORD(ERROR_SHARING_VIOLATION));
        QVERIFY(!DeleteFileW(wide(download.path)));
        QVERIFY(!MoveFileW(wide(download.path), wide(other)));
        QVERIFY(QFile::copy(fakeSetup(), other));
        QVERIFY(!MoveFileExW(wide(other), wide(download.path), MOVEFILE_REPLACE_EXISTING));
        QVERIFY(!MoveFileW(wide(download.folder.path()), wide(movedFolder)));
    }

    // Only the lock was in the way
    QVERIFY(MoveFileExW(wide(other), wide(download.path), MOVEFILE_REPLACE_EXISTING));
    QVERIFY(MoveFileW(wide(download.folder.path()), wide(movedFolder)));
    QVERIFY(MoveFileW(wide(movedFolder), wide(download.folder.path())));
}

void TestUpdateLauncher::refusesFileInUse()
{
    // Somebody who could still write to it
    Download download;
    QFile writer(download.path);
    QVERIFY(writer.open(QIODevice::ReadWrite));
    UpdateLauncher launcher;
    QCOMPARE(download.check(launcher), CheckResult::Unreadable);
    writer.close();
    QCOMPARE(download.check(launcher), CheckResult::Valid);
}

void TestUpdateLauncher::refusesLinks()
{
    Download download;
    const QString link = download.folder.filePath("link.exe");
    QVERIFY(CreateSymbolicLinkW(wide(link), wide(download.path), 0));
    UpdateLauncher launcher;
    QCOMPARE(launcher.checkWithKeys(link, download.version, download.signatureFile, download.key.publicHex(), "",
                                    &download.error), CheckResult::Unreadable);
    QVERIFY2(download.error.contains("regular file"), qPrintable(download.error));

    QCOMPARE(launcher.checkWithKeys(download.folder.path(), download.version, download.signatureFile,
                                    download.key.publicHex(), "", &download.error), CheckResult::Unreadable);
    QCOMPARE(launcher.checkWithKeys(download.path + "x", download.version, download.signatureFile,
                                    download.key.publicHex(), "", &download.error), CheckResult::Unreadable);
}

void TestUpdateLauncher::refusesTamperedFile()
{
    Download download;
    QFile file(download.path);
    QVERIFY(file.open(QIODevice::Append));
    QCOMPARE(file.write("x"), 1);
    file.close();

    Download good;
    UpdateLauncher launcher;
    QCOMPARE(download.check(launcher), CheckResult::Invalid);
    QCOMPARE(launcher.start(&download.error), StartResult::Failed);
    QVERIFY(launcher.isRunning() && !QFile::exists(download.path + ".txt"));

    // The real check uses the embedded keys, not the one of this test
    QCOMPARE(good.check(launcher), CheckResult::Valid);
    QCOMPARE(launcher.check(good.path, good.version, good.signatureFile, &good.error), CheckResult::Invalid);
    QCOMPARE(launcher.start(&good.error), StartResult::Failed);
    QVERIFY(good.key.publicHex() != UPDATE_PUBKEY_PRIMARY);
}

void TestUpdateLauncher::refusesWithoutCheck()
{
    UpdateLauncher launcher;
    QString error;
    QCOMPARE(launcher.start(&error), StartResult::Failed);
    QVERIFY2(error.contains("not checked"), qPrintable(error));
}

void TestUpdateLauncher::refusesOtherFiles()
{
    Download download;
    QFile dll(download.folder.filePath("version.dll"));
    QVERIFY(dll.open(QIODevice::WriteOnly));
    dll.close();

    UpdateLauncher launcher;
    QCOMPARE(download.check(launcher), CheckResult::Valid);
    QCOMPARE(launcher.start(&download.error), StartResult::Failed);
    QVERIFY2(download.error.contains("other files"), qPrintable(download.error));
    QTest::qWait(500);
    QVERIFY(!QFile::exists(download.path + ".txt"));
}

void TestUpdateLauncher::startsTheInstaller()
{
    Download download;
    KeepRunning keepRunning;
    UpdateLauncher launcher;
    QVERIFY2(download.check(launcher) == CheckResult::Valid, qPrintable(download.error));
    QVERIFY2(launcher.start(&download.error) == StartResult::Started, qPrintable(download.error));

    QByteArray report;
    QTRY_VERIFY_WITH_TIMEOUT((report = readFile(download.path + ".txt")).contains("done"), 15000);
    qInfo("%s", report.constData());
    QVERIFY(report.contains("arguments=/passive /norestart\r\n"));
    QVERIFY(report.toLower().contains("\\system32\r\n"));

    // The lock still holds while it runs
    QVERIFY(report.contains("renamed=0\r\n"));
    QVERIFY(launcher.isRunning());

    // It can only be started once per check
    QCOMPARE(launcher.start(&download.error), StartResult::Failed);
    QVERIFY2(download.error.contains("not checked"), qPrintable(download.error));

    keepRunning.stop();
    QTRY_VERIFY(!launcher.isRunning());
}

void TestUpdateLauncher::noticesFailedInstaller()
{
    Download download("1.0.1-rc.1");
    UpdateLauncher launcher;
    QCOMPARE(download.check(launcher), CheckResult::Valid);
    QVERIFY2(launcher.start(&download.error) == StartResult::Started, qPrintable(download.error));
    QTRY_VERIFY(!launcher.isRunning());
}

void TestUpdateLauncher::startsTheRestarter()
{
    // There is none next to this test
    QVERIFY(!UpdateLauncher::canRestart());

    Download download;
    KeepRunning keepRunning;
    UpdateLauncher launcher;
    QVERIFY(!launcher.startRestarterFrom(fakeSetup(), &download.error));
    QVERIFY2(download.error.contains("no installer"), qPrintable(download.error));
    QCOMPARE(download.check(launcher), CheckResult::Valid);
    QCOMPARE(launcher.start(&download.error), StartResult::Started);

    const QStringList filter = { "MoonlightDesktopLTS-Update-*" };
    const auto folders = [&] { return QDir::temp().entryList(filter, QDir::Dirs); };
    const QStringList before = folders();
    QVERIFY(!launcher.startRestarterFrom(fakeSetup() + "x", &download.error));
    QCOMPARE(folders(), before);

    // A copy of it runs, so that the installer can replace the original
    QVERIFY2(launcher.startRestarterFrom(fakeSetup(), &download.error), qPrintable(download.error));
    QStringList added = folders();
    added.removeIf([&](const QString& name) { return before.contains(name); });
    QCOMPARE(added.size(), 1);
    const QString folder = QDir::temp().filePath(added[0]);
    const QString copy = folder + "/MoonlightRestart.exe";
    QByteArray report;
    QTRY_VERIFY_WITH_TIMEOUT((report = readFile(folder + ".txt")).contains("done"), 15000);
    qInfo("%s", report.constData());
    QVERIFY(QFile::remove(folder + ".txt"));
    QVERIFY(report.toLower().contains("\\system32\r\n"));

    // It can wait for the installer and for us, but do nothing else to them
    QVERIFY(report.contains(" wait=258 exit=1 terminate=0\r\nprocess2=" + QByteArray::number(GetCurrentProcessId()) +
                            " wait=258 exit=1 terminate=0\r\n"));
    QVERIFY(!report.contains("process1=0 "));

    // One at a time. Stopping it leaves nothing behind, and doesn't touch the installer.
    QVERIFY(!launcher.startRestarterFrom(fakeSetup(), &download.error));
    QVERIFY(UpdateLauncher::isExeRunning(copy, 0));
    launcher.stopRestarter();
    QVERIFY(!QFile::exists(folder));
    QVERIFY(launcher.isRunning());
    launcher.stopRestarter();
    keepRunning.stop();
    QTRY_VERIFY(!launcher.isRunning());
}

void TestUpdateLauncher::findsRunningExe()
{
    const QString self = QCoreApplication::applicationFilePath();
    QVERIFY(!UpdateLauncher::isExeRunning(self, GetCurrentProcessId()));
    QVERIFY(UpdateLauncher::isExeRunning(self, 0));
    QVERIFY(UpdateLauncher::isExeRunning(self.toUpper(), 0));

    // The same name in another folder, like official Moonlight
    QTemporaryDir folder;
    const QString copy = folder.filePath(QFileInfo(self).fileName());
    QVERIFY(QFile::copy(self, copy));
    QVERIFY(!UpdateLauncher::isExeRunning(copy, 0));

    // Same path, other process
    Download download;
    KeepRunning keepRunning;
    UpdateLauncher launcher;
    QVERIFY(!UpdateLauncher::isExeRunning(download.path, GetCurrentProcessId()));
    QCOMPARE(download.check(launcher), CheckResult::Valid);
    QCOMPARE(launcher.start(&download.error), StartResult::Started);
    QVERIFY(UpdateLauncher::isExeRunning(download.path, GetCurrentProcessId()));
    keepRunning.stop();
    QTRY_VERIFY(!launcher.isRunning());
    QTRY_VERIFY(!UpdateLauncher::isExeRunning(download.path, GetCurrentProcessId()));
}

void TestUpdateLauncher::readsInstallFolder()
{
    if (qgetenv("GITHUB_ACTIONS") != "true") {
        QSKIP("Changes the registry key of an installed copy");
    }

    const wchar_t* const key = L"Software\\Moonlight Desktop LTS";
    QCOMPARE(UpdateLauncher::recordedInstallFolder(), "");

    auto record = [&](REGSAM view, DWORD type, const wchar_t* value) {
        HKEY handle = nullptr;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, nullptr, 0, KEY_WRITE | view, nullptr, &handle, nullptr) != ERROR_SUCCESS) {
            return false;
        }
        const LSTATUS status = RegSetValueExW(handle, L"InstallFolder", 0, type, reinterpret_cast<const BYTE*>(value),
                                              static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t)));
        RegCloseKey(handle);
        return status == ERROR_SUCCESS;
    };

    const bool wrongView = record(KEY_WOW64_32KEY, REG_SZ, L"C:\\Wrong\\");
    const QString fromWrongView = UpdateLauncher::recordedInstallFolder();
    const bool good = record(KEY_WOW64_64KEY, REG_SZ, L"C:\\My Folder\\");
    const QString fromGood = UpdateLauncher::recordedInstallFolder();
    const bool wrongType = record(KEY_WOW64_64KEY, REG_EXPAND_SZ, L"%TEMP%\\");
    const QString fromWrongType = UpdateLauncher::recordedInstallFolder();
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, key, KEY_WOW64_32KEY, 0);
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, key, KEY_WOW64_64KEY, 0);

    QVERIFY(wrongView && good && wrongType);
    QCOMPARE(fromWrongView, "");
    QCOMPARE(fromGood, "C:\\My Folder\\");
    QCOMPARE(fromWrongType, "");
    QCOMPARE(UpdateLauncher::recordedInstallFolder(), "");
}

void TestUpdateLauncher::usesShippedLibraries()
{
    // The runner has other copies of OpenSSL. The tests must run against the one that we ship.
    QCOMPARE(OpenSSL_version(OPENSSL_VERSION), OPENSSL_VERSION_TEXT);
    QCOMPARE(QSslSocket::activeBackend(), "openssl");
    qInfo("%s", OPENSSL_VERSION_TEXT);
}

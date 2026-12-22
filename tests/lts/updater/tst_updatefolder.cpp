#include "tst_updatefolder.h"

#include "updatefolder.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace {

void writeFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write("x") != 1) {
        qFatal("Could not write %s", qPrintable(path));
    }
}

}

void TestUpdateFolder::createsNewFolders()
{
    QTemporaryDir temp;
    const QString first = createUpdateFolder(temp.path());
    const QString second = createUpdateFolder(temp.path());
    QVERIFY(QDir(first).exists() && QDir(second).exists());
    QVERIFY(QDir::isAbsolutePath(first));
    QVERIFY(first != second);
    QCOMPARE(createUpdateFolder(temp.filePath("missing")), "");
}

void TestUpdateFolder::removesOnlyOurFiles()
{
    QTemporaryDir temp;
    QString folder = createUpdateFolder(temp.path());
    writeFile(folder + "/MoonlightDesktopLTS-Setup-1.0.0-rc.2.exe");
    removeUpdateFolder(folder);
    QVERIFY(!QDir(folder).exists());

    folder = createUpdateFolder(temp.path());
    writeFile(folder + "/MoonlightRestart.exe");
    removeUpdateFolder(folder);
    QVERIFY(!QDir(folder).exists());

    // Anything unexpected stays, and so does the folder
    folder = createUpdateFolder(temp.path());
    const QStringList foreign = { "MoonlightDesktopLTS-Setup-.exe", "MoonlightDesktopLTS-Setup-1.0.exe", "notes.txt",
                                  "MoonlightDesktopLTS-Setup-1.0.0.exe.bak" };
    for (const QString& name : foreign) {
        writeFile(folder + "/" + name);
    }
    QVERIFY(QDir(folder).mkpath("MoonlightDesktopLTS-Setup-1.0.0.exe/inner"));
    removeUpdateFolder(folder);
    QCOMPARE(QDir(folder).entryList(QDir::Files).size(), foreign.size());
    QVERIFY(QDir(folder).exists("MoonlightDesktopLTS-Setup-1.0.0.exe/inner"));
}

void TestUpdateFolder::ignoresOtherFolders()
{
    QTemporaryDir temp;
    const QString installer = "/MoonlightDesktopLTS-Setup-1.0.0.exe";
    for (const QString name : { "MoonlightDesktopLTS-Update-", "MoonlightDesktopLTS-Update-0123456789abcde",
                                "MoonlightDesktopLTS-Update-0123456789ABCDEF", "MoonlightDesktopLTS-Update-0123456789abcdef0",
                                "Moonlight-Update-0123456789abcdef", "My files" }) {
        const QString path = temp.filePath(name);
        QVERIFY(QDir().mkpath(path));
        writeFile(path + installer);
        removeUpdateFolder(path);
        QVERIFY2(QFile::exists(path + installer), qPrintable(name));
        QVERIFY(QDir().rename(path, path + ".done"));
    }

#ifdef Q_OS_UNIX
    // A link with the right name to somewhere else. On Windows, QFile::link() makes a .lnk file instead.
    QVERIFY(QDir().mkpath(temp.filePath("target")));
    writeFile(temp.filePath("target") + installer);
    const QString link = temp.filePath("MoonlightDesktopLTS-Update-0123456789abcdef");
    QVERIFY(QFile::link(temp.filePath("target"), link));
    removeUpdateFolder(link);
    removeOldUpdateFolders(temp.path());
    QVERIFY(QFile::exists(temp.filePath("target") + installer));
#endif
}

void TestUpdateFolder::removesOldFolders()
{
    QTemporaryDir temp;
    writeFile(createUpdateFolder(temp.path()) + "/MoonlightDesktopLTS-Setup-1.0.0.exe");
    createUpdateFolder(temp.path());
    const QString foreign = createUpdateFolder(temp.path());
    writeFile(foreign + "/notes.txt");
    QVERIFY(QDir(temp.path()).mkdir("other"));

    removeOldUpdateFolders(temp.path());
    QStringList left = QDir(temp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QStringList expected = { QFileInfo(foreign).fileName(), "other" };
    left.sort();
    expected.sort();
    QCOMPARE(left, expected);
}

void TestUpdateFolder::insideFolder()
{
    QTemporaryDir temp;
    const QString folder = temp.filePath("My Moonlight");
    const QString sibling = temp.filePath("My Moonlight 2");
    QVERIFY(QDir().mkpath(folder + "/sub") && QDir().mkpath(sibling));
    writeFile(folder + "/Moonlight.exe");
    writeFile(folder + "/sub/Moonlight.exe");
    writeFile(sibling + "/Moonlight.exe");

    QVERIFY(isInsideFolder(folder + "/Moonlight.exe", folder));
    QVERIFY(isInsideFolder(folder + "/Moonlight.exe", folder + "/"));
    QVERIFY(isInsideFolder(folder + "/sub/Moonlight.exe", folder));
    QVERIFY(isInsideFolder(folder + "/sub/../Moonlight.exe", folder));
    QVERIFY(isInsideFolder(folder + "/Moonlight.exe", QDir::rootPath()));

    QVERIFY(!isInsideFolder(sibling + "/Moonlight.exe", folder));
    QVERIFY(!isInsideFolder(folder + "/../My Moonlight 2/Moonlight.exe", folder));
    QVERIFY(!isInsideFolder(folder + "/Moonlight.exe", folder + "/sub"));
    QVERIFY(!isInsideFolder(folder + "/missing.exe", folder));
    QVERIFY(!isInsideFolder(folder + "/Moonlight.exe", temp.filePath("missing")));
    QVERIFY(!isInsideFolder(folder + "/Moonlight.exe", ""));

    // Never relative to the current directory
    const QString current = QDir::currentPath();
    QVERIFY(QDir::setCurrent(folder));
    const bool relativeFolder = isInsideFolder(folder + "/Moonlight.exe", ".");
    const bool relativeFile = isInsideFolder("Moonlight.exe", folder);
    QVERIFY(QDir::setCurrent(current));
    QVERIFY(!relativeFolder && !relativeFile);
    QVERIFY(!isInsideFolder("", folder));

#ifdef Q_OS_WIN32
    // Like the installer records it, and in another case
    QVERIFY(isInsideFolder(folder + "/Moonlight.exe", QDir::toNativeSeparators(folder).toUpper() + "\\"));
#endif
}

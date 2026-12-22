#pragma once

#include <QObject>

// Locking, checking and starting the installer. Windows only. fakesetup.exe stands in for the installer and a key made
// by the test for the embedded ones.
class TestUpdateLauncher : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void locksTheFile();
    void refusesFileInUse();
    void refusesLinks();
    void refusesTamperedFile();
    void refusesWithoutCheck();
    void refusesOtherFiles();
    void startsTheInstaller();
    void noticesFailedInstaller();
    void startsTheRestarter();
    void findsRunningExe();
    void readsInstallFolder();
    void usesShippedLibraries();
};

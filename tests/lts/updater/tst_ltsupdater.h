#pragma once

#include <QHash>
#include <QObject>
#include <QTemporaryDir>

// The whole update from the check to the start of the installer, with a server on this machine and without the Windows
// parts. Those are in tst_updatelauncher.cpp.
class TestLtsUpdater : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void installs();
    void noUpdate_data();
    void noUpdate();
    void copyThatCannotInstall();
    void failures_data();
    void failures();
    void triesAgain();
    void cancelsDownload();
    void refusesDuringStream();
    void refusesWithOtherInstance();
    void streamStopsDownload();
    void streamPostponesCheck();
    void checksWeekly();
    void showsEachVersionOnce();
    void failedCheckWaits();
    void noWeeklyCheckDuringStream();
    void clockSetBack();
    void dialogDuringWeeklyCheck();
    void removesFolderWhenDestroyed();
    void removesRestarterLater();
    void restarts_data();
    void restarts();
    void checksByHand();
    void checksByHandFailure_data();
    void checksByHandFailure();
    void checksByHandShowsAutomaticFailure();
    void checksByHandNotDuringStream();

private:
    QTemporaryDir m_Temp;
    QHash<QByteArray, QByteArray> m_SavedVariables;
};

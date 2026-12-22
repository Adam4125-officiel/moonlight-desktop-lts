#pragma once

#include "updateversion.h"

#include <QByteArray>
#include <QFile>
#include <QString>

// Checks and starts a downloaded installer. Windows only.
//
// The file that was checked must be the file that runs. It stays open from before the check until this object is
// destroyed, in a way that nobody can write to it, delete it, rename it, or rename a folder above it. Destroy this
// object only some seconds after the start: the installer opens its own file by path when it starts, and Windows would
// allow renaming a running exe.
class UpdateLauncher
{
public:
    enum class CheckResult { Valid, Unreadable, Invalid };
    enum class StartResult { Started, Declined, Failed };

    UpdateLauncher() = default;
    ~UpdateLauncher();
    UpdateLauncher(const UpdateLauncher&) = delete;
    UpdateLauncher& operator=(const UpdateLauncher&) = delete;

    // The folder recorded by the installer, or an empty string
    static QString recordedInstallFolder();

    // Whether another process runs our exe. True if that can't be ruled out.
    static bool otherInstanceRuns();

    // Whether startRestarter() can work. False if our rights come from an administrator prompt: the restarter would have
    // them too, but other programs of the user could replace it in the temporary folder.
    static bool canRestart();

    // Locks the file and checks its signature with the embedded keys. The errors are in English, for the log.
    CheckResult check(const QString& path, const UpdateVersion& version, const QByteArray& signatureFile, QString* error);

    // Asks for administrator rights and starts the installer. Only after check() returned Valid.
    StartResult start(QString* error);

    // Whether the started installer still runs
    bool isRunning() const;

    // Starts a program that waits until the installer and this process have ended, and then starts Moonlight, see
    // restart/main.cpp. It has our rights, not those of the installer. Call this as soon as the installer has started:
    // the installer may close us at any time. The restarter goes on when this object is destroyed.
    bool startRestarter(QString* error);

    // Ends the restarter and deletes its folder, because the installer has failed and we go on running
    void stopRestarter();

    // ---- For the unit tests only ----

    CheckResult checkWithKeys(const QString& path, const UpdateVersion& version, const QByteArray& signatureFile,
                              const QByteArray& primaryKeyHex, const QByteArray& recoveryKeyHex, QString* error);
    static bool isExeRunning(const QString& exePath, unsigned long ignoredProcessId);
    bool startRestarterFrom(const QString& restarter, QString* error);

private:
    bool lock(const QString& path, QString* error);

    QFile m_File;
    QString m_LockedPath;
    bool m_Valid = false;
    void* m_Process = nullptr;
    void* m_Restarter = nullptr;
    QString m_RestarterFolder;
};

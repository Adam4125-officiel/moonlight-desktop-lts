#pragma once

#include "updaterelease.h"
#include "updatelauncher.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>

class UpdateDownloader;

// The signed updater, see docs/lts/FEATURE-updater.md. QML reaches it as AutoUpdateChecker.updater.
class LtsUpdater : public QObject
{
    Q_OBJECT

    // "": no update known
    // "available": there is an update, nothing is happening
    // "downloading", "checking", "starting": installing it. Only the download can be cancelled.
    // "failed": message says why. Nothing was changed.
    // "started": the installer runs, the app must quit
    Q_PROPERTY(QString phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(QString message READ message NOTIFY phaseChanged)
    Q_PROPERTY(QString installedVersion READ installedVersion CONSTANT)
    Q_PROPERTY(QString newVersion READ newVersion NOTIFY phaseChanged)
    Q_PROPERTY(QUrl releasePage READ releasePage NOTIFY phaseChanged)

    // False if this copy can't update itself. Then the user has to go to the release page.
    Q_PROPERTY(bool canInstall READ canInstall NOTIFY phaseChanged)

    // Whether Moonlight will start by itself when the installer has finished
    Q_PROPERTY(bool restarts READ restarts NOTIFY phaseChanged)

    // 0 to 1
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)

    // The last check, for the settings:
    // "": nothing to say
    // "checking", "upToDate"
    // "available": there is a newer version. Stays until it is installed.
    // "failed", "rateLimited": only after checkNow(). Automatic checks fail silently.
    Q_PROPERTY(QString checkState READ checkState NOTIFY checkStateChanged)

    // checkNow() did nothing, because the last check was a moment ago. Goes back to false when it would work again.
    Q_PROPERTY(bool checkedTooSoon READ checkedTooSoon NOTIFY checkStateChanged)

    // Set by the GUI from before a stream starts until it has ended. A stream blocks the main thread, so everything that
    // is going on is cancelled, and nothing can start.
    Q_PROPERTY(bool streaming READ streaming WRITE setStreaming NOTIFY streamingChanged)

public:
    // sessionExists says whether the streaming code is still active, whatever the GUI says
    LtsUpdater(const QString& installedVersion, std::function<bool()> sessionExists, QObject* parent = nullptr);
    ~LtsUpdater() override;

    QString phase() const { return m_Phase; }
    QString message() const { return m_Message; }
    QString installedVersion() const;
    QString newVersion() const;
    QUrl releasePage() const;
    bool canInstall() const { return m_CanInstall; }
    bool restarts() const { return m_Restarts; }
    QString checkState() const;
    bool checkedTooSoon() const { return m_CheckedTooSoon; }
    qreal progress() const { return m_Progress; }
    bool streaming() const { return m_Streaming; }
    void setStreaming(bool streaming);

    // Looks for an update now, and from then on weekly while the app is open. Failures are only logged.
    void check();

    // The same because the user asked for it: checkState also tells about failures. At most one request a minute.
    Q_INVOKABLE void checkNow();

    // Downloads, checks and starts the installer
    Q_INVOKABLE void install();

    // Stops the download, or dismisses a failure
    Q_INVOKABLE void cancel();

signals:
    void phaseChanged();
    void progressChanged();
    void checkStateChanged();
    void streamingChanged();
    void updateAvailable(const QString& version, const QUrl& releasePage);

    // The app must quit now, so that its files can be replaced
    void installerStarted();

protected:
    // For the unit tests, which replace the network and the Windows parts below. Takes ownership of the downloader.
    LtsUpdater(const QString& installedVersion, std::function<bool()> sessionExists, UpdateDownloader* downloader,
               int startCheckMs, int weeklyTimerMs, int checkPauseMs, QObject* parent);

    virtual bool canSelfInstall() const;
    virtual bool otherInstanceRuns() const;
    virtual UpdateLauncher::CheckResult checkInstaller(const QString& path, const UpdateVersion& version,
                                                       const QByteArray& signatureFile, QString* error);
    virtual UpdateLauncher::StartResult startInstaller(QString* error);
    virtual bool isInstallerRunning() const;
    virtual bool canRestart() const;
    virtual bool startRestarter(QString* error);
    virtual void stopRestarter();

    // Milliseconds on the clock of the PC, which goes on while it sleeps
    virtual qint64 currentTime() const;

private:
    enum class Request { None, ReleaseList, Signature, Installer };
    enum class CheckResult { None, UpToDate, Failed, RateLimited };

    void onProgress(qint64 received);
    void onSucceeded(const QByteArray& data);
    void onFailed(const QString& error);
    void onReleaseList(const QByteArray& json);
    void onWeeklyTimer();
    void finishCheck(CheckResult result);
    void removeLeftovers();
    bool isIdle() const;
    void checkAndStart();
    void onStartChecked();
    bool isBlocked();
    void setPhase(const QString& phase, const QString& message = QString());
    void fail(const QString& message);
    void removeDownload();

    const std::optional<UpdateVersion> m_InstalledVersion;
    const std::function<bool()> m_SessionExists;
    UpdateDownloader* m_Downloader;
    std::unique_ptr<UpdateLauncher> m_Launcher;
    std::optional<UpdateRelease> m_Release;
    Request m_Request = Request::None;
    QTimer m_CheckTimer;
    QTimer m_StartTimer;
    QTimer m_WeeklyTimer;
    QTimer m_CheckPauseTimer; // runs while checkNow() has to wait
    qint64 m_LastCheck = 0;
    qint64 m_CheckInterval = 0;
    QString m_Phase;
    QString m_Message;
    QString m_Folder;
    QByteArray m_SignatureFile;
    qreal m_Progress = 0;
    CheckResult m_CheckResult = CheckResult::None;
    bool m_UserAsked = false;
    bool m_CheckedTooSoon = false;
    bool m_CanInstall = false;
    bool m_Restarts = false;
    bool m_Streaming = false;
    bool m_CheckAfterStream = false;
};

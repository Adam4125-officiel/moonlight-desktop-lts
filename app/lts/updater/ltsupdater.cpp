#include "ltsupdater.h"
#include "updatedownloader.h"
#include "updatefolder.h"
#include "updatesignature.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>

namespace {

// How long to watch the installer before we quit. Until then we keep its file locked, see UpdateLauncher.
constexpr int k_StartCheckMs = 3000;

// The timer only looks at the clock now and then. A timer for a whole week would not count the time asleep.
constexpr int k_WeeklyTimerMs = 60 * 60 * 1000;

// Between two requests that the user asks for. GitHub allows 60 in an hour for a whole network.
constexpr int k_CheckPauseMs = 60 * 1000;

constexpr qint64 k_DayMs = 24 * 60 * 60 * 1000;
constexpr qint64 k_WeekMs = 7 * k_DayMs;

}

LtsUpdater::LtsUpdater(const QString& installedVersion, std::function<bool()> sessionExists, QObject* parent)
    : LtsUpdater(installedVersion, std::move(sessionExists), new UpdateDownloader(), k_StartCheckMs, k_WeeklyTimerMs,
                 k_CheckPauseMs, parent)
{
}

LtsUpdater::LtsUpdater(const QString& installedVersion, std::function<bool()> sessionExists,
                       UpdateDownloader* downloader, int startCheckMs, int weeklyTimerMs, int checkPauseMs,
                       QObject* parent)
    : QObject(parent),
      m_InstalledVersion(UpdateVersion::parse(installedVersion)),
      m_SessionExists(std::move(sessionExists)),
      m_Downloader(downloader)
{
    m_Downloader->setParent(this);
    connect(m_Downloader, &UpdateDownloader::progress, this, &LtsUpdater::onProgress);
    connect(m_Downloader, &UpdateDownloader::succeeded, this, &LtsUpdater::onSucceeded);
    connect(m_Downloader, &UpdateDownloader::failed, this, &LtsUpdater::onFailed);

    // Gives the GUI time to show the new phase before the main thread is busy
    m_CheckTimer.setSingleShot(true);
    m_CheckTimer.setInterval(100);
    connect(&m_CheckTimer, &QTimer::timeout, this, &LtsUpdater::checkAndStart);

    m_StartTimer.setSingleShot(true);
    m_StartTimer.setInterval(startCheckMs);
    connect(&m_StartTimer, &QTimer::timeout, this, &LtsUpdater::onStartChecked);

    m_WeeklyTimer.setInterval(weeklyTimerMs);
    connect(&m_WeeklyTimer, &QTimer::timeout, this, &LtsUpdater::onWeeklyTimer);

    m_CheckPauseTimer.setSingleShot(true);
    m_CheckPauseTimer.setInterval(checkPauseMs);
    connect(&m_CheckPauseTimer, &QTimer::timeout, this, [this] {
        m_CheckedTooSoon = false;
        emit checkStateChanged();
    });
}

LtsUpdater::~LtsUpdater()
{
    // If the installer runs, its folder is deleted at the next start
    if (m_Phase != QStringLiteral("starting") && m_Phase != QStringLiteral("started")) {
        m_Request = Request::None;
        m_Downloader->cancel();
        removeDownload();
    }
}

QString LtsUpdater::installedVersion() const
{
    return m_InstalledVersion ? m_InstalledVersion->toString() : QString();
}

QString LtsUpdater::newVersion() const
{
    return m_Release ? m_Release->version.toString() : QString();
}

QString LtsUpdater::checkState() const
{
    if (m_Release) {
        return QStringLiteral("available");
    }
    if (m_Request == Request::ReleaseList) {
        return QStringLiteral("checking");
    }
    switch (m_CheckResult) {
    case CheckResult::None:
        break;
    case CheckResult::UpToDate:
        return QStringLiteral("upToDate");
    case CheckResult::Failed:
        return m_UserAsked ? QStringLiteral("failed") : QString();
    case CheckResult::RateLimited:
        return m_UserAsked ? QStringLiteral("rateLimited") : QString();
    }
    return QString();
}

QUrl LtsUpdater::releasePage() const
{
    return m_Release ? m_Release->pageUrl : QUrl();
}

void LtsUpdater::setStreaming(bool streaming)
{
    if (m_Streaming == streaming) {
        return;
    }
    m_Streaming = streaming;

    if (streaming) {
        m_CheckAfterStream = m_Request == Request::ReleaseList;
        cancel();
    }
    else if (m_CheckAfterStream) {
        m_CheckAfterStream = false;
        check();
    }
    emit streamingChanged();
}

void LtsUpdater::check()
{
    if (!m_InstalledVersion || !isIdle() || m_Request != Request::None) {
        return;
    }
    if (!m_WeeklyTimer.isActive()) {
        m_WeeklyTimer.start();
    }
    if (m_Streaming) {
        m_CheckAfterStream = true;
        return;
    }

    removeLeftovers();

    m_LastCheck = currentTime();
    m_CheckInterval = k_WeekMs;
    m_Request = Request::ReleaseList;
    m_CheckPauseTimer.start();
    m_CheckedTooSoon = false;
    m_Downloader->downloadToMemory(updateReleasesUrl(), k_MaxReleasesJsonSize);
    emit checkStateChanged();
}

void LtsUpdater::checkNow()
{
    if (m_Streaming || m_SessionExists() || !isIdle()) {
        return;
    }
    m_UserAsked = true;

    if (!m_InstalledVersion) {
        // A build without a version of ours. Nothing to compare with.
        finishCheck(CheckResult::Failed);
        return;
    }

    // Joins an automatic check that is running, and shows how the last one ended
    if (m_Request == Request::None && m_CheckPauseTimer.isActive()) {
        m_CheckedTooSoon = true;
    }
    else {
        check();
    }
    emit checkStateChanged();
}

// The request itself has ended already
void LtsUpdater::finishCheck(CheckResult result)
{
    m_CheckResult = result;
    emit checkStateChanged();
}

void LtsUpdater::removeLeftovers()
{
    // Another instance may be downloading right now
    if (!otherInstanceRuns()) {
        removeOldUpdateFolders();
    }
}

void LtsUpdater::onWeeklyTimer()
{
    // At the start, the restarter of the last update may not have ended yet
    if (isIdle()) {
        removeLeftovers();
    }

    const qint64 now = currentTime();
    if (now < m_LastCheck) {
        // The clock was set back
        m_LastCheck = now;
    }

    // If something is in the way, the next tick tries again
    if (now - m_LastCheck >= m_CheckInterval && isIdle() && !m_Streaming && !m_SessionExists()) {
        m_UserAsked = false;
        check();
    }
}

// Whether the user is not busy with an update. The dialog may be open.
bool LtsUpdater::isIdle() const
{
    return m_Phase.isEmpty() || m_Phase == QStringLiteral("available");
}

void LtsUpdater::onReleaseList(const QByteArray& json)
{
    if (m_SessionExists()) {
        // Nothing may show up now. Ask again when the stream is over.
        m_CheckInterval = 0;
        finishCheck(CheckResult::None);
        return;
    }

    UpdateSelection selection = selectUpdate(json, *m_InstalledVersion);
    if (!selection.details.isEmpty()) {
        qInfo().noquote() << "Update check:" << selection.details;
    }
    if (!selection.release) {
        if (!selection.validList) {
            m_CheckInterval = k_DayMs;
        }
        finishCheck(selection.validList ? CheckResult::UpToDate : CheckResult::Failed);
        return;
    }
    if (m_Release && !(m_Release->version < selection.release->version)) {
        // The user knows about it already
        qInfo().noquote() << "Update check: nothing newer than" << newVersion();
        return;
    }

    m_Release = std::move(selection.release);
    m_CanInstall = canSelfInstall();
    m_Restarts = m_CanInstall && canRestart();
    qInfo().noquote() << "Update available:" << newVersion() << (m_CanInstall ? "" : "(this copy can't update itself)");
    setPhase(QStringLiteral("available"));
    finishCheck(CheckResult::None);
    emit updateAvailable(newVersion(), releasePage());
}

void LtsUpdater::install()
{
    if (!m_CanInstall || (m_Phase != QStringLiteral("available") && m_Phase != QStringLiteral("failed"))) {
        return;
    }

    // A weekly check may be running. The downloader does one thing at a time.
    if (m_Request == Request::ReleaseList) {
        m_Request = Request::None;
        m_Downloader->cancel();
    }
    if (isBlocked()) {
        return;
    }

    m_Progress = 0;
    emit progressChanged();
    setPhase(QStringLiteral("downloading"));

    // The small file first: without a signature there is no point in downloading the installer
    m_Request = Request::Signature;
    m_Downloader->downloadToMemory(m_Release->signatureUrl, k_MaxUpdateSignatureSize);
}

void LtsUpdater::cancel()
{
    // Once the administrator prompt is open there is no way back from here
    if (m_Phase == QStringLiteral("starting") || m_Phase == QStringLiteral("started")) {
        return;
    }

    // Closing the dialog has nothing to do with a weekly check, but a stream stops it too
    if (m_Request == Request::ReleaseList && !m_Streaming) {
        return;
    }

    // Without a request, onFailed() ignores the cancelled download
    m_Request = Request::None;
    m_CheckTimer.stop();
    m_Downloader->cancel();
    removeDownload();
    if (m_Release) {
        setPhase(QStringLiteral("available"));
    }
    emit checkStateChanged();
}

void LtsUpdater::onProgress(qint64 received)
{
    if (m_Request == Request::Installer) {
        m_Progress = qMin(1.0, static_cast<qreal>(received) / static_cast<qreal>(m_Release->installerSize));
        emit progressChanged();
    }
}

void LtsUpdater::onSucceeded(const QByteArray& data)
{
    const Request request = m_Request;
    m_Request = Request::None;

    switch (request) {
    case Request::None:
        break;
    case Request::ReleaseList:
        onReleaseList(data);
        break;
    case Request::Signature:
        m_SignatureFile = data;
        m_Folder = createUpdateFolder();
        if (m_Folder.isEmpty()) {
            fail(tr("The update could not be saved. Check the free disk space and try again."));
            break;
        }
        m_Request = Request::Installer;
        m_Downloader->downloadToFile(m_Release->installerUrl, k_MaxUpdateInstallerSize,
                                     QDir(m_Folder).filePath(m_Release->installerName));
        break;
    case Request::Installer:
        setPhase(QStringLiteral("checking"));
        m_CheckTimer.start();
        break;
    }
}

void LtsUpdater::onFailed(const QString& error)
{
    const Request request = m_Request;
    m_Request = Request::None;

    if (request == Request::None) {
        return;
    }
    if (request == Request::ReleaseList) {
        // Probably offline. Not every hour from now on, but a week is long.
        m_CheckInterval = k_DayMs;
        qWarning().noquote() << "Update check failed:" << error;
        finishCheck(m_Downloader->isRateLimited() ? CheckResult::RateLimited : CheckResult::Failed);
        return;
    }
    qWarning().noquote() << "Update download failed:" << error;
    fail(tr("The update could not be downloaded. Check your Internet connection and the free disk space, and try again."));
}

void LtsUpdater::checkAndStart()
{
    QString error;
    switch (checkInstaller(QDir(m_Folder).filePath(m_Release->installerName), m_Release->version, m_SignatureFile,
                           &error)) {
    case UpdateLauncher::CheckResult::Valid:
        break;
    case UpdateLauncher::CheckResult::Unreadable:
        qWarning().noquote() << "Update not readable:" << error;
        fail(tr("The downloaded update could not be opened. A security program may be blocking it. Nothing was installed."));
        return;
    case UpdateLauncher::CheckResult::Invalid:
        qWarning().noquote() << "Update rejected:" << error;
        fail(tr("The downloaded update is damaged or not genuine, so it was deleted. Nothing was installed."));
        return;
    }

    // Again, because the download may have taken long
    if (isBlocked()) {
        return;
    }

    // Set first, because messages may be handled while the administrator prompt is open
    setPhase(QStringLiteral("starting"));
    const UpdateLauncher::StartResult result = startInstaller(&error);
    if (result == UpdateLauncher::StartResult::Started) {
        // Now and not when we quit: the installer may close us before that
        if (m_Restarts && !startRestarter(&error)) {
            // Not worth stopping the update. The user can open Moonlight by hand.
            qWarning().noquote() << "Moonlight will not start by itself:" << error;
        }
        m_StartTimer.start();
        return;
    }

    qWarning().noquote() << "Update not started:" << error;
    fail(result == UpdateLauncher::StartResult::Declined ?
             tr("The update was cancelled, because administrator rights were not given. Nothing was installed.") :
             tr("The installer could not be started. Nothing was installed."));
}

void LtsUpdater::onStartChecked()
{
    if (!isInstallerRunning()) {
        qWarning() << "The update installer ended right after its start";
        stopRestarter();
        fail(tr("The installer stopped right after it was started. The update was probably not installed."));
        return;
    }

    qInfo().noquote() << "Installing" << newVersion();
    setPhase(QStringLiteral("started"));
    emit installerStarted();
}

// Whether a stream could be interrupted. Then the update fails with a message.
bool LtsUpdater::isBlocked()
{
    if (m_Streaming || m_SessionExists()) {
        fail(tr("Updates can't be installed while streaming."));
        return true;
    }
    if (otherInstanceRuns()) {
        fail(tr("Another copy of Moonlight is running, maybe in another user account. Close it and try again."));
        return true;
    }
    return false;
}

void LtsUpdater::setPhase(const QString& phase, const QString& message)
{
    m_Phase = phase;
    m_Message = message;
    emit phaseChanged();
}

void LtsUpdater::fail(const QString& message)
{
    removeDownload();
    setPhase(QStringLiteral("failed"), message);
}

void LtsUpdater::removeDownload()
{
    // Unlocks the file
    m_Launcher.reset();
    m_SignatureFile.clear();
    if (!m_Folder.isEmpty()) {
        removeUpdateFolder(m_Folder);
        m_Folder.clear();
    }
}

qint64 LtsUpdater::currentTime() const
{
    return QDateTime::currentMSecsSinceEpoch();
}

#ifdef Q_OS_WIN32

bool LtsUpdater::canSelfInstall() const
{
    return updatesEnabled() &&
        isInsideFolder(QCoreApplication::applicationFilePath(), UpdateLauncher::recordedInstallFolder());
}

bool LtsUpdater::otherInstanceRuns() const
{
    return UpdateLauncher::otherInstanceRuns();
}

UpdateLauncher::CheckResult LtsUpdater::checkInstaller(const QString& path, const UpdateVersion& version,
                                                       const QByteArray& signatureFile, QString* error)
{
    m_Launcher = std::make_unique<UpdateLauncher>();
    return m_Launcher->check(path, version, signatureFile, error);
}

UpdateLauncher::StartResult LtsUpdater::startInstaller(QString* error)
{
    return m_Launcher->start(error);
}

bool LtsUpdater::isInstallerRunning() const
{
    return m_Launcher->isRunning();
}

bool LtsUpdater::canRestart() const
{
    return UpdateLauncher::canRestart();
}

bool LtsUpdater::startRestarter(QString* error)
{
    return m_Launcher->startRestarter(error);
}

void LtsUpdater::stopRestarter()
{
    m_Launcher->stopRestarter();
}

#else

// There is no installer for other systems. They only show that there is a new version.
UpdateLauncher::~UpdateLauncher() {}

bool LtsUpdater::canSelfInstall() const
{
    return false;
}

bool LtsUpdater::otherInstanceRuns() const
{
    return true;
}

UpdateLauncher::CheckResult LtsUpdater::checkInstaller(const QString&, const UpdateVersion&, const QByteArray&, QString*)
{
    return UpdateLauncher::CheckResult::Unreadable;
}

UpdateLauncher::StartResult LtsUpdater::startInstaller(QString*)
{
    return UpdateLauncher::StartResult::Failed;
}

bool LtsUpdater::isInstallerRunning() const
{
    return false;
}

bool LtsUpdater::canRestart() const
{
    return false;
}

bool LtsUpdater::startRestarter(QString*)
{
    return false;
}

void LtsUpdater::stopRestarter() {}

#endif

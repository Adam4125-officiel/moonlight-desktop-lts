#include "servercommands.h"

#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"
#include "streaming/video/overlaymanager.h"

#include <Limelight.h>

#include <QMutex>
#include <QRunnable>
#include <QThreadPool>

#include <atomic>
#include <functional>

#define REFRESH_TIMEOUT_MS 5000
#define MESSAGE_TIME_MS 4000

namespace {

class Task : public QRunnable
{
public:
    explicit Task(std::function<void()> function) : m_Function(std::move(function)) {}
    void run() override { m_Function(); }

private:
    std::function<void()> m_Function;
};

void startTask(std::function<void()> function)
{
    QThreadPool::globalInstance()->start(new Task(std::move(function)));
}

// Never 0. Not restarted with each stream, so a late event can't match something in the next one.
quint32 nextId()
{
    static std::atomic<quint32> lastId { 0 };

    quint32 id;
    do {
        id = ++lastId;
    } while (id == 0);
    return id;
}

void pushEvent(quint32 messageId)
{
    SDL_Event event = {};
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_SERVER_COMMANDS;
    event.user.data1 = (void*)(uintptr_t)messageId;
    SDL_PushEvent(&event);
}

Uint32 messageTimerCallback(Uint32, void* param)
{
    pushEvent((quint32)(uintptr_t)param);
    return 0;
}

}

struct ServerCommands::Result
{
    quint32 refreshId = 0; // 0 for the result of sending a command
    ApolloHost host;       // Not confirmed if the refresh failed
    int sendError = 0;
    QString label;
};

// What the tasks may touch
struct ServerCommands::Shared
{
    // The refresh we are waiting for, or 0
    std::atomic<quint32> refreshId { 0 };

    // Held while sending, which may take a second. Only the destructor may wait for it on the main thread.
    QMutex sendLock;
    bool streamEnded = false; // Protected by sendLock

    QMutex resultLock;
    bool closed = false; // Protected by resultLock
    QVector<Result> results; // Protected by resultLock

    void postResult(const Result& result)
    {
        // Push the event under the lock, so none is pushed once the destructor is done
        QMutexLocker locker(&resultLock);
        if (!closed) {
            results.append(result);
            pushEvent(0);
        }
    }
};

ServerCommands::ServerCommands(QSharedPointer<NvComputer> computer, Overlay::OverlayManager& overlayManager)
    : m_Computer(computer),
      m_OverlayManager(overlayManager),
#ifdef STEAM_LINK
      // Its renderer can't show our overlay
      m_Available(false),
#else
      m_Available(computer->copyApolloHost().isConfirmed),
#endif
      m_Shared(std::make_shared<Shared>())
{
}

ServerCommands::~ServerCommands()
{
    if (m_MessageTimer != 0) {
        SDL_RemoveTimer(m_MessageTimer);
    }

    m_Shared->refreshId = 0;

    {
        // A command that was not sent yet must not end up in the next stream, which may be to another host
        QMutexLocker locker(&m_Shared->sendLock);
        m_Shared->streamEnded = true;
    }

    QMutexLocker locker(&m_Shared->resultLock);
    m_Shared->closed = true;
}

void ServerCommands::toggle()
{
    if (m_Menu.isOpen()) {
        m_Menu.close();
        m_Shared->refreshId = 0;
        hideOverlay();
    }
    else if (!m_Sending) {
        open();
    }
}

void ServerCommands::open()
{
    m_Menu.open();
    showText(m_Menu.text());

    NvAddress address;
    uint16_t httpsPort;
    QSslCertificate serverCert;
    bool useTrueUid;
    {
        QReadLocker locker(&m_Computer->lock);
        address = m_Computer->activeAddress;
        httpsPort = m_Computer->activeHttpsPort;
        serverCert = m_Computer->serverCert;
        useTrueUid = !m_Computer->isNvidiaServerSoftware;
    }

    const quint32 refreshId = nextId();
    m_Shared->refreshId = refreshId;

    startTask([shared = m_Shared, refreshId, address, httpsPort, serverCert, useTrueUid]() {
        // The list may have been closed again while we were queued
        if (shared->refreshId != refreshId) {
            return;
        }

        Result result;
        result.refreshId = refreshId;

        if (!address.isNull() && httpsPort != 0 && !serverCert.isNull()) {
            try {
                // Not getServerInfo(), which may fall back to HTTP. That has no commands.
                NvHTTP http(address, httpsPort, serverCert, useTrueUid);
                const QString serverInfo = http.openConnectionToString(http.m_BaseUrlHttps,
                                                                       "serverinfo",
                                                                       nullptr,
                                                                       REFRESH_TIMEOUT_MS,
                                                                       NvHTTP::NVLL_ERROR);
                NvHTTP::verifyResponseStatus(serverInfo);
                result.host = ApolloHost::fromServerInfo(serverInfo, true);
            } catch (const std::exception& e) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to refresh the server commands: %s",
                            e.what());
            }
        }

        shared->postResult(result);
    });
}

void ServerCommands::run(int index)
{
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Sending server command %d",
                index);

    m_Sending = true;

    // This rarely blocks for up to a second, and this thread may also have to render
    startTask([shared = m_Shared, index, label = m_Menu.label(index)]() {
        Result result;
        result.label = label;

        {
            QMutexLocker locker(&shared->sendLock);
            if (shared->streamEnded) {
                return;
            }
            result.sendError = LiSendExecServerCmd((uint8_t)index);
        }

        shared->postResult(result);
    });
}

bool ServerCommands::handleKeyEvent(const SDL_KeyboardEvent* event)
{
    const ServerCommandMenu::KeyResult result = m_Menu.handleKey(event->keysym.scancode, event->state == SDL_PRESSED);

    switch (result.effect) {
    case ServerCommandMenu::Effect::None:
        break;
    case ServerCommandMenu::Effect::Redraw:
        showText(m_Menu.text());
        break;
    case ServerCommandMenu::Effect::Close:
        m_Shared->refreshId = 0;
        hideOverlay();
        break;
    case ServerCommandMenu::Effect::Run:
        hideOverlay();
        run(result.index);
        break;
    }

    return result.swallow;
}

void ServerCommands::handleUserEvent(const SDL_UserEvent* event)
{
    const quint32 messageId = (quint32)(uintptr_t)event->data1;
    if (messageId != 0) {
        if (messageId == m_MessageId) {
            hideOverlay();
        }
        return;
    }

    QVector<Result> results;
    {
        QMutexLocker locker(&m_Shared->resultLock);
        results.swap(m_Shared->results);
    }

    for (const Result& result : results) {
        handleResult(result);
    }
}

void ServerCommands::handleResult(const Result& result)
{
    if (result.refreshId == 0) {
        m_Sending = false;

        switch (result.sendError) {
        case 0:
            // The host doesn't tell us whether it ran
            showMessage(QStringLiteral("Command sent:\n") + result.label);
            break;
        case -2:
            showMessage(QStringLiteral("Command not sent, no connection:\n") + result.label);
            break;
        case LI_ERR_UNSUPPORTED:
            showMessage(QStringLiteral("Command not sent, not supported by this PC:\n") + result.label);
            break;
        default:
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Failed to send the server command: %d",
                        result.sendError);
            showMessage(QStringLiteral("Sending failed, the PC may not have got it:\n") + result.label);
            break;
        }
        return;
    }

    if (result.refreshId != m_Shared->refreshId || !m_Menu.isLoading()) {
        // The list was closed in the meantime
        return;
    }
    m_Shared->refreshId = 0;

    const ApolloHost::Access access = result.host.serverCommandAccess();
    if (access == ApolloHost::Access::Allowed && !result.host.serverCommands.isEmpty()) {
        m_Menu.setCommands(result.host.serverCommands);
        showText(m_Menu.text());
        return;
    }

    m_Menu.close();
    if (access == ApolloHost::Access::Unknown) {
        showMessage(QStringLiteral("Could not get the server commands from the PC"));
    }
    else if (access == ApolloHost::Access::Denied) {
        showMessage(QStringLiteral("This device may not run server commands on the PC"));
    }
    else {
        showMessage(QStringLiteral("The PC has no server commands"));
    }
}

void ServerCommands::showText(const QString& text)
{
    // Whatever is shown now replaces the message
    m_MessageId = 0;
    if (m_MessageTimer != 0) {
        SDL_RemoveTimer(m_MessageTimer);
        m_MessageTimer = 0;
    }

    m_OverlayManager.updateOverlayText(Overlay::OverlayServerCommands, text.toUtf8().constData());
    m_OverlayManager.setOverlayState(Overlay::OverlayServerCommands, true);
}

void ServerCommands::showMessage(const QString& text)
{
    showText(text);

    m_MessageId = nextId();
    m_MessageTimer = SDL_AddTimer(MESSAGE_TIME_MS, messageTimerCallback, (void*)(uintptr_t)m_MessageId);
}

void ServerCommands::hideOverlay()
{
    m_MessageId = 0;
    if (m_MessageTimer != 0) {
        SDL_RemoveTimer(m_MessageTimer);
        m_MessageTimer = 0;
    }

    m_OverlayManager.setOverlayState(Overlay::OverlayServerCommands, false);
}

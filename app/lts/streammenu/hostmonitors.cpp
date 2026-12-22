#include "hostmonitors.h"
#include "cursormove.h"

#include "backend/nvcomputer.h"
#include "backend/nvhttp.h"

#include <QMutex>
#include <QThread>
#include <QThreadPool>

#include <atomic>

#define LIST_TIMEOUT_MS 5000
#define SWITCH_TIMEOUT_MS 5000

// The host only says that it will switch. Look at its list until the monitor is the one being streamed.
#define CONFIRM_INTERVAL_MS 1000
#define CONFIRM_TRIES 6

struct HostMonitors::Address
{
    NvAddress address;
    uint16_t httpsPort;
    QSslCertificate certificate;

    // Throws if the host can't be reached or refuses
    QByteArray get(int timeoutMs) const
    {
        NvHTTP http(address, httpsPort, certificate, true);
        return http.openConnectionToByteArray(monitorListUrl(http.m_BaseUrlHttps), nullptr, QString(), timeoutMs,
                                              NvHTTP::NVLL_NONE);
    }

    QByteArray postSwitch(const QString& id, bool centerCursor) const
    {
        NvHTTP http(address, httpsPort, certificate, true);
        const QByteArray body;
        return http.openConnectionToByteArray(monitorSwitchUrl(http.m_BaseUrlHttps, id, centerCursor), &body,
                                              QStringLiteral("application/octet-stream"), SWITCH_TIMEOUT_MS,
                                              NvHTTP::NVLL_NONE);
    }
};

struct HostMonitors::Result
{
    quint32 id = 0;
    bool isSwitch = false;
    QVector<HostMonitor> monitors; // For the list
    HostMonitor target; // For a failed switch
};

// What the tasks may touch
struct HostMonitors::Shared
{
    // The requests we are waiting for, or 0. A switch counts until the host's list shows it. One that is not sent yet
    // must not end up in the next stream.
    std::atomic<quint32> loadId { 0 };
    std::atomic<quint32> switchId { 0 };

    QMutex lock;
    bool closed = false; // Protected by lock
    QVector<Result> results; // Protected by lock

    void switchDone(quint32 id)
    {
        // Unless there is a newer one
        switchId.compare_exchange_strong(id, 0);
    }

    void postResult(const Result& result)
    {
        // Push the event under the lock, so none is pushed once the destructor is done
        QMutexLocker locker(&lock);
        if (!closed) {
            results.append(result);

            SDL_Event event = {};
            event.type = SDL_USEREVENT;
            event.user.code = SDL_CODE_HOST_MONITORS;
            SDL_PushEvent(&event);
        }
    }
};

HostMonitors::HostMonitors(QSharedPointer<NvComputer> computer, Callbacks callbacks)
    : m_Computer(computer),
      m_Callbacks(std::move(callbacks)),
      m_Shared(std::make_shared<Shared>())
{
}

HostMonitors::~HostMonitors()
{
    m_Shared->loadId = 0;
    m_Shared->switchId = 0;

    QMutexLocker locker(&m_Shared->lock);
    m_Shared->closed = true;
}

bool HostMonitors::isAvailable() const
{
    const Address host = address();
    return m_Computer->copyApolloHost().displaySwitchCapable && !host.address.isNull() && host.httpsPort != 0 &&
            !host.certificate.isNull();
}

HostMonitors::Address HostMonitors::address() const
{
    QReadLocker locker(&m_Computer->lock);
    return { m_Computer->activeAddress, m_Computer->activeHttpsPort, m_Computer->serverCert };
}

void HostMonitors::load()
{
    m_LoadedDuringSwitch = m_Shared->switchId != 0 ||
            (m_KeySwitchTime && SDL_GetTicks() - *m_KeySwitchTime <= CursorMove::TIMEOUT_MS);

    const quint32 id = ++m_LastId;
    m_Shared->loadId = id;

    QThreadPool::globalInstance()->start([shared = m_Shared, id, host = address()]() {
        // The menu may have been closed again while we were queued
        if (shared->loadId != id) {
            return;
        }

        Result result;
        result.id = id;
        try {
            result.monitors = parseMonitorList(host.get(LIST_TIMEOUT_MS));
        } catch (const std::exception& e) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Failed to get the list of monitors: %s",
                        e.what());
        }
        shared->postResult(result);
    });
}

void HostMonitors::cancelLoading()
{
    m_Shared->loadId = 0;
}

void HostMonitors::keySwitchRequested()
{
    m_Shared->switchId = 0;
    m_KeySwitchTime = SDL_GetTicks();
}

void HostMonitors::switchTo(const HostMonitor& monitor, bool centerCursor)
{
    const quint32 id = ++m_LastId;
    m_Shared->switchId = id;

    QThreadPool::globalInstance()->start([shared = m_Shared, id, host = address(), monitor, centerCursor]() {
        // The stream may have ended, or another monitor was picked
        if (shared->switchId != id) {
            return;
        }

        Result failed;
        failed.id = id;
        failed.isSwitch = true;
        failed.target = monitor;

        try {
            if (!isMonitorSwitchReply(host.postSwitch(monitor.id, centerCursor), monitor.id)) {
                shared->postResult(failed);
                return;
            }
        } catch (const std::exception& e) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Failed to switch monitors: %s",
                        e.what());
            shared->postResult(failed);
            return;
        }

        for (int i = 0; i < CONFIRM_TRIES; i++) {
            QThread::msleep(CONFIRM_INTERVAL_MS);
            if (shared->switchId != id) {
                return;
            }

            try {
                const QVector<HostMonitor> monitors = parseMonitorList(host.get(LIST_TIMEOUT_MS));
                for (const HostMonitor& current : monitors) {
                    if (current.capturing && current.id == monitor.id) {
                        shared->switchDone(id);
                        return;
                    }
                }
            } catch (const std::exception&) {
                // We can't tell. If the switch ended the stream, the usual error comes from the connection.
                shared->switchDone(id);
                return;
            }
        }
        shared->postResult(failed);
    });
}

void HostMonitors::handleUserEvent()
{
    QVector<Result> results;
    {
        QMutexLocker locker(&m_Shared->lock);
        results.swap(m_Shared->results);
    }

    for (const Result& result : results) {
        std::atomic<quint32>& expected = result.isSwitch ? m_Shared->switchId : m_Shared->loadId;
        if (result.id != expected) {
            continue;
        }
        expected = 0;

        if (result.isSwitch) {
            m_Callbacks.switchFailed(result.target);
        }
        else {
            m_Callbacks.loaded(result.monitors);
        }
    }
}

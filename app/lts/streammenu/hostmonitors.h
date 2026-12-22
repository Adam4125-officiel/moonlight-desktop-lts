#pragma once

#include "monitorlist.h"

#include "SDL_compat.h"

#include <QSharedPointer>

#include <functional>
#include <memory>
#include <optional>

class NvComputer;

// Pushed as SDL_USEREVENT. It has no data, so it can be dropped at any time.
#define SDL_CODE_HOST_MONITORS 502

// Gets the host's list of monitors and switches the stream to one of them, for hosts with an API for it.
//
// Everything here runs on the thread of the SDL event loop. The requests run on the global thread pool and only
// share an object that outlives us, so this can be destroyed while they are running, without waiting for them.
class HostMonitors
{
public:
    // Called from handleUserEvent()
    struct Callbacks
    {
        // Empty if it couldn't be loaded
        std::function<void(const QVector<HostMonitor>& monitors)> loaded;

        // The stream didn't get to the monitor
        std::function<void(const HostMonitor& monitor)> switchFailed;
    };

    HostMonitors(QSharedPointer<NvComputer> computer, Callbacks callbacks);
    ~HostMonitors();

    HostMonitors(const HostMonitors&) = delete;
    HostMonitors& operator=(const HostMonitors&) = delete;

    // Whether the host has the API. If not, only Ctrl+Alt+Shift+F1 to F13 are left.
    bool isAvailable() const;

    void load();
    void cancelLoading();

    // False if a monitor of the last list is already streamed: switching would only interrupt the picture. If a switch
    // was going on when the list was requested, it may already be on its way to another monitor.
    bool needsSwitch(const HostMonitor& monitor) const { return !monitor.capturing || m_LoadedDuringSwitch; }

    void switchTo(const HostMonitor& monitor, bool centerCursor);

    // Another switch was requested with keys, so don't report on the last one anymore
    void keySwitchRequested();

    // Handles SDL_CODE_HOST_MONITORS
    void handleUserEvent();

private:
    struct Shared;
    struct Result;
    struct Address;

    Address address() const;

    QSharedPointer<NvComputer> m_Computer;
    Callbacks m_Callbacks;
    quint32 m_LastId = 0;
    bool m_LoadedDuringSwitch = false;
    std::optional<quint32> m_KeySwitchTime; // From SDL_GetTicks()
    std::shared_ptr<Shared> m_Shared;
};

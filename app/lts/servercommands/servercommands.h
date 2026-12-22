#pragma once

#include "servercommandmenu.h"

#include <QSharedPointer>

#include <memory>

class NvComputer;

namespace Overlay {
class OverlayManager;
}

// Pushed as SDL_USEREVENT. It never carries a pointer, so it can be dropped at any time.
#define SDL_CODE_SERVER_COMMANDS 300

// Lets the user run an Apollo host's server commands while streaming.
//
// Everything here runs on the thread of the SDL event loop. The network requests run on the global thread
// pool and only share an object that outlives us, so this can be destroyed while they are running.
class ServerCommands
{
public:
    ServerCommands(QSharedPointer<NvComputer> computer, Overlay::OverlayManager& overlayManager);
    ~ServerCommands();

    ServerCommands(const ServerCommands&) = delete;
    ServerCommands& operator=(const ServerCommands&) = delete;

    // Whether the shortcut exists at all. If not, the host must get it like any other key.
    bool isAvailable() const { return m_Available; }

    // Opens or closes the list
    void toggle();

    // Returns true if the host must not see this event
    bool handleKeyEvent(const SDL_KeyboardEvent* event);

    // Handles SDL_CODE_SERVER_COMMANDS
    void handleUserEvent(const SDL_UserEvent* event);

private:
    struct Shared;
    struct Result;

    void open();
    void run(int index);
    void handleResult(const Result& result);
    void showText(const QString& text);
    void showMessage(const QString& text);
    void hideOverlay();

    QSharedPointer<NvComputer> m_Computer;
    Overlay::OverlayManager& m_OverlayManager;
    bool m_Available;

    ServerCommandMenu m_Menu;
    bool m_Sending = false;

    // Set while a message is shown
    quint32 m_MessageId = 0;
    SDL_TimerID m_MessageTimer = 0;

    std::shared_ptr<Shared> m_Shared;
};

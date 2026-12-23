#pragma once

#include "hostkeys.h"
#include "hostmonitors.h"
#include "streammenumodel.h"

#include "lts/clipboard/clipboardsync.h"
#include "lts/servercommands/servercommands.h"

#include <optional>

namespace Overlay {
class OverlayManager;
}

// Pushed as SDL_USEREVENT. It only carries a number, so it can be dropped at any time.
#define SDL_CODE_STREAM_MENU 500

// Pushed as SDL_USEREVENT each time the host tells us its HDR mode, see CursorMove
#define SDL_CODE_HOST_HDR_MODE 501

// Shows the menu and short messages on the stream, loads its lists, and presses keys on the host.
// SdlInputHandler decides which input it gets and does what the entries say (streammenuinput.cpp).
//
// Everything here runs on the thread of the SDL event loop.
class StreamMenu
{
public:
    StreamMenu(QSharedPointer<NvComputer> computer, Overlay::OverlayManager& overlayManager);
    ~StreamMenu();

    StreamMenu(const StreamMenu&) = delete;
    StreamMenu& operator=(const StreamMenu&) = delete;

    // The size of the panel depends on the size of the window
    void setWindow(SDL_Window* window) { m_Window = window; }

    // Whether we can show it at all. If not, the host must get its shortcuts like any other key.
    bool isAvailable() const { return m_Available; }

    ServerCommands& serverCommands() { return m_ServerCommands; }
    HostMonitors& hostMonitors() { return m_HostMonitors; }

    bool isOpen() const { return m_Model.isOpen(); }
    bool isOn(StreamMenuModel::Page page) const { return m_Model.isOn(page); }

    void open(const StreamMenuConfig& config, StreamMenuModel::Page page);
    void close();
    StreamMenuModel::Result handleInput(StreamMenuModel::Input input, int digit);

    void runServerCommand(int index, const QString& label);

    // The index is from the list that was loaded last. Returns false if there is nothing to do.
    bool switchMonitor(int index, bool centerCursor);

    void showClipboardResult(std::optional<ClipboardSync::ManualResult> result);

    // Never waits: the keys are released by a timer
    void pressHostKeys(const HostKeys& keys);
    // Does nothing if none are pressed. Call it before the host gets anything else from the keyboard.
    void releaseHostKeys();

    // For a new renderer or window size
    void redraw();
    // The same from any thread, a little later
    static void requestRedraw();

    // Handles SDL_CODE_STREAM_MENU, SDL_CODE_SERVER_COMMANDS and SDL_CODE_HOST_MONITORS
    void handleUserEvent(const SDL_UserEvent* event);

private:
    void loadList(MenuAction action);
    void showMenu();
    void showMessage(const QString& message);
    void showText(const QString& text);
    SDL_Surface* paint() const;
    void hideOverlay();
    void stopMessageTimer();
    int fontSize() const;

    Overlay::OverlayManager& m_OverlayManager;
    SDL_Window* m_Window = nullptr;
    bool m_Available;

    StreamMenuModel m_Model;
    ServerCommands m_ServerCommands;
    HostMonitors m_HostMonitors;
    QVector<HostMonitor> m_Monitors;

    // Set while a message is shown without the menu
    QString m_Message;
    quint32 m_MessageId = 0;
    SDL_TimerID m_MessageTimer = 0;

    // Set while keys are pressed on the host
    std::optional<HostKeys> m_HostKeys;
    quint32 m_HostKeysId = 0;
    SDL_TimerID m_HostKeysTimer = 0;
};

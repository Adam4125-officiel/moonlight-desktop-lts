#pragma once

#include <QtGlobal>

// Tells when to move the mouse to the monitor that the host switched to.
//
// Sunshine and Apollo switch on Ctrl+Alt+Shift+F1 to F13. They restart their capture, take the new monitor as the
// target of absolute mouse positions, and then send their HDR mode, always in this order and once per restart
// (capture_async() in their video.cpp). So a position sent after that message can't land on the old monitor.
class CursorMove
{
public:
    // Give up if the host didn't switch by then
    static constexpr quint32 TIMEOUT_MS = 10000;

    static bool isSwitchKey(short keyCode, char modifiers);

    // The times are from SDL_GetTicks()
    void switchRequested(quint32 now);

    // The host moves the mouse itself this time
    void cancel() { m_Requests = 0; }

    // Returns true if the mouse must be moved now: at most once per request
    bool hdrModeReceived(quint32 now);

private:
    int m_Requests = 0;
    quint32 m_LastRequest = 0;
};

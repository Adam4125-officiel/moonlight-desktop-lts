#pragma once

#include <QSet>

// Tells when to move the mouse to the monitor that the host switched to.
//
// Sunshine and Apollo switch on Ctrl+Alt+Shift+F1 to F13. They restart their capture, take the new monitor as the
// target of absolute mouse positions, and then send their HDR mode, always in this order and once per restart
// (capture_async() in their video.cpp). So a position sent after that message can't land on the old monitor.
//
// They also restart it for other reasons, like a UAC prompt or a new resolution, and send the same message then. So a
// request must not wait longer than a switch takes.
class CursorMove
{
public:
    // Give up if the host didn't switch by then. Its steps: up to 210 ms until the capture sees the request, usually a
    // fraction of a second to open the monitor but 1.2 s if every retry is needed, and up to 150 ms until the message
    // is sent. The rest is for the encoder and the network.
    static constexpr quint32 TIMEOUT_MS = 3000;

    // After a switch, other requests are either part of it or start the next restart at once
    static constexpr quint32 NEXT_SWITCH_MS = 1000;

    // The keys are those that the host has as pressed, as Windows key codes in the lower 8 bits. It ignores the
    // modifiers that come with a key event.
    static bool isSwitchKey(short keyCode, const QSet<quint32>& hostKeysDown);

    // The times are from SDL_GetTicks()
    void switchRequested(quint32 now);

    // The host moves the mouse itself this time
    void cancel() { m_Requests = 0; }

    // Returns true if the mouse must be moved now: at most once per request
    bool hdrModeReceived(quint32 now);

private:
    bool isExpired(quint32 now) const;

    int m_Requests = 0;
    quint32 m_WaitStart = 0;
    quint32 m_WaitTime = 0;
};

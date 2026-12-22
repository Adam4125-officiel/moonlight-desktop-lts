#pragma once

#include "SDL_compat.h"

#include <QHash>
#include <QSet>
#include <QVector>

// These decide which key and controller events the host gets around the stream menu. While the menu is open it gets
// none. After that, whatever is still held stays here until it is let go.

class KeyGate
{
public:
    // Must get every key event except repeats. Returns true if the host must not see it.
    bool handleKey(SDL_Scancode key, bool pressed);

    // The caller must release all keys on the host when opening
    void open();
    void close();

private:
    bool m_Open = false;
    QSet<int> m_HostKeys; // The host may think that these are down
    QSet<int> m_LocalKeys; // Down here, but not on the host
};

// The state of a controller as in Moonlight's GamepadState
struct PadState
{
    int buttons = 0;
    unsigned char lt = 0, rt = 0;
    short lsX = 0, lsY = 0; // Up is positive
    short rsX = 0, rsY = 0;
};

class PadGate
{
public:
    enum class Step
    {
        None,
        Up,
        Down,
        Left,
        Right
    };

    // Both need the state of the controller right now. The caller must send a neutral state after opening.
    void open(const PadState& state);
    void close(const PadState& state);

    // Must get every button event, before the filter is used. Returns true if the host must not see it.
    bool handleButton(int button, bool pressed);

    // One step each time the left stick is pushed far enough. Only for while the menu is open.
    Step handleStick(const PadState& state);

    // What the host may see
    PadState filter(const PadState& state);

    // False if filter() changes nothing
    bool isActive() const;

private:
    static Step stickDirection(const PadState& state, int threshold);

    bool m_Open = false;
    Step m_StickStep = Step::None;

    // Held since the menu was open
    int m_LocalButtons = 0;
    bool m_LocalLt = false, m_LocalRt = false;
    bool m_LocalLs = false, m_LocalRs = false;
};

// The buttons of this PC's mouse. Once the mouse is freed, their releases no longer reach the host, so whatever is
// still held then has to be released right away.
class MouseGate
{
public:
    // Must get every button event. Returns true if it must be ignored: it releases a button that release() already
    // released on the host, and must neither be sent again nor capture the mouse.
    bool handleButton(int button, bool pressed);

    // The host got a press of hostButton for this button (they differ with swapped buttons)
    void sent(int button, int hostButton) { m_HostButtons.insert(button, hostButton); }

    // Returns the buttons that the caller must now release on the host
    QVector<int> release();

private:
    QHash<int, int> m_HostButtons; // Down on the host, by the button of this PC
    QSet<int> m_LocalButtons; // Still down here, but released on the host
};

// What entering or leaving full screen does to the capture of the mouse
enum class FullScreenCapture
{
    Keep,
    Capture,
    Free,
    Unlock // Release only the pointer region lock
};

// Full screen captures. Leaving it only frees what would trap the pointer: the capture in game (relative) mouse mode,
// or else a pointer region lock. In remote desktop mouse mode, the pointer can leave the window while captured.
FullScreenCapture captureAfterFullScreenChange(bool fullScreen, bool gameMouse, bool captured, bool locked);

// Fingers on the touchpads of one controller
class TouchGate
{
public:
    enum class Event
    {
        Down,
        Move,
        Up
    };

    // Returns true if the host must not see the event
    bool handleFinger(int touchpad, int finger, Event event);

    // Returns true if the host must be told to cancel all touches
    bool open();
    void close() { m_Open = false; }

private:
    bool m_Open = false;
    QSet<int> m_HostFingers;
};

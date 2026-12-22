#include "hostkeys.h"

#include <Limelight.h>

namespace {

// Windows key codes. Their VK_ names are macros in the Windows headers.
constexpr short KEY_TAB = 0x09;
constexpr short KEY_ENTER = 0x0D;
constexpr short KEY_ESCAPE = 0x1B;
constexpr short KEY_D = 0x44;
constexpr short KEY_G = 0x47;
constexpr short KEY_LEFT_WINDOWS = 0x5B;
constexpr short KEY_F1 = 0x70;
constexpr short KEY_F4 = 0x73;
constexpr short KEY_F11 = 0x7A;
constexpr short KEY_LEFT_SHIFT = 0xA0;
constexpr short KEY_LEFT_CTRL = 0xA2;
constexpr short KEY_LEFT_ALT = 0xA4;

char modifierFlag(short key)
{
    switch (key) {
    case KEY_LEFT_SHIFT:
        return MODIFIER_SHIFT;
    case KEY_LEFT_CTRL:
        return MODIFIER_CTRL;
    case KEY_LEFT_ALT:
        return MODIFIER_ALT;
    default:
        // Not MODIFIER_META: GeForce Experience drops every event with it, and Sunshine doesn't need it
        return 0;
    }
}

HostKeyEvent makeEvent(short key, bool pressed, char modifiers)
{
    if (key == KEY_LEFT_WINDOWS) {
        modifiers |= MODIFIER_EXTENDED;
    }
    return { short(key | 0x8000), pressed, modifiers };
}

}

const QVector<HostKeys>& hostKeysForMenu()
{
    static const QVector<HostKeys> list = {
        { "Esc", {}, KEY_ESCAPE },
        { "Alt+F4", { KEY_LEFT_ALT }, KEY_F4, false },
        { "Alt+Enter", { KEY_LEFT_ALT }, KEY_ENTER },
        { "Windows key", {}, KEY_LEFT_WINDOWS },
        { "Win+D (desktop)", { KEY_LEFT_WINDOWS }, KEY_D },
        { "Win+G (Game Bar)", { KEY_LEFT_WINDOWS }, KEY_G },
        { "Ctrl+Shift+Esc (Task Manager)", { KEY_LEFT_CTRL, KEY_LEFT_SHIFT }, KEY_ESCAPE },
        { "Shift+Tab (Steam overlay)", { KEY_LEFT_SHIFT }, KEY_TAB },
        { "F11", {}, KEY_F11 },
    };
    return list;
}

HostKeys hostKeysForMonitor(int index)
{
    return { "", { KEY_LEFT_CTRL, KEY_LEFT_ALT, KEY_LEFT_SHIFT }, short(KEY_F1 + index) };
}

QVector<HostKeyEvent> hostKeysDown(const HostKeys& keys)
{
    QVector<HostKeyEvent> events;
    char flags = 0;
    for (short modifier : keys.modifiers) {
        flags |= modifierFlag(modifier);
        events.append(makeEvent(modifier, true, flags));
    }
    events.append(makeEvent(keys.key, true, flags));
    return events;
}

QVector<HostKeyEvent> hostKeysUp(const HostKeys& keys)
{
    char flags = 0;
    for (short modifier : keys.modifiers) {
        flags |= modifierFlag(modifier);
    }

    QVector<HostKeyEvent> events;
    events.append(makeEvent(keys.key, false, flags));
    for (int i = int(keys.modifiers.size()) - 1; i >= 0; i--) {
        flags &= ~modifierFlag(keys.modifiers.at(i));
        events.append(makeEvent(keys.modifiers.at(i), false, flags));
    }
    return events;
}

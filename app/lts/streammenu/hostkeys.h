#pragma once

#include <QVector>

// Key combinations that the menu presses on the host
struct HostKeys
{
    const char* label;
    QVector<short> modifiers; // Windows key codes, in the order in which they go down
    short key;
    bool hasDigit = true; // In the menu. Not for what a slip must not press.
};

// One call of LiSendKeyboardEvent2()
struct HostKeyEvent
{
    short keyCode;
    bool pressed;
    char modifiers;
};

// The ones offered in the "Send keys" submenu
const QVector<HostKeys>& hostKeysForMenu();

// Ctrl+Alt+Shift+F1 is the first monitor (index 0). Sunshine and Apollo handle F1 to F13 themselves.
HostKeys hostKeysForMonitor(int index);

// Modifiers go down first and up last. Send the second list a moment later: games that look at the keyboard once per
// frame would miss a shorter press.
QVector<HostKeyEvent> hostKeysDown(const HostKeys& keys);
QVector<HostKeyEvent> hostKeysUp(const HostKeys& keys);

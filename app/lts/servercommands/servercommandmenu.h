#pragma once

#include "SDL_compat.h"

#include <QSet>
#include <QString>
#include <QStringList>

// The list of server commands shown on the stream: its text, its pages and its keys.
// It knows nothing about the host, the overlay or threads. See ServerCommands for those.
class ServerCommandMenu
{
public:
    static constexpr int COMMANDS_PER_PAGE = 9;

    // Keeps each line within the 1024 pixels at which the overlay would wrap it, and a full page
    // within the overlay's 1024 byte buffer
    static constexpr int MAX_LABEL_LENGTH = 40;

    enum class Effect
    {
        None,
        Redraw, // Another page
        Close,
        Run     // Closed, and the command at 'index' must be sent
    };

    struct KeyResult
    {
        bool swallow = false; // The host must not see this key event
        Effect effect = Effect::None;
        int index = -1;       // In the host's list
    };

    // The list was asked for but isn't there yet. Keys are already taken, but run nothing.
    void open();

    // The names in the host's order
    void setCommands(const QStringList& names);

    void close();

    bool isOpen() const { return m_State != State::Closed; }
    bool isLoading() const { return m_State == State::Loading; }

    // Must get every key event except repeats, even while the list is closed. Keys are matched by position,
    // because the top row has no digits on some layouts (AZERTY).
    KeyResult handleKey(SDL_Scancode key, bool pressed);

    // What to show while the list is open
    QString text() const;

    // The name as shown, which is always short printable ASCII: the overlay's font has nothing else
    QString label(int index) const;
    static QString makeLabel(const QString& name, int index);

private:
    enum class State
    {
        Closed,
        Loading,
        List
    };

    KeyResult handleKeyDown(SDL_Scancode key);
    int pageCount() const;

    State m_State = State::Closed;
    QStringList m_Names;
    int m_Page = 0;

    // Keys whose key down event we kept from the host. It must not get their key up event either,
    // which often comes after the list was closed.
    QSet<int> m_SwallowedKeys;
};

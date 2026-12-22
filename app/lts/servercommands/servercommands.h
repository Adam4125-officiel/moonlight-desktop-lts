#pragma once

#include "SDL_compat.h"

#include <QSharedPointer>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

class NvComputer;

// Pushed as SDL_USEREVENT. It never carries a pointer, so it can be dropped at any time.
#define SDL_CODE_SERVER_COMMANDS 300

// Gets the list of an Apollo host's server commands and runs them while streaming. The stream menu shows them.
//
// Everything here runs on the thread of the SDL event loop. The network requests run on the global thread
// pool and only share an object that outlives us, so this can be destroyed while they are running.
class ServerCommands
{
public:
    // Called from handleUserEvent()
    struct Callbacks
    {
        // Either the names in the host's order or, if there are none, the reason
        std::function<void(const QStringList& names, const QString& error)> loaded;

        // The result of run()
        std::function<void(const QString& message)> sent;
    };

    ServerCommands(QSharedPointer<NvComputer> computer, Callbacks callbacks);
    ~ServerCommands();

    ServerCommands(const ServerCommands&) = delete;
    ServerCommands& operator=(const ServerCommands&) = delete;

    // Whether the shortcut exists at all. If not, the host must get it like any other key.
    bool isAvailable() const { return m_Available; }

    // Whether the host is known to have commands that this device may run
    bool hasCommands() const;

    // Commands are sent by index, so load the list each time before showing it
    void load();
    void cancelLoading();

    // The label is only for the message about the result. Returns false if the last command is still being sent.
    bool run(int index, const QString& label);

    // Handles SDL_CODE_SERVER_COMMANDS
    void handleUserEvent();

private:
    struct Shared;
    struct Result;

    void handleResult(const Result& result);

    QSharedPointer<NvComputer> m_Computer;
    Callbacks m_Callbacks;
    bool m_Available;
    bool m_Sending = false;

    std::shared_ptr<Shared> m_Shared;
};

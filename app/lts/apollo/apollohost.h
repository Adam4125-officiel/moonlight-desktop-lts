#pragma once

#include <QString>
#include <QStringList>

// What an Apollo host tells us about itself in /serverinfo. A default constructed object means
// "not an Apollo host", and everything must then behave like stock Moonlight.
//
// Plain data without a lock. In NvComputer it is protected by NvComputer::lock: copy it under the
// read lock (NvComputer::copyApolloHost() does) and work on the copy.
struct ApolloHost
{
    // Same values as crypto::PERM in the host's src/crypto.h
    enum Permission : quint32
    {
        PERM_INPUT_KEYBOARD = 0x00001000,
        PERM_CLIPBOARD_SET  = 0x00010000,
        PERM_CLIPBOARD_READ = 0x00020000,
        PERM_SERVER_COMMAND = 0x00100000,
        PERM_LIST           = 0x01000000,
        PERM_VIEW           = 0x02000000,
        PERM_LAUNCH         = 0x04000000,
    };

    enum class Access
    {
        Unknown, // Not an Apollo host, or it has not told us over HTTPS yet. Never treat this as denied.
        Denied,
        Allowed
    };

    // The host takes the command index as one byte
    static constexpr int MAX_SERVER_COMMANDS = 256;
    static constexpr int MAX_SERVER_COMMAND_LENGTH = 128;

    // The host sent a valid Permission field, over HTTP or HTTPS. HTTP is not authenticated, so this
    // alone is only good enough for things like offering a pairing method.
    bool isApollo = false;

    // The Apollo fields came over HTTPS, so Apollo parameters may be sent to this host.
    // The fields below are only filled in from such a reply.
    bool isConfirmed = false;

    quint32 permissions = 0;
    bool virtualDisplayCapable = false;
    bool virtualDisplayDriverReady = false;
    bool displaySwitchCapable = false; // apollo-lts: /actions/displays lists and switches monitors

    // In the host's order, because a command is sent as its index in this list. Names may be empty.
    // This is text from the host: display it with Text.PlainText only.
    QStringList serverCommands;

    bool operator==(const ApolloHost& other) const
    {
        return isApollo == other.isApollo &&
                isConfirmed == other.isConfirmed &&
                permissions == other.permissions &&
                virtualDisplayCapable == other.virtualDisplayCapable &&
                virtualDisplayDriverReady == other.virtualDisplayDriverReady &&
                displaySwitchCapable == other.displaySwitchCapable &&
                serverCommands == other.serverCommands;
    }

    bool operator!=(const ApolloHost& other) const
    {
        return !operator==(other);
    }

    // Missing or malformed fields give a host that is not Apollo
    static ApolloHost fromServerInfo(const QString& serverInfo, bool overHttps);

    // Returns the app's UUID exactly as the host sent it (it compares case-sensitively),
    // or an empty string if it isn't a UUID
    static QString validateAppUuid(const QString& uuid);

    // Takes over a newer reply from the same host. Returns true if anything changed.
    bool update(const ApolloHost& newer);

    // Joining or resuming a running app. The host also accepts the launch permission for this.
    Access viewAccess() const { return access(PERM_VIEW | PERM_LAUNCH); }
    // Starting an app
    Access launchAccess() const { return access(PERM_LAUNCH); }
    Access keyboardAccess() const { return access(PERM_INPUT_KEYBOARD); }
    Access serverCommandAccess() const { return access(PERM_SERVER_COMMAND); }
    Access clipboardReadAccess() const { return access(PERM_CLIPBOARD_READ); }
    Access clipboardSetAccess() const { return access(PERM_CLIPBOARD_SET); }

private:
    // Any of the bits in the mask is enough
    Access access(quint32 mask) const
    {
        if (!isConfirmed) {
            return Access::Unknown;
        }

        return (permissions & mask) ? Access::Allowed : Access::Denied;
    }
};

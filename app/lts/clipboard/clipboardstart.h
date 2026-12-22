#pragma once

#include "clipboardsync.h"

#include "lts/apollo/apollohost.h"

#include <memory>

class NvComputer;

// Pushed as SDL_USEREVENT when ClipboardSync::processReplies() must be called. It has no data, so it can be
// dropped at any time.
#define SDL_CODE_CLIPBOARD 400

// What this host is known to allow. Only call these if the user turned the setting on.
inline ClipboardSync::Config clipboardConfig(const ApolloHost& host)
{
    // Apollo asks for the view or launch permission too. An unknown permission is not enough here.
    const bool canView = host.viewAccess() == ApolloHost::Access::Allowed;

    ClipboardSync::Config config;
    config.enabled = true;
    config.canSend = canView && host.clipboardSetAccess() == ApolloHost::Access::Allowed;
    config.canFetch = canView && host.clipboardReadAccess() == ApolloHost::Access::Allowed;
    return config;
}

// Returns null if the host isn't a confirmed Apollo host, or allows neither direction.
// Call it on the thread of the SDL event loop, and use and destroy the result there.
std::unique_ptr<ClipboardSync> startClipboardSync(const NvComputer& computer);

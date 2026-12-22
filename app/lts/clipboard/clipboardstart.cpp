#include "clipboardstart.h"

#ifdef Q_OS_WIN32
#include "httpclipboardtransport.h"
#include "winclipboard.h"

#include "backend/nvcomputer.h"

#include "SDL_compat.h"

#include <QDebug>

std::unique_ptr<ClipboardSync> startClipboardSync(const NvComputer& computer)
{
    ApolloHost host;
    NvAddress address;
    uint16_t httpsPort;
    QSslCertificate certificate;
    {
        QReadLocker locker(&computer.lock);
        host = computer.apolloHost;
        address = computer.activeAddress;
        httpsPort = computer.activeHttpsPort;
        certificate = computer.serverCert;
    }

    const ClipboardSync::Config config = clipboardConfig(host);
    if ((!config.canSend && !config.canFetch) || address.isNull() || httpsPort == 0 || certificate.isNull()) {
        qInfo("Clipboard sync: not available with this host");
        return nullptr;
    }

    qInfo("Clipboard sync: sending %s, fetching %s",
          config.canSend ? "on" : "not allowed by the host",
          config.canFetch ? "on" : "not allowed by the host");

    return std::make_unique<ClipboardSync>(config, std::make_unique<WinClipboard>(),
                                           std::make_shared<HttpClipboardTransport>(address, httpsPort, certificate),
                                           []() {
        SDL_Event event = {};
        event.type = SDL_USEREVENT;
        event.user.code = SDL_CODE_CLIPBOARD;
        SDL_PushEvent(&event);
    });
}
#else
// There is only an adapter for the Windows clipboard
std::unique_ptr<ClipboardSync> startClipboardSync(const NvComputer&)
{
    return nullptr;
}
#endif

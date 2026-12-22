#pragma once

#include "clipboardsync.h"

#include "backend/nvaddress.h"

#include <QMutex>
#include <QSslCertificate>

class ClipboardRequestManager;

// The requests to the host, through NvHTTP
class HttpClipboardTransport : public ClipboardTransport
{
public:
    // None of these may be empty
    HttpClipboardTransport(const NvAddress& address, uint16_t httpsPort, const QSslCertificate& certificate);

    Reply get() override;
    Reply post(const QByteArray& body) override;
    void cancel() override;

private:
    Reply request(const QByteArray* postBody);

    const NvAddress m_Address;
    const uint16_t m_HttpsPort;
    const QSslCertificate m_Certificate;
    bool m_FailureLogged = false;

    QMutex m_Lock;
    bool m_Cancelled = false; // Protected by m_Lock
    ClipboardRequestManager* m_Manager = nullptr; // Set during a request. Protected by m_Lock.
};

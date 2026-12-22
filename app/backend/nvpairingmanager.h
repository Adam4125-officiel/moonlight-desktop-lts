#pragma once

#include "identitymanager.h"
#include "nvhttp.h"

class NvPairingManager
{
public:
    enum PairState
    {
        PAIRED,
        PIN_WRONG,
        FAILED,
        ALREADY_IN_PROGRESS
    };

    explicit NvPairingManager(NvComputer* computer);

    ~NvPairingManager();

    PairState
    pair(QString appVersion, QString pin, QSslCertificate& serverCert,
         QString otpPassphrase = QString(), QByteArray otpSessionId = QByteArray()); // moonlight-lts: see pairWithOtp()

    // moonlight-lts: whether the host is an Apollo host, which pairWithOtp() needs. Throws like NvHTTP.
    bool isApolloHost();

    // moonlight-lts: pair with Apollo's one-time PIN. A failed attempt leaves no session on the host, so the next one
    // can use the same session ID.
    PairState
    pairWithOtp(QString appVersion, QString pin, QString passphrase, QByteArray sessionId, QSslCertificate& serverCert);

private:
    void endOtpSession(const QByteArray& sessionId); // moonlight-lts: one-time-PIN pairing

    NvHTTP m_Http;
};

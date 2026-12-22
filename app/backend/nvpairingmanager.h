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
         QString otpPassphrase = QString()); // moonlight-lts: if not null, pin is Apollo's one-time PIN

    // moonlight-lts: whether the host is an Apollo host, which pair() needs for a one-time PIN. Throws like NvHTTP.
    bool isApolloHost();

private:
    NvHTTP m_Http;
};

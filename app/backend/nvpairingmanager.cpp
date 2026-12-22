#include "nvpairingmanager.h"

#include <Limelight.h>

#include "lts/pairing/otpauth.h" // moonlight-lts: one-time-PIN pairing

#include <QDebug>
#include <QRandomGenerator> // moonlight-lts: one-time-PIN pairing
#include <QScopedPointer>
#include <QUrl>

// moonlight-lts: Apollo answers one-time-PIN requests at once. A host that ignores otpauth waits for a PIN instead.
#define OTP_REQUEST_TIMEOUT_MS 10000

namespace {
struct PairingContextDeleter
{
    static inline void cleanup(PPAIRING_CONTEXT ctx)
    {
        LiFreePairingContext(ctx);
    }
};

struct HttpRequestDataDeleter
{
    static inline void cleanup(PHTTP_REQUEST_DATA req)
    {
        LiFreeHttpRequestData(req);
    }
};
}

NvPairingManager::NvPairingManager(NvComputer* computer) :
    m_Http(computer)
{
}

NvPairingManager::~NvPairingManager()
{
}

// moonlight-lts: one-time-PIN pairing
bool NvPairingManager::isApolloHost()
{
    // Apollo always sends this element, with the value 0 over HTTP. Other hosts don't have it.
    return !NvHTTP::getXmlString(m_Http.getServerInfo(NvHTTP::NVLL_ERROR), "Permission").isEmpty();
}

NvPairingManager::PairState
NvPairingManager::pair(QString appVersion, QString pin, QSslCertificate& serverCert, QString otpPassphrase)
{
    QByteArray uniqueIdUtf8 = m_Http.useTrueUid() ? IdentityManager::get()->getUniqueId().toUtf8()
                                                   : QByteArray("0123456789ABCDEF");
    // moonlight-lts: the host uses this ID only to tell pairing sessions apart, and refuses a new session while a
    // cancelled normal pairing with the same ID still waits for its PIN (5 minutes). So use a new one.
    const bool useOtp = !otpPassphrase.isNull();
    bool otpSent = false;
    if (useOtp) {
        uniqueIdUtf8 = QByteArray::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0');
    }
    QByteArray pinUtf8 = pin.toUtf8();
    QByteArray clientCertPem = IdentityManager::get()->getCertificate();
    QByteArray clientKeyPem = IdentityManager::get()->getPrivateKey();
    QByteArray appVersionUtf8 = appVersion.toUtf8();

    PAIRING_CONFIG config = {};
    config.uniqueId = uniqueIdUtf8.constData();
    config.pin = pinUtf8.constData();
    config.clientCertPem = clientCertPem.constData();
    config.clientKeyPem = clientKeyPem.constData();
    config.appVersion = appVersion.isEmpty() ? nullptr : appVersionUtf8.constData();

    QScopedPointer<PAIRING_CONTEXT, PairingContextDeleter> ctx(LiAllocatePairingContext(&config));
    if (!ctx) {
        qCritical() << "Failed to allocate pairing context";
        return PairState::FAILED;
    }

    auto buildRequestUrl = [this](const HTTP_REQUEST_DATA* reqData) {
        QUrl url(reqData->useHttps ? m_Http.m_BaseUrlHttps : m_Http.m_BaseUrlHttp);
        if (reqData->path != nullptr) {
            url.setPath(QString::fromUtf8(reqData->path));
        }
        if (reqData->query != nullptr) {
            url.setQuery(QString::fromUtf8(reqData->query));
        }
        return url;
    };

    QByteArray prevBody;
    QSslCertificate unverifiedServerCert;
    int status = LI_PS_SEND_REQ;

    while (true) {
        PHTTP_REQUEST_DATA reqData = nullptr;
        const uint8_t* prevBodyPtr = prevBody.isEmpty() ? nullptr
                                                        : reinterpret_cast<const uint8_t*>(prevBody.constData());
        status = LiNextPairingStep(ctx.data(), &reqData, prevBodyPtr, static_cast<size_t>(prevBody.size()));
        if (status != LI_PS_SEND_REQ || reqData == nullptr) {
            break;
        }

        QScopedPointer<HTTP_REQUEST_DATA, HttpRequestDataDeleter> req(reqData);

        if (req->unverifiedCertPem != nullptr) {
            unverifiedServerCert = QSslCertificate(QByteArray(req->unverifiedCertPem));
            if (unverifiedServerCert.isNull()) {
                Q_ASSERT(!unverifiedServerCert.isNull());
                qCritical() << "Failed to parse plaincert";
                prevBody.clear();
                continue;
            }

            // Pin this cert for TLS until pairing is complete. If successful, we will propagate
            // the cert into the NvComputer object and persist it.
            m_Http.setServerCert(unverifiedServerCert);
        }

        QUrl url = buildRequestUrl(req.data());
        // moonlight-lts: add otpauth to the first pairing request (getservercert), or don't send it at all
        const bool isOtpRequest = useOtp && !otpSent && url.path() == "/pair";
        if (isOtpRequest) {
            QByteArray query(req->query);
            if (!OtpAuth::appendToQuery(query, pin, otpPassphrase)) {
                qCritical() << "Failed to prepare the one-time PIN request";
                return PairState::FAILED;
            }
            url.setQuery(QString::fromUtf8(query));
            otpSent = true;
            qInfo() << "Sending one-time PIN pairing request";
        }
        QByteArray postBody;
        const QByteArray* postBodyPtr = nullptr;
        if (req->postBody != nullptr) {
            postBody = QByteArray::fromRawData(reinterpret_cast<const char*>(req->postBody),
                                               static_cast<int>(req->postBodyLength));
            postBodyPtr = &postBody;
        }

        QString contentType = req->contentType != nullptr ? QString::fromUtf8(req->contentType) : QString();

        try {
            prevBody = m_Http.openConnectionToByteArray(url,
                                                        postBodyPtr,
                                                        contentType,
                                                        // moonlight-lts: NVLL_NONE keeps otpauth out of the log
                                                        isOtpRequest ? OTP_REQUEST_TIMEOUT_MS : static_cast<int>(req->timeoutMs),
                                                        isOtpRequest ? NvHTTP::NVLL_NONE : NvHTTP::NVLL_VERBOSE);
            if (isOtpRequest) {
                NvHTTP::verifyResponseStatus(QString::fromUtf8(prevBody)); // moonlight-lts: report the host's reason
            }
        }
        catch (...) {
            PHTTP_REQUEST_DATA unpairReqData = nullptr;
            int errStatus = LiNextPairingStep(ctx.data(), &unpairReqData, nullptr, 0);
            if (errStatus == LI_PS_SEND_REQ && unpairReqData != nullptr) {
                QScopedPointer<HTTP_REQUEST_DATA, HttpRequestDataDeleter> unpairReq(unpairReqData);
                try {
                    m_Http.openConnectionToByteArray(buildRequestUrl(unpairReq.data()),
                                                     nullptr,
                                                     QString(),
                                                     static_cast<int>(unpairReq->timeoutMs));
                }
                catch (...) {}
                throw;
            }
            else if (errStatus != LI_PS_MISSING_RESP) {
                // If an /unpair cleanup request itself failed, preserve the underlying terminal error.
                status = errStatus;
                break;
            }
            else {
                throw;
            }
        }
    }

    switch (status) {
    case LI_PS_OK:
        if (unverifiedServerCert.isNull()) {
            return PairState::FAILED;
        }
        serverCert = unverifiedServerCert;
        return PairState::PAIRED;
    case LI_PS_INCORRECT_PIN:
        return PairState::PIN_WRONG;
    case LI_PS_ALREADY_IN_PROGRESS:
        return PairState::ALREADY_IN_PROGRESS;
    default:
        return PairState::FAILED;
    }
}

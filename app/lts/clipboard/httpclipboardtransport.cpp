#include "httpclipboardtransport.h"

#include "backend/nvhttp.h"

#include <QDebug>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

#define REQUEST_TIMEOUT_MS 5000

// Adds to NvHTTP what clipboard contents need. For a single request.
class ClipboardRequestManager : public QNetworkAccessManager
{
public:
    explicit ClipboardRequestManager(const QSslCertificate& certificate) : m_Certificate(certificate) {}

    int httpStatus() const { return m_HttpStatus; }
    bool isTooLarge() const { return m_TooLarge; }

    void abort()
    {
        if (m_Reply) {
            m_Reply->abort();
        }
    }

protected:
    QNetworkReply* createRequest(Operation operation, const QNetworkRequest& originalRequest, QIODevice* data) override
    {
        // The text must not follow a redirect to somewhere else
        QNetworkRequest request(originalRequest);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

        QNetworkReply* reply = QNetworkAccessManager::createRequest(operation, request, data);
        m_Reply = reply;

        // NvHTTP compares the certificate only if Qt doesn't trust it anyway. Nothing was sent yet at this point.
        connect(reply, &QNetworkReply::encrypted, this, [this, reply]() {
            if (reply->sslConfiguration().peerCertificate() != m_Certificate) {
                reply->abort();
            }
        });

        connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply]() {
            m_HttpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        });

        // NvHTTP reads the reply at the end, so it is all still there
        connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
            if (reply->bytesAvailable() > ClipboardSync::MAX_TRANSFER_BYTES) {
                m_TooLarge = true;
                reply->abort();
            }
        });

        return reply;
    }

private:
    const QSslCertificate m_Certificate;
    QPointer<QNetworkReply> m_Reply;
    int m_HttpStatus = 0;
    bool m_TooLarge = false;
};

HttpClipboardTransport::HttpClipboardTransport(const NvAddress& address, uint16_t httpsPort,
                                               const QSslCertificate& certificate)
    : m_Address(address),
      m_HttpsPort(httpsPort),
      m_Certificate(certificate)
{
}

ClipboardTransport::Reply HttpClipboardTransport::get()
{
    return request(nullptr);
}

ClipboardTransport::Reply HttpClipboardTransport::post(const QByteArray& body)
{
    return request(&body);
}

void HttpClipboardTransport::cancel()
{
    QMutexLocker locker(&m_Lock);
    m_Cancelled = true;
    if (m_Manager) {
        // Runs in the event loop that NvHTTP waits in
        QMetaObject::invokeMethod(m_Manager, [manager = m_Manager]() { manager->abort(); }, Qt::QueuedConnection);
    }
}

ClipboardTransport::Reply HttpClipboardTransport::request(const QByteArray* postBody)
{
    ClipboardRequestManager manager(m_Certificate);
    {
        QMutexLocker locker(&m_Lock);
        if (m_Cancelled) {
            return Reply();
        }
        m_Manager = &manager;
    }

    Reply reply;
    try {
        NvHTTP http(m_Address, m_HttpsPort, m_Certificate, true, &manager);
        QUrl url(http.m_BaseUrlHttps);
        url.setPath("/actions/clipboard");
        url.setQuery("type=text");

        // NvHTTP never logs a body, but we also want no line for each focus change while a host doesn't answer
        reply.body = http.openConnectionToByteArray(url, postBody, "text/plain; charset=utf-8", REQUEST_TIMEOUT_MS,
                                                    NvHTTP::NVLL_NONE);
        if (manager.httpStatus() == 200) {
            reply.status = Status::Ok;
        }
    } catch (const std::exception&) {
        // The message may contain text from the host, and the status says enough
    }

    bool cancelled;
    {
        QMutexLocker locker(&m_Lock);
        m_Manager = nullptr;
        cancelled = m_Cancelled;
    }

    if (reply.status == Status::Ok) {
        return reply;
    }
    reply.body.clear();

    if (manager.isTooLarge()) {
        reply.status = Status::TooLarge;
    }
    else if (manager.httpStatus() == 404) {
        reply.status = Status::Unknown;
        qInfo("Clipboard sync: the host doesn't support it (HTTP 404). Not trying again during this stream.");
    }
    else if (manager.httpStatus() / 100 == 4) {
        reply.status = Status::Denied;
        qInfo("Clipboard sync: the host refused to %s text (HTTP %d). Not trying again during this stream.",
              postBody ? "take" : "give", manager.httpStatus());
    }
    else if (!cancelled && !m_FailureLogged) {
        m_FailureLogged = true;
        qWarning("Clipboard sync: a request failed (HTTP %d). Further failures during this stream are not logged.",
                 manager.httpStatus());
    }

    return reply;
}

#include "updatedownloader.h"

#include <QDebug>

namespace {

constexpr int k_StallTimeoutMs = 30 * 1000;
constexpr int k_MaxRedirects = 5;
constexpr qint64 k_ReadBufferSize = 1024 * 1024;

}

UpdateDownloader::UpdateDownloader(QObject* parent)
    : UpdateDownloader(new QNetworkAccessManager(), k_StallTimeoutMs, parent)
{
}

UpdateDownloader::UpdateDownloader(QNetworkAccessManager* network, int stallTimeoutMs, QObject* parent)
    : QObject(parent),
      m_Network(network),
      m_Reply(nullptr),
      m_MaxSize(0),
      m_Received(0),
      m_Redirects(0)
{
    m_Network->setParent(this);

    m_StallTimer.setSingleShot(true);
    m_StallTimer.setInterval(stallTimeoutMs);
    connect(&m_StallTimer, &QTimer::timeout, this, [this] {
        fail(QStringLiteral("the transfer stalled"));
    });
}

UpdateDownloader::~UpdateDownloader()
{
    if (m_Reply) {
        dropReply();
        if (m_File.isOpen()) {
            m_File.remove();
        }
    }
}

void UpdateDownloader::downloadToMemory(const QUrl& url, qint64 maxSize)
{
    if (m_Reply) {
        qWarning() << "An update download is already running";
        return;
    }

    start(url, maxSize);
}

void UpdateDownloader::downloadToFile(const QUrl& url, qint64 maxSize, const QString& path)
{
    if (m_Reply) {
        qWarning() << "An update download is already running";
        return;
    }

    // Unbuffered, so that every write error shows up in write()
    m_File.setFileName(path);
    if (!m_File.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered)) {
        fail(QStringLiteral("could not create the file: ") + m_File.errorString());
        return;
    }

    start(url, maxSize);
}

void UpdateDownloader::cancel()
{
    if (m_Reply) {
        fail(QStringLiteral("cancelled"));
    }
}

bool UpdateDownloader::isAllowedUrl(const QUrl& url, bool isRedirect)
{
    if (!url.isValid() || url.scheme() != QStringLiteral("https") || url.port(443) != 443 || !url.userInfo().isEmpty()) {
        return false;
    }

    const QString host = url.host();
    return host == QStringLiteral("github.com") ||
            host.endsWith(QStringLiteral(".githubusercontent.com")) ||
            (!isRedirect && host == QStringLiteral("api.github.com"));
}

void UpdateDownloader::start(const QUrl& url, qint64 maxSize)
{
    m_MaxSize = maxSize;
    m_Received = 0;
    m_Redirects = 0;
    m_RateLimited = false;

    if (!isAllowedUrl(url, false)) {
        fail(QStringLiteral("the URL is not allowed"));
        return;
    }
    sendRequest(url);
}

void UpdateDownloader::sendRequest(const QUrl& url)
{
    QNetworkRequest request(url);

    // Redirects are followed by followRedirect() only
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    // Without saved cookies there are none to send
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);

    // Qt would send the language of the system, and would unpack compressed replies to any size
    request.setRawHeader("User-Agent", "MoonlightDesktopLTS-Updater");
    request.setRawHeader("Accept-Language", "en");
    request.setRawHeader("Accept-Encoding", "identity");

    m_Url = url;
    m_Reply = m_Network->get(request);
    m_Reply->setReadBufferSize(k_ReadBufferSize);
    connect(m_Reply, &QNetworkReply::readyRead, this, &UpdateDownloader::onReadyRead);
    connect(m_Reply, &QNetworkReply::finished, this, &UpdateDownloader::onFinished);
    m_StallTimer.start();
}

void UpdateDownloader::onReadyRead()
{
    if (receive()) {
        emit progress(m_Received);
    }
}

void UpdateDownloader::onFinished()
{
    if (!receive()) {
        return;
    }

    if (m_Reply->error() != QNetworkReply::NoError) {
        fail(m_Reply->errorString());
        return;
    }

    dropReply();
    m_File.close();

    const QByteArray data = std::move(m_Data);
    m_Data.clear();
    emit succeeded(data);
}

// Takes what has arrived. Returns false if this reply is done with, because of a redirect or a failure.
bool UpdateDownloader::receive()
{
    const int status = m_Reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    switch (status) {
    case 200:
        break;
    case 301:
    case 302:
    case 303:
    case 307:
    case 308:
        followRedirect();
        return false;
    case 0:
        fail(m_Reply->errorString());
        return false;
    default:
        // GitHub uses both. We only ask for public things, so there is no other reason for a 403.
        m_RateLimited = status == 403 || status == 429;
        fail(QStringLiteral("HTTP status %1").arg(status));
        return false;
    }

    while (true) {
        const QByteArray chunk = m_Reply->read(64 * 1024);
        if (chunk.isEmpty()) {
            return true;
        }

        // Counted here, because the size in the reply's header may be wrong
        m_Received += chunk.size();
        if (m_Received > m_MaxSize) {
            fail(QStringLiteral("the reply is larger than allowed"));
            return false;
        }

        if (!m_File.isOpen()) {
            m_Data += chunk;
        }
        else if (m_File.write(chunk) != chunk.size()) {
            fail(QStringLiteral("could not write the file: ") + m_File.errorString());
            return false;
        }
        m_StallTimer.start();
    }
}

void UpdateDownloader::followRedirect()
{
    const QUrl target = QUrl::fromEncoded(m_Reply->rawHeader("Location"), QUrl::StrictMode);
    const QUrl url = m_Url.resolved(target);

    if (target.isEmpty() || !isAllowedUrl(url, true)) {
        fail(QStringLiteral("the redirect target is not allowed"));
        return;
    }
    if (++m_Redirects > k_MaxRedirects) {
        fail(QStringLiteral("too many redirects"));
        return;
    }

    dropReply();
    sendRequest(url);
}

// Must be the last thing a function does, because the slots may start another download
void UpdateDownloader::fail(const QString& error)
{
    dropReply();
    m_Data.clear();

    // Open means that this download created it
    if (m_File.isOpen()) {
        m_File.remove();
    }

    emit failed(error);
}

void UpdateDownloader::dropReply()
{
    m_StallTimer.stop();
    if (m_Reply) {
        // Disconnected first, because abort() emits finished()
        m_Reply->disconnect(this);
        m_Reply->abort();
        m_Reply->deleteLater();
        m_Reply = nullptr;
    }
}

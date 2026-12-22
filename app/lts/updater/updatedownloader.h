#pragma once

#include <QByteArray>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QTimer>
#include <QUrl>

// Downloads one thing at a time over HTTPS from GitHub, to memory or to a new file. Nothing it returns is trusted:
// callers must verify signatures. Lives on the main thread and doesn't block it.
//
// Every download ends with exactly one succeeded() or failed(), which may be emitted before the call that caused it
// returns. A new download may be started from those slots. As with any QObject, use deleteLater() from a slot.
class UpdateDownloader : public QObject
{
    Q_OBJECT

public:
    explicit UpdateDownloader(QObject* parent = nullptr);
    ~UpdateDownloader() override;

    // More than maxSize bytes is a failure
    void downloadToMemory(const QUrl& url, qint64 maxSize);

    // The file must not exist yet. It is closed on success and removed on failure.
    void downloadToFile(const QUrl& url, qint64 maxSize, const QString& path);

    // Ends the download with failed(). Does nothing if there is none.
    void cancel();

    // Whether the last download failed because GitHub got too many requests from this network
    bool isRateLimited() const { return m_RateLimited; }

    // First request: github.com, its asset hosts and its API. Redirects: only github.com and its asset hosts.
    static bool isAllowedUrl(const QUrl& url, bool isRedirect);

signals:
    void progress(qint64 received);

    // data is empty for downloadToFile()
    void succeeded(const QByteArray& data);

    // The error is in English, for the log
    void failed(const QString& error);

protected:
    // For the unit tests, which replace the network. Takes ownership of the manager.
    UpdateDownloader(QNetworkAccessManager* network, int stallTimeoutMs, QObject* parent);

private slots:
    void onReadyRead();
    void onFinished();

private:
    void start(const QUrl& url, qint64 maxSize);
    void sendRequest(const QUrl& url);
    bool receive();
    void followRedirect();
    void fail(const QString& error);
    void dropReply();

    QNetworkAccessManager* m_Network;
    QNetworkReply* m_Reply;
    QTimer m_StallTimer;
    QUrl m_Url;
    QFile m_File;
    QByteArray m_Data;
    qint64 m_MaxSize;
    qint64 m_Received;
    int m_Redirects;
    bool m_RateLimited = false;
};

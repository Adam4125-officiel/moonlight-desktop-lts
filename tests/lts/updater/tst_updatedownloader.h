#pragma once

#include <QObject>

// The download client, against a server on this machine. See TestNetwork in the .cpp file.
class TestUpdateDownloader : public QObject
{
    Q_OBJECT

private slots:
    void allowedUrls_data();
    void allowedUrls();
    void refusesFirstUrl();

    void memoryDownload();
    void fileDownload();
    void requestHasNoUserData();
    void doesNotDecompress();

    void followsRedirects();
    void refusesRedirects_data();
    void refusesRedirects();
    void limitsRedirects();
    void ignoresRedirectBody();

    void limitsSize_data();
    void limitsSize();
    void refusesOtherStatus_data();
    void refusesOtherStatus();
    void refusesTruncatedReply();
    void stalls_data();
    void stalls();
    void slowIsNotStalled();

    void cancels();
    void cancelsFromProgress();
    void restartsFromFailed();
    void oneAtATime();
    void removesFileWhenDestroyed();
    void keepsExistingFile();
    void reportsWriteErrors();

    void refusesUntrustedCertificate();
};

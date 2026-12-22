#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QVersionNumber>

#include "lts/updater/ltsupdater.h" // moonlight-lts

class AutoUpdateChecker : public QObject
{
    Q_OBJECT

    // moonlight-lts: the signed updater, for LtsUpdateDialog.qml
    Q_PROPERTY(LtsUpdater* updater READ updater CONSTANT)

public:
    explicit AutoUpdateChecker(QObject *parent = nullptr);

    Q_INVOKABLE void start();

    LtsUpdater* updater() const { return m_Updater; } // moonlight-lts

signals:
    void onUpdateAvailable(QString newVersion, QString url);

private slots:
    void handleUpdateCheckRequestFinished(QNetworkReply* reply);

private:
    QString getPlatform();

    QVersionNumber m_CurrentVersion;
    QNetworkAccessManager* m_Nam;
    LtsUpdater* m_Updater; // moonlight-lts
};

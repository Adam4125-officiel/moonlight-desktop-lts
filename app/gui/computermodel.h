#pragma once

#include "backend/computermanager.h"
#include "streaming/session.h"

#include <QAbstractListModel>
#include <QVector>

class ComputerModel : public QAbstractListModel
{
    Q_OBJECT

    enum Roles
    {
        NameRole = Qt::UserRole,
        OnlineRole,
        PairedRole,
        BusyRole,
        WakeableRole,
        StatusUnknownRole,
        ServerSupportedRole,
        DetailsRole,
        UuidRole,
        ApolloRole // moonlight-lts: whether the host offers one-time-PIN pairing
    };

public:
    explicit ComputerModel(QObject* object = nullptr);

    // Must be called before any QAbstractListModel functions
    Q_INVOKABLE void initialize(ComputerManager* computerManager);

    QVariant data(const QModelIndex &index, int role) const override;

    int rowCount(const QModelIndex &parent) const override;

    virtual QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void deleteComputer(QString uuid);

    Q_INVOKABLE QString generatePinString();

    Q_INVOKABLE void pairComputer(int computerIndex, QString pin);

    // moonlight-lts: returns an error message for invalid input, otherwise pairingCompleted() follows.
    // Takes the UUID because the list can change while the user types. Attempts share one session on the host
    // until the caller asks for a new one.
    Q_INVOKABLE QString pairComputerWithOtp(QString uuid, QString pin, QString passphrase, bool newSession);

    Q_INVOKABLE void testConnectionForComputer(int computerIndex);

    Q_INVOKABLE void wakeComputer(int computerIndex);

    Q_INVOKABLE void renameComputer(QString uuid, QString name);

    Q_INVOKABLE Session* createSessionForCurrentGame(int computerIndex);

signals:
    void pairingCompleted(QVariant error);
    void connectionTestCompleted(int result, QString blockedPorts);

private slots:
    void handleComputerStateChanged(QSharedPointer<NvComputer> computer);

    void handlePairingCompleted(QSharedPointer<NvComputer> computer, QString error);

private:
    QVector<QSharedPointer<NvComputer>> m_Computers;
    ComputerManager* m_ComputerManager;
    QString m_PairingComputerUuid;
    QByteArray m_OtpSessionId; // moonlight-lts: one-time-PIN pairing
};

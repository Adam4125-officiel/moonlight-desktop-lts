#pragma once

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>
#include <memory>

using Handler = std::function<void(QTcpSocket*)>;

// Answers each request with the handler of its path
class TestServer
{
public:
    explicit TestServer(QTcpServer* server = new QTcpServer()) : m_Server(server)
    {
        QObject::connect(server, &QTcpServer::pendingConnectionAvailable, server, [this] {
            while (QTcpSocket* socket = m_Server->nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { read(socket); });
                read(socket);
            }
        });
        if (!server->listen(QHostAddress::LocalHost)) {
            qFatal("Could not start the test server");
        }
    }

    quint16 port() const { return m_Server->serverPort(); }

    QHash<QByteArray, Handler> handlers;
    QList<QByteArray> requests;

private:
    void read(QTcpSocket* socket)
    {
        const QByteArray request = socket->peek(socket->bytesAvailable());
        if (!request.contains("\r\n\r\n")) {
            return;
        }
        socket->readAll();
        requests += request;
        const Handler handler = handlers.value(request.split(' ').value(1));
        if (handler) {
            handler(socket);
        }
    }

    std::unique_ptr<QTcpServer> m_Server;
};

// Sends the requests for https://<any host>/ to the test server instead. This is below the code under test: the
// client still sees, checks and follows the https://github.com URLs. Production code can't get here, because only a
// subclass can give the client another network manager.
class TestNetwork : public QNetworkAccessManager
{
public:
    TestNetwork(quint16 port, const QString& scheme) : m_Port(port), m_Scheme(scheme) {}

protected:
    QNetworkReply* createRequest(Operation operation, const QNetworkRequest& original, QIODevice* data) override
    {
        QNetworkRequest request(original);
        QUrl url = original.url();
        url.setScheme(m_Scheme);
        url.setHost("127.0.0.1");
        url.setPort(m_Port);
        request.setUrl(url);
        request.setRawHeader("X-Original-Host", original.url().host().toLatin1());
        return QNetworkAccessManager::createRequest(operation, request, data);
    }

private:
    quint16 m_Port;
    QString m_Scheme;
};

inline Handler reply(const QByteArray& bytes, bool close = true)
{
    return [=](QTcpSocket* socket) {
        socket->write(bytes);
        if (close) {
            socket->disconnectFromHost();
        }
    };
}

inline Handler ok(const QByteArray& body)
{
    return reply("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
}

inline Handler redirect(const QByteArray& location)
{
    return reply("HTTP/1.1 302 Found\r\nLocation: " + location + "\r\nContent-Length: 4\r\n\r\nbody");
}

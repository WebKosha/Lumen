// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QObject>
#include <QTcpServer>
#include <QSet>
#include <functional>
#include <memory>

class QTcpSocket;
namespace MCP {
struct RequestContext {
    QString client;
    bool cancelled = false;
};
using Context = std::shared_ptr<RequestContext>;
using Reply = std::function<void(QJsonObject)>;

// A single-request HTTP/1.1 connection. No proxying, cookies, CORS or arbitrary
// endpoints. JSON responses are a complete Streamable HTTP transport binding.
class LocalServer final : public QObject {
    Q_OBJECT
   public:
    explicit LocalServer(QObject* parent = nullptr);
    bool start(quint16 port, const QByteArray& token);
    void stop();
    bool isListening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString errorString() const { return m_server.errorString(); }
    QString endpoint() const;
    std::function<QJsonArray()> tools;
    std::function<void(const QString&, const QJsonObject&, Context, Reply)> call;
   private:
    void acceptConnection();
    void process(QTcpSocket* socket, const QMap<QByteArray, QByteArray>& headers, const QByteArray& body);
    void respond(QTcpSocket* socket, int status, const QJsonObject& body = {}, const QByteArray& session = {});
    QTcpServer m_server;
    QByteArray m_token;
    QSet<QTcpSocket*> m_sockets;
    struct Session { QString client; QString version; qint64 lastUse; bool initialized = false; };
    QMap<QByteArray, Session> m_sessions;
    QElapsedTimer m_rateWindow;
    int m_requests=0;
};
}

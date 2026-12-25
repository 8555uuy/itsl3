#pragma once

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include <functional>

class QTcpServer;
class QTcpSocket;

/// 零外部依赖的异步 HTTP/1.1 与 WebSocket(RFC6455) 服务器内核。
/// 所有 socket 事件均在 Qt 事件循环内异步处理，不在网络收发路径上做阻塞等待。
class PluginHttpServer : public QObject {
    Q_OBJECT
public:
    struct Options {
        QString host = QStringLiteral("127.0.0.1");
        int port = 0; // 0 = 系统分配空闲端口
        bool authRequired = true;
        QString authToken;
        QString staticDir;
        bool spaFallback = false;
        bool cors = false;
        int maxBodyMb = 32;
        bool websocketEnabled = true;
    };

    using RequestHandler = std::function<void(const QVariantMap& req, std::function<void(const QVariantMap&)> respond)>;
    using WsEventHandler = std::function<void(const QVariantMap& event)>;

    explicit PluginHttpServer(QObject* parent = nullptr);
    ~PluginHttpServer() override;

    bool listen(const Options& options, QString* error = nullptr);
    void stop();
    bool isListening() const;
    quint16 serverPort() const;

    // WebSocket 主动推送
    bool sendWs(const QString& clientId, const QByteArray& data, bool binary);
    int broadcastWs(const QByteArray& data, bool binary, const QString& excludeClientId = QString());
    bool closeWs(const QString& clientId, int code = 1000, const QString& reason = QString());
    QVariantList clients() const;

    RequestHandler onRequestHandler;
    WsEventHandler onWsEventHandler;

private:
    struct Connection {
        QTcpSocket* socket = nullptr;
        QByteArray buffer;            // HTTP 头/体 或 WS 帧缓冲
        QByteArray fragBuffer;        // WS 分片重组缓冲
        int fragOpcode = 0;           // 0 表示不在分片消息中
        bool upgraded = false;        // 已升级为 WebSocket
        bool closed = false;          // 正在关闭（已发响应）
        bool closeAfterWrite = false; // 当前响应写完后关闭连接
        QString clientId;
        QString remoteAddress;
        QTimer* idleTimer = nullptr;
        QTimer* pendingTimer = nullptr;
    };

    struct PendingEntry {
        QPointer<QTcpSocket> sock;
        QString method;
        QString decodedPath;
        QString queryString;
        QMap<QString, QString> headers;
        int statusForCookie = 0;
        bool issueAuthCookie = false;
        QString cookieHeaderValue;
    };

    bool completePending(const QString& reqId, const QVariantMap& resp);

    void handleReadyRead(QTcpSocket* sock);
    void handleDisconnected(QTcpSocket* sock);
    void processHttpBuffer(QTcpSocket* sock);
    void processWsBuffer(QTcpSocket* sock);
    void respondHttp(QTcpSocket* sock, int status, const QMap<QString, QString>& headers,
                     const QByteArray& body, bool closeAfter, const QString& extraCookies = QString());
        bool tryServeStatic(QTcpSocket* sock, const QString& method, const QString& decodedPath,
                        const QMap<QString, QString>& reqHeaders, bool sendResponseNow);
    void upgradeWebSocket(QTcpSocket* sock, const QString& key, const QString& path, const QString& queryString);
    void handleWsFrame(QTcpSocket* sock, int opcode, bool fin, const QByteArray& payload);
    void sendWsFrame(QTcpSocket* sock, int opcode, const QByteArray& payload);

    bool isAuthorized(const QMap<QString, QString>& headers, const QVariantMap& query, QString* issuedCookie = nullptr) const;
    bool isTokenValid(const QMap<QString, QString>& headers, const QVariantMap& query) const;

    QTcpServer* m_server = nullptr;
    Options m_options;
    QHash<QTcpSocket*, Connection> m_conns;
    QHash<QString, PendingEntry> m_pending;
    QHash<QString, QPointer<QTcpSocket>> m_wsById; // WebSocket clientId -> socket
    quint64 m_nextClientSeq = 1;
};

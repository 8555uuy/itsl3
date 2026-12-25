#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>

#include <functional>
#include <memory>

class PluginContext;
class PluginHttpServer;

/// 单次 HTTP 请求的异步响应回调器（供 JS respond(...) 函数调用，确保只回调一次）
class PluginServerResponder : public QObject {
    Q_OBJECT
public:
    explicit PluginServerResponder(std::function<void(const QVariantMap&)> cb, QObject* parent = nullptr)
        : QObject(parent), m_cb(std::move(cb)) {}
    Q_INVOKABLE void reply(const QVariant& resp = QVariant());
private:
    std::function<void(const QVariantMap&)> m_cb;
};

/// ctx.server：本地 HTTP / WebSocket 网站服务（network.listen 权限）。
/// 默认绑定 127.0.0.1 与随机空闲端口、生成 32 位随机访问令牌；lan:true 时绑定 0.0.0.0。
class PluginServerScope : public QObject {
    Q_OBJECT
public:
    explicit PluginServerScope(PluginContext* ctx, QObject* parent = nullptr);
    ~PluginServerScope() override;

    Q_INVOKABLE QVariantMap listen(const QJSValue& options);
    Q_INVOKABLE bool onRequest(const QString& serverId, const QJSValue& callback);
    Q_INVOKABLE bool onWebSocket(const QString& serverId, const QJSValue& callback);
    Q_INVOKABLE bool send(const QString& serverId, const QString& clientId, const QString& text);
    Q_INVOKABLE bool sendBinary(const QString& serverId, const QString& clientId, const QString& base64);
    Q_INVOKABLE int broadcast(const QString& serverId, const QString& text, const QString& excludeClientId = QString());
    Q_INVOKABLE bool closeClient(const QString& serverId, const QString& clientId);
    Q_INVOKABLE QVariantList clients(const QString& serverId) const;
    Q_INVOKABLE bool stop(const QString& serverId);
    Q_INVOKABLE QVariantList list() const;
    Q_INVOKABLE bool openBrowser(const QString& serverId);

private:
    struct ServerEntry {
        PluginHttpServer* server = nullptr;
        std::shared_ptr<QJSValue> onRequest;
        std::shared_ptr<QJSValue> onWs;
        QString id;
        QString host;
        quint16 port = 0;
        QString token;
        bool authRequired = true;
        bool lan = false;
        QString url;
        QString authUrl;
    };

    bool requirePermission();
    QVariantMap infoMap(const ServerEntry& e) const;
    ServerEntry* find(const QString& id);
    const ServerEntry* find(const QString& id) const;

    PluginContext* m_context;
    QHash<QString, ServerEntry> m_servers;
    QJSValue m_respondFactory; // JS 工厂：(qobject) => (res) => qobject.reply(res || {})
};

#pragma once

#include <QHash>
#include <QJSValue>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <QStringList>

#include <memory>

class PluginContext;
class PluginCordisBridge;

/// 启动器级事件总线：宿主与插件事件统一分发，各插件在自己的上下文线程中接收。
class PluginEventHub : public QObject {
    Q_OBJECT
public:
    explicit PluginEventHub(QObject* parent = nullptr) : QObject(parent) {}
    void publish(const QString& name, const QVariantMap& payload = {}) { emit eventPublished(name, payload); }

    QString addCordisSub(const QString& name, const QString& handle,
                         PluginCordisBridge* bridge, PluginContext* ctx, bool prepend);
    bool removeCordisSub(const QString& handle);
    QVariantList cordisListenerHandles(const QString& name) const;
    PluginCordisBridge* bridgeForCordisHandle(const QString& handle) const;

signals:
    void eventPublished(const QString& name, const QVariantMap& payload);

private:
    struct CordisSub {
        QString name;
        QString handle;
        QPointer<PluginCordisBridge> bridge;
        QPointer<PluginContext> ctx;
        quint64 seq = 0;
    };
    mutable QMutex m_cordisMutex;
    QList<CordisSub> m_cordisSubs;
    quint64 m_nextCordisSeq = 1;
};

/// 跨插件服务中枢：参数与返回值经 JSON 封送，避免跨 QJSEngine 直接共享 QJSValue。
class PluginServiceHub : public QObject {
    Q_OBJECT
public:
    explicit PluginServiceHub(QObject* parent = nullptr) : QObject(parent) {}
    quint64 provide(const QString& name, PluginContext* owner, const QJSValue& handlers);
    bool revoke(quint64 token);
    bool contains(const QString& name) const;
    QStringList serviceNames() const;
    QVariant call(const QString& name, const QString& method, const QVariantList& args,
                  QString* error = nullptr) const;

signals:
    void serviceChanged(const QString& name);

private:
    struct Entry {
        quint64 token = 0;
        QPointer<PluginContext> owner;
        std::shared_ptr<QJSValue> handlers;
    };
    // 同名服务按提供顺序叠栈：新提供者生效，注销后自动回退到上一个仍存活的服务
    mutable QMutex m_mutex;
    QHash<QString, QVector<Entry>> m_entries;
    quint64 m_nextToken = 1;
};

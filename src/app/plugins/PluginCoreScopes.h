#pragma once

#include <QHash>
#include <QJSValue>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

class LaunchHookRegistry;
class PluginContext;
class PluginEventHub;
class PluginServiceHub;
class PluginServiceProxy;

/// ctx.launch：注册受 ctx 托管的启动钩子，插件停用时自动注销。
class PluginLaunchScope : public QObject {
    Q_OBJECT
    Q_PROPERTY(int hookCount READ hookCount NOTIFY hookCountChanged)
public:
    explicit PluginLaunchScope(PluginContext* ctx, LaunchHookRegistry* hooks, QObject* parent = nullptr);
    int hookCount() const { return static_cast<int>(m_handles.size()); }

    Q_INVOKABLE QString addHook(const QJSValue& callback, const QVariantMap& options = {});
    Q_INVOKABLE bool removeHook(const QString& handleId);

signals:
    void hookCountChanged();

private:
    PluginContext* m_context;
    LaunchHookRegistry* m_registry = nullptr;
    QHash<QString, QString> m_handles; // handle -> registry hook id
};

/// ctx.events：订阅宿主与插件事件（on），也可发布事件（emitEvent）。
class PluginEventScope : public QObject {
    Q_OBJECT
    Q_PROPERTY(int subscriptionCount READ subscriptionCount NOTIFY subscriptionCountChanged)
public:
    explicit PluginEventScope(PluginContext* ctx, PluginEventHub* hub, QObject* parent = nullptr);
    int subscriptionCount() const { return static_cast<int>(m_subs.size()); }

    Q_INVOKABLE QString on(const QString& eventName, const QJSValue& callback);
    Q_INVOKABLE bool off(const QString& handleId);
    Q_INVOKABLE void emitEvent(const QString& eventName, const QVariantMap& payload = {});

signals:
    void subscriptionCountChanged();

private:
    void dispatch(const QString& eventName, const QVariantMap& payload);

    PluginContext* m_context;
    PluginEventHub* m_hub;
    QMetaObject::Connection m_hubConnection;
    struct Sub { QString name; std::shared_ptr<QJSValue> fn; };
    QHash<QString, Sub> m_subs;
};

/// ctx.config：读写插件配置（受 schema 校验并持久化；secret 字段透明走加密密钥库），支持变更订阅。
class PluginConfigScope : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
public:
    explicit PluginConfigScope(PluginContext* ctx,
                               std::function<QVariant(const QString&, const QVariant&)> getter,
                               std::function<bool(const QString&, const QVariant&)> setter,
                               std::function<QVariantMap()> allGetter,
                               QObject* parent = nullptr);

    QVariantMap values() const { return m_allGetter ? m_allGetter() : QVariantMap(); }
    Q_INVOKABLE QVariant get(const QString& key, const QVariant& fallback = QVariant()) const;
    Q_INVOKABLE bool set(const QString& key, const QVariant& value);
    Q_INVOKABLE bool onChange(const QJSValue& callback);

    void notifyExternalChange(const QString& key, const QVariant& value);

signals:
    void valuesChanged();
    void valueChanged(const QString& key, const QVariant& value);

private:
    PluginContext* m_context;
    std::function<QVariant(const QString&, const QVariant&)> m_getter;
    std::function<bool(const QString&, const QVariant&)> m_setter;
    std::function<QVariantMap()> m_allGetter;
};

/// ctx.services：注册与调用插件间服务。
class PluginServicesScope : public QObject {
    Q_OBJECT
public:
    explicit PluginServicesScope(PluginContext* ctx, PluginServiceHub* hub, QObject* parent = nullptr);

    Q_INVOKABLE bool provide(const QString& name, const QJSValue& handlers);
    Q_INVOKABLE bool has(const QString& name) const;
    Q_INVOKABLE QVariant call(const QString& serviceName, const QString& method,
                              const QVariantList& args = {});
    Q_INVOKABLE PluginServiceProxy* use(const QString& serviceName);

private:
    PluginContext* m_context;
    PluginServiceHub* m_hub;
};

/// ctx.clipboard：读写系统剪贴板纯文本。
class PluginClipboardScope : public QObject {
    Q_OBJECT
public:
    explicit PluginClipboardScope(QObject* parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE bool writeText(const QString& text) const;
    Q_INVOKABLE QString readText() const;
};

class PluginServiceProxy : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString serviceName READ serviceName CONSTANT)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
public:
    PluginServiceProxy(PluginContext* ctx, PluginServiceHub* hub, const QString& serviceName, QObject* parent);
    QString serviceName() const { return m_serviceName; }
    bool available() const;

    Q_INVOKABLE QVariant call(const QString& method, const QVariantList& args = {});

signals:
    void availableChanged();

private:
    PluginContext* m_context;
    QPointer<PluginServiceHub> m_hub;
    QString m_serviceName;
};

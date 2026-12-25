#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <memory>

class PluginContext;
class PluginEventHub;
class PluginServiceHub;

/// 为 JS Facade 提供 Cordis/DSH 风格底层能力的桥接器：
/// 服务查询/调用/提供、定时器、跨插件事件句柄调用、副作用分组、插件日志。
/// 本身不持有长期 JS 闭包裸指针：所有回调经 shared_ptr<QJSValue> 持有并在分组或上下文释放时销毁。
class PluginCordisBridge : public QObject {
    Q_OBJECT
public:
    explicit PluginCordisBridge(PluginContext* ctx, QObject* parent = nullptr);
    ~PluginCordisBridge() override;

    // 服务
    Q_INVOKABLE QStringList serviceNames() const;
    Q_INVOKABLE bool hasService(const QString& name) const;
    Q_INVOKABLE bool provideService(const QString& name, const QJSValue& handlers);
    Q_INVOKABLE QJSValue callService(const QString& name, const QString& method, const QJSValue& argsArray);

    // 副作用分组（与 PluginContext 分组栈配合，回调内注册的钩子/事件/定时器/服务/UI 全部归入该组）
    Q_INVOKABLE quint64 beginGroup();
    Q_INVOKABLE bool endGroup(quint64 groupId);
    Q_INVOKABLE bool rollbackGroup();
    Q_INVOKABLE void disposeGroup(quint64 groupId);
    Q_INVOKABLE bool addDisposer(const QJSValue& fn);

    // 定时器（自动随当前分组或整个插件停用清理；执行走预算与熔断保护）
    Q_INVOKABLE quint64 setTimer(int delayMs, bool repeat, const QJSValue& callback);
    Q_INVOKABLE void clearTimer(quint64 timerId);

    // Cordis 事件（跨插件共享句柄；同插件内直接传 QJSValue 保留 Promise/函数，跨插件走 JSON 安全封送）
    Q_INVOKABLE QString onEvent(const QString& name, const QJSValue& fn, bool once, bool prepend);
    Q_INVOKABLE bool offEvent(const QString& handle);
    Q_INVOKABLE QVariantList handles(const QString& name) const;
    Q_INVOKABLE QJSValue callHandle(const QString& handle, const QJSValue& argsArray);

    // 宿主事件（发布到 PluginEventHub 供 ctx.events.on 等宿主事件订阅者接收）
    Q_INVOKABLE void emitHostEvent(const QString& name, const QVariantMap& payload);
    Q_INVOKABLE void log(const QString& level, const QString& text);

signals:
    void servicesChanged();

private:
    friend class PluginContext;

    struct EventEntry {
        QString name;
        std::shared_ptr<QJSValue> fn;
        bool once = false;
    };
    struct TimerEntry {
        QTimer* timer = nullptr;
        std::shared_ptr<QJSValue> fn;
        bool repeat = false;
    };

    QJSValue invokeLocalHandle(const QString& handle, const QJSValueList& jsArgs);
    QVariant invokeRemoteHandle(const QString& handle, const QVariantList& variantArgs);

    PluginContext* m_context;
    PluginEventHub* m_hub;
    PluginServiceHub* m_serviceHub;
    QHash<QString, EventEntry> m_events;
    QHash<quint64, TimerEntry> m_timers;
    quint64 m_nextTimerId = 1;
};

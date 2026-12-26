#include "PluginCoreScopes.h"

#include "PluginContext.h"
#include "PluginHubs.h"
#include "launch/ILaunchHook.h"
#include "launch/LaunchHookRegistry.h"

#include <QJSEngine>
#include <QPointer>
#include <QThread>
#include <QClipboard>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QUuid>

namespace {

QStringList cleanStringList(const QVariant& v, int maxItems = 128) {
    QStringList out;
    if (!v.canConvert<QVariantList>()) return out;
    for (const QVariant& item : v.toList()) {
        const QString s = item.toString();
        if (s.isEmpty() || s.contains(QChar('\0'))) continue;
        out.append(s.left(2048));
        if (out.size() >= maxItems) break;
    }
    return out;
}

QHash<QString, QString> cleanEnvironment(const QVariant& v) {
    QHash<QString, QString> out;
    if (!v.canConvert<QVariantMap>()) return out;
    const QVariantMap map = v.toMap();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        const QString key = it.key().trimmed();
        const QString val = it.value().toString();
        if (key.isEmpty() || key.contains(QLatin1Char('=')) || key.contains(QChar('\0'))
            || val.contains(QChar('\0')) || key.size() > 256) {
            continue;
        }
        out.insert(key, val.left(4096));
        if (out.size() >= 32) break;
    }
    return out;
}

/// 将 JS 启动钩子包装为原生 ILaunchHook，经 PluginContext 统一计时与熔断保护调用。
class ContextLaunchHook final : public ILaunchHook {
public:
    ContextLaunchHook(QString id, int priority, const QJSValue& fn, PluginContext* ctx)
        : m_id(std::move(id)), m_priority(priority), m_fn(std::make_shared<QJSValue>(fn)),
          m_ctx(ctx), m_thread(ctx ? ctx->thread() : QThread::currentThread()) {}

    QString id() const override { return m_id; }
    int priority() const override { return m_priority; }

    void apply(const LaunchHookContext& context, LaunchHookOptions& out) const override {
        if (!m_ctx || m_ctx->isDisposed() || m_ctx->isCircuitTripped() || !m_fn || !m_fn->isCallable()) return;

        QVariantMap hookCtx;
        hookCtx.insert(QStringLiteral("versionId"), context.versionId);
        hookCtx.insert(QStringLiteral("gameVersion"), context.gameVersion);
        hookCtx.insert(QStringLiteral("instanceDir"), context.instanceDir);
        hookCtx.insert(QStringLiteral("javaPath"), context.javaPath);
        QVariantMap safeAcc;
        const QVariantMap rawAcc = context.account.toVariantMap();
        for (const char* key : {"id", "name", "type", "uuid"}) {
            const QString k = QString::fromLatin1(key);
            safeAcc.insert(k, rawAcc.value(k).toString());
        }
        hookCtx.insert(QStringLiteral("account"), safeAcc);

        LaunchHookOptions parsed;
        bool success = false;
        const QPointer<PluginContext> guard = m_ctx;
        const std::shared_ptr<QJSValue> fn = m_fn;
        auto runOnEngine = [guard, fn, hookCtx, &parsed, &success]() {
            if (!guard || guard->isDisposed() || guard->isCircuitTripped() || !guard->engine()) return;
            QJSEngine* eng = guard->engine();
            bool ok = false;
            const QJSValue ret = guard->callJsFunction(
                *fn, QJSValueList{eng->toScriptValue(hookCtx)},
                QStringLiteral("ctx.launch 钩子"), PluginContext::kHookBudgetMs, &ok);
            if (!ok) return; // 抛异常或超时（>500ms）均丢弃本次结果，不污染启动参数
            if (ret.isObject()) {
                const QVariantMap map = ret.toVariant().toMap();
                parsed.jvmArgs = cleanStringList(map.value(QStringLiteral("jvmArgs")));
                parsed.gameArgs = cleanStringList(map.value(QStringLiteral("gameArgs")));
                parsed.environment = cleanEnvironment(map.value(QStringLiteral("environment")));
                parsed.cancelled = map.value(QStringLiteral("cancelled")).toBool();
                parsed.cancelReason = map.value(QStringLiteral("cancelReason")).toString().left(300);
            }
            success = true;
        };

        if (QThread::currentThread() == m_thread) runOnEngine();
        else if (guard) QMetaObject::invokeMethod(guard.data(), runOnEngine, Qt::BlockingQueuedConnection);

        if (!success) return;
        out.jvmArgs.append(parsed.jvmArgs);
        out.gameArgs.append(parsed.gameArgs);
        for (auto it = parsed.environment.constBegin(); it != parsed.environment.constEnd(); ++it)
            out.environment.insert(it.key(), it.value());
        if (parsed.cancelled) {
            out.cancelled = true;
            out.cancelReason = parsed.cancelReason;
        }
    }

private:
    QString m_id;
    int m_priority = 0;
    std::shared_ptr<QJSValue> m_fn;
    QPointer<PluginContext> m_ctx;
    QThread* m_thread;
};

} // namespace

// ---------------- PluginLaunchScope ----------------

PluginLaunchScope::PluginLaunchScope(PluginContext* ctx, LaunchHookRegistry* hooks, QObject* parent)
    : QObject(parent), m_context(ctx), m_registry(hooks) {}

QString PluginLaunchScope::addHook(const QJSValue& callback, const QVariantMap& options) {
    if (m_context->isDisposed() || !m_registry) return {};
    if (!m_context->hasPermission(QStringLiteral("launch.hook"))) {
        emit m_context->noticeRequested(QStringLiteral("插件未获授权：launch.hook（请检查插件权限设置）"), true);
        return {};
    }
    if (!callback.isCallable()) return {};
    const QString handle = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString hookId = QStringLiteral("plugin-ctx-hook:") + m_context->pluginId() + QLatin1Char(':') + handle;
    const int priority = options.value(QStringLiteral("priority"), 0).toInt();
    m_registry->addHook(std::make_unique<ContextLaunchHook>(hookId, priority, callback, m_context));
    m_handles.insert(handle, hookId);
    emit hookCountChanged();

    const QPointer<PluginLaunchScope> self(this);
    m_context->addCppDisposer([self, handle]() { if (self) self->removeHook(handle); });
    return handle;
}

bool PluginLaunchScope::removeHook(const QString& handleId) {
    const auto it = m_handles.constFind(handleId);
    if (it == m_handles.constEnd()) return false;
    const QString hookId = it.value();
    m_handles.erase(it);
    if (m_registry) m_registry->removeHook(hookId);
    emit hookCountChanged();
    return true;
}

// ---------------- PluginEventScope ----------------

PluginEventScope::PluginEventScope(PluginContext* ctx, PluginEventHub* hub, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(hub) {
    if (m_hub) {
        m_hubConnection = connect(m_hub, &PluginEventHub::eventPublished, this, &PluginEventScope::dispatch);
        m_context->trackConnection(m_hubConnection);
    }
}

QString PluginEventScope::on(const QString& eventName, const QJSValue& callback) {
    const QString name = eventName.trimmed();
    if (m_context->isDisposed() || name.isEmpty() || name.size() > 128 || !callback.isCallable())
        return {};
    const QString handle = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_subs.insert(handle, Sub{name, std::make_shared<QJSValue>(callback)});
    emit subscriptionCountChanged();
    const QPointer<PluginEventScope> self(this);
    m_context->addCppDisposer([self, handle]() { if (self) self->off(handle); });
    return handle;
}

bool PluginEventScope::off(const QString& handleId) {
    if (!m_subs.remove(handleId)) return false;
    emit subscriptionCountChanged();
    return true;
}

void PluginEventScope::emitEvent(const QString& eventName, const QVariantMap& payload) {
    if (!m_context->isDisposed() && m_hub) m_hub->publish(eventName.trimmed(), payload);
}

void PluginEventScope::dispatch(const QString& eventName, const QVariantMap& payload) {
    if (m_context->isDisposed() || m_context->isCircuitTripped()) return;
    QVector<std::shared_ptr<QJSValue>> matches;
    for (const auto& s : m_subs) {
        if (s.name == eventName && s.fn) matches.append(s.fn);
    }
    for (const auto& fn : matches) m_context->invokeCallback(fn, {payload});
}

// ---------------- PluginConfigScope ----------------

PluginConfigScope::PluginConfigScope(PluginContext* ctx,
                                     std::function<QVariant(const QString&, const QVariant&)> getter,
                                     std::function<bool(const QString&, const QVariant&)> setter,
                                     std::function<QVariantMap()> allGetter,
                                     QObject* parent)
    : QObject(parent), m_context(ctx), m_getter(std::move(getter)),
      m_setter(std::move(setter)), m_allGetter(std::move(allGetter)) {}

QVariant PluginConfigScope::get(const QString& key, const QVariant& fallback) const {
    if (m_context->isDisposed() || !m_getter) return fallback;
    return m_getter(key, fallback);
}

bool PluginConfigScope::set(const QString& key, const QVariant& value) {
    if (m_context->isDisposed() || !m_setter) return false;
    return m_setter(key, value);
}

bool PluginConfigScope::onChange(const QJSValue& callback) {
    if (m_context->isDisposed() || !callback.isCallable()) return false;
    const std::shared_ptr<QJSValue> fn = std::make_shared<QJSValue>(callback);
    const auto conn = QObject::connect(this, &PluginConfigScope::valueChanged, m_context,
        [ctx = QPointer<PluginContext>(m_context), fn](const QString& key, const QVariant& val) {
            if (ctx) ctx->invokeCallback(fn, {key, val});
        });
    m_context->trackConnection(conn);
    return true;
}

void PluginConfigScope::notifyExternalChange(const QString& key, const QVariant& value) {
    emit valuesChanged();
    emit valueChanged(key, value);
}

// ---------------- PluginServicesScope & Proxy ----------------

PluginServicesScope::PluginServicesScope(PluginContext* ctx, PluginServiceHub* hub, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(hub) {}

bool PluginServicesScope::provide(const QString& name, const QJSValue& handlers) {
    if (m_context->isDisposed() || !m_hub || !handlers.isObject()) return false;
    const quint64 token = m_hub->provide(name.trimmed(), m_context, handlers);
    if (token == 0) return false;
    const QPointer<PluginServiceHub> hub(m_hub);
    m_context->addCppDisposer([hub, token]() { if (hub) hub->revoke(token); });
    return true;
}

bool PluginServicesScope::has(const QString& name) const {
    return m_hub && m_hub->contains(name);
}

QVariant PluginServicesScope::call(const QString& serviceName, const QString& method,
                                  const QVariantList& args) {
    if (m_context->isDisposed() || !m_hub) return {};
    QString err;
    const QVariant ret = m_hub->call(serviceName, method, args, &err);
    if (!err.isEmpty()) m_context->reportScriptError(QStringLiteral("ctx.services.call"), err);
    return ret;
}

PluginServiceProxy* PluginServicesScope::use(const QString& serviceName) {
    return new PluginServiceProxy(m_context, m_hub, serviceName, m_context);
}

PluginServiceProxy::PluginServiceProxy(PluginContext* ctx, PluginServiceHub* hub,
                                       const QString& serviceName, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(hub), m_serviceName(serviceName) {
    connect(ctx, &PluginContext::disposed, this, [this]() { emit availableChanged(); });
}

bool PluginServiceProxy::available() const {
    return m_context && !m_context->isDisposed() && m_hub && m_hub->contains(m_serviceName);
}

QVariant PluginServiceProxy::call(const QString& method, const QVariantList& args) {
    if (!available()) return {};
    QString err;
    const QVariant ret = m_hub->call(m_serviceName, method, args, &err);
    if (!err.isEmpty()) m_context->reportScriptError(QStringLiteral("services[%1].call").arg(m_serviceName), err);
    return ret;
}

bool PluginClipboardScope::writeText(const QString& text) const {
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance())) return false;
    auto* cb = QGuiApplication::clipboard();
    if (!cb) return false;
    cb->setText(text);
    return true;
}

QString PluginClipboardScope::readText() const {
    if (!qobject_cast<QGuiApplication*>(QCoreApplication::instance())) return {};
    auto* cb = QGuiApplication::clipboard();
    return cb ? cb->text() : QString();
}

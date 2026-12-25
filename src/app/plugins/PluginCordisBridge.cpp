#include "PluginCordisBridge.h"

#include "PluginContext.h"
#include "PluginCoreScopes.h"
#include "PluginHubs.h"

#include <QDebug>
#include <QJsonDocument>
#include <QThread>
#include <QUuid>

namespace {

constexpr int kMaxEventArgs = 64;

// 将 JS 任意值收敛为 JSON 可序列化的 QVariant（剥离函数、循环引用原型等），供跨引擎封送
QVariant jsonSafeVariant(const QVariant& raw) {
    const QJsonDocument doc = QJsonDocument::fromVariant(QVariantMap{{QStringLiteral("v"), raw}});
    if (!doc.isObject()) return {};
    return doc.object().value(QStringLiteral("v")).toVariant();
}

QVariantList variantListFromJsArray(const QJSValue& arr) {
    QVariantList out;
    if (!arr.isArray()) return out;
    const int len = qMin(arr.property(QStringLiteral("length")).toInt(), kMaxEventArgs);
    for (int i = 0; i < len; ++i) out.append(jsonSafeVariant(arr.property(i).toVariant()));
    return out;
}

QJSValueList jsListFromJsArray(const QJSValue& arr) {
    QJSValueList out;
    if (!arr.isArray()) return out;
    const int len = qMin(arr.property(QStringLiteral("length")).toInt(), kMaxEventArgs);
    for (int i = 0; i < len; ++i) out.append(arr.property(i));
    return out;
}

} // namespace

PluginCordisBridge::PluginCordisBridge(PluginContext* ctx, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(ctx ? ctx->eventHub() : nullptr),
      m_serviceHub(ctx ? ctx->serviceHub() : nullptr) {
    if (m_serviceHub) {
        connect(m_serviceHub, &PluginServiceHub::serviceChanged, this,
                [this](const QString&) { emit servicesChanged(); });
    }
    if (m_hub) {
        // 宿主事件（instance.launched 等）同步投递到 ctx.on 本地监听器，实现宿主与插件事件同一命名空间
        connect(m_hub, &PluginEventHub::eventPublished, this,
                [this](const QString& name, const QVariantMap& payload) {
                    if (m_context->isDisposed() || m_context->isCircuitTripped() || !m_context->engine()) return;
                    QStringList matched;
                    for (auto it = m_events.constBegin(); it != m_events.constEnd(); ++it) {
                        if (it.value().name == name) matched.append(it.key());
                    }
                    const QJSValue arg = m_context->engine()->toScriptValue(payload);
                    for (const QString& h : matched) invokeLocalHandle(h, {arg});
                });
    }
    m_context->addCppDisposer([this]() {
        const QList<QString> keys = m_events.keys();
        for (const QString& h : keys) {
            if (m_hub) m_hub->removeCordisSub(h);
        }
        m_events.clear();
        const QList<quint64> timerIds = m_timers.keys();
        for (quint64 id : timerIds) clearTimer(id);
    });
}

PluginCordisBridge::~PluginCordisBridge() = default;

QStringList PluginCordisBridge::serviceNames() const {
    return m_serviceHub ? m_serviceHub->serviceNames() : QStringList();
}

bool PluginCordisBridge::hasService(const QString& name) const {
    return m_serviceHub && m_serviceHub->contains(name);
}

bool PluginCordisBridge::provideService(const QString& name, const QJSValue& handlers) {
    if (m_context->isDisposed()) return false;
    if (auto* scope = qobject_cast<PluginServicesScope*>(m_context->services()))
        return scope->provide(name, handlers);
    return false;
}

QJSValue PluginCordisBridge::callService(const QString& name, const QString& method, const QJSValue& argsArray) {
    if (!m_context->engine()) return {};
    if (!m_serviceHub || m_context->isDisposed()) {
        m_context->engine()->throwError(QStringLiteral("插件上下文已停止"));
        return {};
    }
    QString err;
    const QVariant ret = m_serviceHub->call(name, method, variantListFromJsArray(argsArray), &err);
    if (!err.isEmpty()) {
        m_context->engine()->throwError(err.left(300));
        return {};
    }
    return m_context->engine()->toScriptValue(jsonSafeVariant(ret));
}

quint64 PluginCordisBridge::beginGroup() {
    return m_context->beginDisposerGroup();
}

bool PluginCordisBridge::endGroup(quint64 groupId) {
    return m_context->commitDisposerGroup(groupId);
}

bool PluginCordisBridge::rollbackGroup() {
    return m_context->rollbackDisposerGroup();
}

void PluginCordisBridge::disposeGroup(quint64 groupId) {
    m_context->disposeDisposerGroup(groupId);
}

bool PluginCordisBridge::addDisposer(const QJSValue& fn) {
    if (!fn.isCallable() || m_context->isDisposed()) return false;
    m_context->addJsDisposer(fn);
    return true;
}

quint64 PluginCordisBridge::setTimer(int delayMs, bool repeat, const QJSValue& callback) {
    if (m_context->isDisposed() || !callback.isCallable() || !m_context->engine()) return 0;
    const int ms = qBound(0, delayMs, 24 * 60 * 60 * 1000);
    auto* timer = new QTimer(this);
    timer->setSingleShot(!repeat);
    const quint64 id = m_nextTimerId++;
    const std::shared_ptr<QJSValue> fn = std::make_shared<QJSValue>(callback);
    m_timers.insert(id, TimerEntry{timer, fn, repeat});

    connect(timer, &QTimer::timeout, this, [this, id]() {
        auto it = m_timers.constFind(id);
        if (it == m_timers.constEnd() || m_context->isDisposed()) return;
        const std::shared_ptr<QJSValue> cb = it.value().fn;
        const bool repeating = it.value().repeat;
        bool ok = false;
        m_context->callJsFunction(*cb, {}, QStringLiteral("定时器回调"), PluginContext::kCallbackBudgetMs, &ok);
        if (!repeating) {
            clearTimer(id);
        } else if (m_context->isCircuitTripped() || m_context->isDisposed()) {
            clearTimer(id);
        }
    });
    m_context->addCppDisposer([this, id]() { clearTimer(id); });
    timer->start(ms);
    return id;
}

void PluginCordisBridge::clearTimer(quint64 timerId) {
    auto it = m_timers.find(timerId);
    if (it == m_timers.end()) return;
    QTimer* timer = it.value().timer;
    m_timers.erase(it);
    if (timer) {
        timer->stop();
        timer->disconnect(this);
        timer->deleteLater();
    }
}

QString PluginCordisBridge::onEvent(const QString& eventName, const QJSValue& fn, bool once, bool prepend) {
    const QString name = eventName.trimmed();
    if (m_context->isDisposed() || !m_hub || name.isEmpty() || name.size() > 128 || !fn.isCallable())
        return {};
    const QString handle = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_events.insert(handle, EventEntry{name, std::make_shared<QJSValue>(fn), once});
    m_hub->addCordisSub(name, handle, this, m_context, prepend);
    m_context->addCppDisposer([this, handle]() { offEvent(handle); });
    return handle;
}

bool PluginCordisBridge::offEvent(const QString& handle) {
    if (m_hub) m_hub->removeCordisSub(handle);
    return m_events.remove(handle) > 0;
}

QVariantList PluginCordisBridge::handles(const QString& name) const {
    return m_hub ? m_hub->cordisListenerHandles(name) : QVariantList();
}

QJSValue PluginCordisBridge::invokeLocalHandle(const QString& handle, const QJSValueList& jsArgs) {
    auto it = m_events.constFind(handle);
    if (it == m_events.constEnd() || !it.value().fn || m_context->isDisposed() || !m_context->engine())
        return {};
    const std::shared_ptr<QJSValue> fn = it.value().fn;
    if (it.value().once) offEvent(handle);
    bool ok = false;
    QJSValue ret = m_context->callJsFunction(*fn, jsArgs, QStringLiteral("ctx 事件监听"), PluginContext::kCallbackBudgetMs, &ok);
    return ok ? ret : QJSValue();
}

QVariant PluginCordisBridge::invokeRemoteHandle(const QString& handle, const QVariantList& variantArgs) {
    if (!m_context->engine() || m_context->isDisposed()) return {};
    QJSValueList jsArgs;
    for (const QVariant& v : variantArgs) jsArgs.append(m_context->engine()->toScriptValue(v));
    const QJSValue ret = invokeLocalHandle(handle, jsArgs);
    if (ret.isUndefined() || ret.isNull() || ret.isError()) return {};
    return jsonSafeVariant(ret.toVariant());
}

QJSValue PluginCordisBridge::callHandle(const QString& handle, const QJSValue& argsArray) {
    if (m_context->isDisposed() || !m_context->engine()) return {};
    PluginCordisBridge* target = m_hub ? m_hub->bridgeForCordisHandle(handle) : nullptr;
    if (!target) return {};

    if (target == this) {
        return invokeLocalHandle(handle, jsListFromJsArray(argsArray));
    }

    const QVariantList variantArgs = variantListFromJsArray(argsArray);
    QVariant rawRet;
    if (QThread::currentThread() == target->thread()) {
        rawRet = target->invokeRemoteHandle(handle, variantArgs);
    } else {
        QMetaObject::invokeMethod(target, [target, handle, variantArgs, &rawRet]() {
            rawRet = target->invokeRemoteHandle(handle, variantArgs);
        }, Qt::BlockingQueuedConnection);
    }
    return m_context->engine()->toScriptValue(jsonSafeVariant(rawRet));
}

void PluginCordisBridge::emitHostEvent(const QString& name, const QVariantMap& payload) {
    if (!m_context->isDisposed() && m_hub) m_hub->publish(name.trimmed(), payload);
}

void PluginCordisBridge::log(const QString& level, const QString& text) {
    const QString prefix = QStringLiteral("[itsl3-plugin:%1] ").arg(m_context->pluginId());
    if (level == QLatin1String("error")) qWarning().noquote() << prefix << text.left(4000);
    else if (level == QLatin1String("warn")) qWarning().noquote() << prefix << text.left(4000);
    else qInfo().noquote() << prefix << text.left(4000);
}

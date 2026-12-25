#include "PluginHubs.h"

#include "PluginContext.h"
#include "PluginCordisBridge.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QThread>

quint64 PluginServiceHub::provide(const QString& name, PluginContext* owner, const QJSValue& handlers) {
    if (name.isEmpty() || name.size() > 128 || !owner || !handlers.isObject()) return 0;
    quint64 token = 0;
    {
        QMutexLocker locker(&m_mutex);
        token = m_nextToken++;
        m_entries[name].append(Entry{token, owner, std::make_shared<QJSValue>(handlers)});
    }
    emit serviceChanged(name);
    return token;
}

bool PluginServiceHub::revoke(quint64 token) {
    QString changedName;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
            QVector<Entry>& stack = it.value();
            for (int i = stack.size() - 1; i >= 0; --i) {
                if (stack.at(i).token == token) {
                    stack.removeAt(i);
                    changedName = it.key();
                    break;
                }
            }
            if (!changedName.isEmpty()) {
                if (stack.isEmpty()) m_entries.erase(it);
                break;
            }
        }
    }
    if (!changedName.isEmpty()) emit serviceChanged(changedName);
    return !changedName.isEmpty();
}

bool PluginServiceHub::contains(const QString& name) const {
    QMutexLocker locker(&m_mutex);
    auto it = m_entries.constFind(name);
    if (it == m_entries.constEnd()) return false;
    for (int i = it->size() - 1; i >= 0; --i) {
        if ((it->at(i).owner && !it->at(i).owner->isDisposed() && !it->at(i).owner->isCircuitTripped() && it->at(i).handlers)) return true;
    }
    return false;
}

QStringList PluginServiceHub::serviceNames() const {
    QStringList out;
    QMutexLocker locker(&m_mutex);
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        for (int i = it.value().size() - 1; i >= 0; --i) {
            if ((it.value().at(i).owner && !it.value().at(i).owner->isDisposed() && !it.value().at(i).owner->isCircuitTripped() && it.value().at(i).handlers)) { out.append(it.key()); break; }
        }
    }
    out.sort();
    return out;
}

QVariant PluginServiceHub::call(const QString& name, const QString& method,
                               const QVariantList& args, QString* error) const {
    if (error) error->clear();
    Entry entry;
    {
        QMutexLocker locker(&m_mutex);
        auto it = m_entries.constFind(name);
        if (it != m_entries.constEnd()) {
            for (int i = it->size() - 1; i >= 0; --i) {
                if ((it->at(i).owner && !it->at(i).owner->isDisposed() && !it->at(i).owner->isCircuitTripped() && it->at(i).handlers)) { entry = it->at(i); break; }
            }
        }
        if (!entry.token) {
            if (error) *error = QStringLiteral("未找到服务：") + name;
            return {};
        }
    }
    if (!entry.owner || entry.owner->isDisposed() || entry.owner->isCircuitTripped() || !entry.handlers) {
        if (error) *error = QStringLiteral("服务提供者未运行：") + name;
        return {};
    }

    const std::shared_ptr<QJSValue> handlers = entry.handlers;
    QVariant result;
    QString errText;
    const QPointer<PluginContext> guard = entry.owner;
    auto runGuarded = [guard, handlers, method, args, &result, &errText]() {
        if (!guard || guard->isDisposed() || guard->isCircuitTripped() || !guard->engine()) {
            errText = QStringLiteral("服务提供者已停止");
            return;
        }
        QJSEngine* eng = guard->engine();
        QJSValue fn = handlers->property(method);
        if (!fn.isCallable()) {
            errText = QStringLiteral("服务方法不存在或不可调用：") + method;
            return;
        }
        QJSValueList jsArgs;
        for (const QVariant& a : args) jsArgs.append(eng->toScriptValue(a));
        bool ok = false;
        const QJSValue ret = guard->callJsFunction(fn, jsArgs, QStringLiteral("服务调用 "), 2000, &ok);
        if (!ok) {
            errText = QStringLiteral("服务执行异常或超时");
            return;
        }
        const QVariantMap wrap{{QStringLiteral("v"), ret.toVariant()}};
        result = QJsonDocument(QJsonObject::fromVariantMap(wrap)).toJson(QJsonDocument::Compact);
        result = QJsonDocument::fromJson(result.toByteArray()).object().value(QStringLiteral("v")).toVariant();
    };

    if (QThread::currentThread() == entry.owner->thread()) runGuarded();
    else QMetaObject::invokeMethod(entry.owner.data(), runGuarded, Qt::BlockingQueuedConnection);

    if (!errText.isEmpty()) {
        if (error) *error = errText;
        return {};
    }
    return result;
}

// ---------------- Cordis 事件监听器注册表（跨插件共享句柄索引） ----------------

QString PluginEventHub::addCordisSub(const QString& name, const QString& handle,
                                     PluginCordisBridge* bridge, PluginContext* ctx,
                                     bool prepend) {
    QMutexLocker locker(&m_cordisMutex);
    // 同插件内同名同回调句柄不重复由本方法保证，句柄本身为 UUID 唯一
    if (prepend) m_cordisSubs.prepend(CordisSub{name, handle, bridge, ctx, ++m_nextCordisSeq});
    else m_cordisSubs.append(CordisSub{name, handle, bridge, ctx, ++m_nextCordisSeq});
    return handle;
}

bool PluginEventHub::removeCordisSub(const QString& handle) {
    QMutexLocker locker(&m_cordisMutex);
    for (int i = 0; i < m_cordisSubs.size(); ++i) {
        if (m_cordisSubs.at(i).handle == handle) {
            m_cordisSubs.removeAt(i);
            return true;
        }
    }
    return false;
}

QVariantList PluginEventHub::cordisListenerHandles(const QString& name) const {
    QVariantList out;
    QMutexLocker locker(&m_cordisMutex);
    for (const CordisSub& sub : m_cordisSubs) {
        if (sub.name != name) continue;
        if (!sub.ctx || sub.ctx->isDisposed() || sub.ctx->isCircuitTripped() || !sub.bridge) continue;
        out.append(sub.handle);
    }
    return out;
}

PluginCordisBridge* PluginEventHub::bridgeForCordisHandle(const QString& handle) const {
    QMutexLocker locker(&m_cordisMutex);
    for (const CordisSub& sub : m_cordisSubs) {
        if (sub.handle == handle && sub.ctx && !sub.ctx->isDisposed()
            && !sub.ctx->isCircuitTripped()) {
            return sub.bridge.data();
        }
    }
    return nullptr;
}

#include "PluginCommands.h"

#include "PluginContext.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJSEngine>
#include <QThread>
#include <algorithm>
#include <QUuid>

namespace {

QString cleanText(const QVariant& v, int maxLen) {
    QString s = v.toString().trimmed();
    s.replace(QChar('\n'), QLatin1Char(' '));
    s.replace(QChar('\r'), QLatin1Char(' '));
    return s.left(maxLen);
}

bool validCommandId(const QString& id) {
    if (id.isEmpty() || id.size() > 96) return false;
    for (const QChar c : id) {
        if (c.isSpace() || c.category() == QChar::Other_Control) return false;
    }
    return true;
}


QVariant jsonRoundTrip(const QVariant& v) {
    const QJsonObject obj{{QStringLiteral("v"), QJsonValue::fromVariant(v)}};
    return QJsonDocument::fromJson(QJsonDocument(obj).toJson(QJsonDocument::Compact))
        .object().value(QStringLiteral("v")).toVariant();
}

} // namespace

PluginCommandHub::PluginCommandHub(QObject* parent) : QObject(parent) {}

QVariantList PluginCommandHub::commands() const {
    QList<QVariantMap> rows;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
            const Entry& e = it.value();
            if (!e.owner || e.owner->isDisposed()) continue;
            rows.append(QVariantMap{
                {QStringLiteral("id"), e.id},
                {QStringLiteral("title"), e.title},
                {QStringLiteral("description"), e.description},
                {QStringLiteral("pluginId"), e.pluginId},
                {QStringLiteral("source"), QStringLiteral("plugin")},
            });
        }
    }
    std::sort(rows.begin(), rows.end(), [](const QVariantMap& a, const QVariantMap& b) {
        return a.value(QStringLiteral("id")).toString().compare(
                   b.value(QStringLiteral("id")).toString(), Qt::CaseInsensitive) < 0;
    });
    QVariantList out;
    for (const auto& m : rows) out.append(m);
    return out;
}

QString PluginCommandHub::registerCommand(const QString& rawId, const QVariantMap& options,
                                          PluginContext* owner, const QJSValue& fn, QString* error) {
    const QString id = rawId.trimmed();
    auto fail = [&](const QString& msg) {
        if (error) *error = msg;
        return QString();
    };
    if (!owner || owner->isDisposed()) return fail(QStringLiteral("当前插件上下文已销毁"));
    if (!validCommandId(id)) return fail(QStringLiteral("命令 ID 无效（需为 1-96 位不含空白的字符串）：") + id);
    if (!fn.isCallable()) return fail(QStringLiteral("命令处理器必须是函数：") + id);

    QString conflictId;
    const QString handle = QUuid::createUuid().toString(QUuid::WithoutBraces);
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_entries.begin(); it != m_entries.end(); ) {
            if (!it->owner || it->owner->isDisposed()) { it = m_entries.erase(it); continue; }
            if (it->id == id) { conflictId = it->pluginId; break; }
            ++it;
        }
        if (conflictId.isEmpty()) {
            Entry e;
            e.handle = handle;
            e.id = id;
            e.title = cleanText(options.value(QStringLiteral("title")), 80);
            if (e.title.isEmpty()) e.title = id;
            e.description = cleanText(options.value(QStringLiteral("description")), 200);
            e.pluginId = owner->pluginId();
            e.owner = owner;
            e.fn = std::make_shared<QJSValue>(fn);
            m_entries.insert(handle, e);
        }
    }
    if (!conflictId.isEmpty()) {
        return fail(QStringLiteral("命令 ID 已被插件 %1 注册：%2").arg(conflictId, id));
    }
    emit commandsChanged();
    return handle;
}

bool PluginCommandHub::removeByHandle(const QString& handle) {
    bool removed = false;
    {
        QMutexLocker locker(&m_mutex);
        removed = m_entries.remove(handle) > 0;
    }
    if (removed) emit commandsChanged();
    return removed;
}

void PluginCommandHub::removeAllForPlugin(const QString& pluginId) {
    bool changed = false;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_entries.begin(); it != m_entries.end(); ) {
            if (it->pluginId == pluginId) { it = m_entries.erase(it); changed = true; }
            else ++it;
        }
    }
    if (changed) emit commandsChanged();
}

QVariantMap PluginCommandHub::executeCommandDetailed(const QString& rawId, const QVariantList& args) {
    const QString id = rawId.trimmed();
    Entry entry;
    {
        QMutexLocker locker(&m_mutex);
        for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
            if (it->id == id && it->owner && !it->owner->isDisposed()) { entry = it.value(); break; }
        }
    }
    if (entry.handle.isEmpty() || !entry.owner || !entry.fn)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("命令不存在或所属插件未运行：") + id}};

    const QPointer<PluginContext> guard = entry.owner;
    const std::shared_ptr<QJSValue> fn = entry.fn;
    QVariant result;
    QString errText;
    auto runGuarded = [guard, fn, args, &result, &errText]() {
        if (!guard || guard->isDisposed() || guard->isCircuitTripped() || !guard->engine()) {
            errText = QStringLiteral("命令所属插件已停止");
            return;
        }
        QJSEngine* eng = guard->engine();
        QJSValueList jsArgs;
        for (const QVariant& a : args) jsArgs.append(eng->toScriptValue(a));
        bool ok = false;
        const QJSValue ret = guard->callJsFunction(*fn, jsArgs, QStringLiteral("命令执行"), 5000, &ok);
        if (!ok || ret.isError()) {
            errText = QStringLiteral("命令执行异常或超时");
            return;
        }
        result = jsonRoundTrip(ret.toVariant());
    };

    if (QThread::currentThread() == guard->thread()) runGuarded();
    else QMetaObject::invokeMethod(guard.data(), runGuarded, Qt::BlockingQueuedConnection);

    if (!errText.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), errText}};
    return {{QStringLiteral("ok"), true}, {QStringLiteral("result"), result}};
}

QVariant PluginCommandHub::executeCommand(const QString& id, const QVariantList& args) {
    return executeCommandDetailed(id, args).value(QStringLiteral("result"));
}

// ---------------- ctx.commands ----------------

PluginCommandScope::PluginCommandScope(PluginContext* ctx, PluginCommandHub* sharedHub, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(sharedHub ? sharedHub : new PluginCommandHub(this)) {
    if (m_hub) {
        connect(m_hub.data(), &PluginCommandHub::noticeRequested,
                m_context, &PluginContext::noticeRequested);
    }
}

QString PluginCommandScope::registerCommand(const QString& id, const QJSValue& handler,
                                            const QVariantMap& options) {
    if (!m_context || m_context->isDisposed() || !m_hub) return {};
    QString err;
    const QString handle = m_hub->registerCommand(id, options, m_context, handler, &err);
    if (handle.isEmpty()) {
        if (!err.isEmpty()) m_context->reportScriptError(QStringLiteral("ctx.commands.register"), err);
        return {};
    }
    m_handles.insert(handle);
    m_context->addCppDisposer([self = QPointer<PluginCommandScope>(this), handle]() {
        if (self) self->removeCommand(handle);
    });
    return handle;
}

bool PluginCommandScope::removeCommand(const QString& handle) {
    if (!m_handles.remove(handle)) return false;
    return m_hub ? m_hub->removeByHandle(handle) : false;
}

QVariant PluginCommandScope::executeCommand(const QString& id, const QVariantList& args) {
    if (!m_context || m_context->isDisposed() || !m_hub) return {};
    const QVariantMap res = m_hub->executeCommandDetailed(id, args);
    if (!res.value(QStringLiteral("ok")).toBool()) {
        m_context->reportScriptError(QStringLiteral("ctx.commands.execute"),
                                     res.value(QStringLiteral("error")).toString());
        return {};
    }
    return res.value(QStringLiteral("result"));
}

QVariantList PluginCommandScope::listCommands() const {
    return m_hub ? m_hub->listCommands() : QVariantList{};
}

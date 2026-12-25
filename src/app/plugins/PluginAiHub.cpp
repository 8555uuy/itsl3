#include "PluginAiHub.h"

#include "PluginContext.h"

#include <QRegularExpression>
#include <QSettings>
#include <QUuid>
#include <QTimer>

#include <algorithm>

namespace {

QVariant readIniValue(const QString& path, const QString& key, const QVariant& fallback) {
    QSettings ini(path, QSettings::IniFormat);
    const QVariant v = ini.value(key, fallback);
    if (fallback.typeId() == QMetaType::Bool) {
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("false") || s == QLatin1String("0")) return false;
        if (s == QLatin1String("true") || s == QLatin1String("1")) return true;
    }
    return v;
}

} // namespace

PluginAiHub::PluginAiHub(const PluginHostServices& services, const QString& settingsFilePath, QObject* parent)
    : QObject(parent), m_services(services), m_settingsFilePath(settingsFilePath) {}

QVariant PluginAiHub::readSetting(const QString& key, const QVariant& fallback) const {
    if (m_settingsFilePath.isEmpty()) return QSettings().value(key, fallback);
    return readIniValue(m_settingsFilePath, key, fallback);
}

void PluginAiHub::writeSetting(const QString& key, const QVariant& value) const {
    if (m_settingsFilePath.isEmpty()) {
        QSettings s;
        s.setValue(key, value);
        return;
    }
    QSettings ini(m_settingsFilePath, QSettings::IniFormat);
    ini.setValue(key, value);
    ini.sync();
}

bool PluginAiHub::enabled() const {
    return readSetting(QStringLiteral("ai/enabled"), true).toBool();
}

void PluginAiHub::setEnabled(bool on) {
    if (enabled() == on) return;
    writeSetting(QStringLiteral("ai/enabled"), on);
    emit enabledChanged();
}

bool PluginAiHub::confirmSensitive() const {
    return readSetting(QStringLiteral("ai/confirmSensitive"), true).toBool();
}

void PluginAiHub::setConfirmSensitive(bool on) {
    if (confirmSensitive() == on) return;
    writeSetting(QStringLiteral("ai/confirmSensitive"), on);
    emit confirmSensitiveChanged();
}

QVariantMap PluginAiHub::currentConfirmation() const {
    for (const PendingConfirm& p : m_pending) {
        if (!p.ctx || p.ctx->isDisposed()) continue;
        QVariantMap info = p.info;
        info.insert(QStringLiteral("open"), true);
        info.insert(QStringLiteral("id"), p.id);
        info.insert(QStringLiteral("queuedCount"), qMax(0, static_cast<int>(m_pending.size()) - 1));
        return info;
    }
    return {{QStringLiteral("open"), false}};
}

void PluginAiHub::requestConfirmation(PluginContext* ctx, const QVariantMap& info, std::function<void(bool)> callback) {
    if (!enabled() || !ctx || ctx->isDisposed()) {
        callback(false);
        return;
    }
    if (!confirmSensitive()) {
        callback(true);
        return;
    }
    PendingConfirm p;
    p.id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(12);
    p.ctx = ctx;
    p.info = info;
    p.callback = std::move(callback);
    const QString id = p.id;
    m_pending.push_back(std::move(p));
    emit currentConfirmationChanged();

    QTimer::singleShot(120000, this, [this, id]() {
        // 超时未响应视为拒绝，防止工具调用链永久挂起
        respondConfirmation(id, false);
    });
}

void PluginAiHub::respondConfirmation(const QString& id, bool approved) {
    std::vector<PendingConfirm> removed;
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it->id == id) {
            removed.push_back(std::move(*it));
            it = m_pending.erase(it);
        } else {
            ++it;
        }
    }
    emit currentConfirmationChanged();
    emitPendingCallbacks(removed, approved);
}

void PluginAiHub::rejectPendingForContext(PluginContext* ctx) {
    if (!ctx) return;
    std::vector<PendingConfirm> removed;
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it->ctx.data() == ctx) {
            removed.push_back(std::move(*it));
            it = m_pending.erase(it);
        } else {
            ++it;
        }
    }
    if (!removed.empty()) {
        emit currentConfirmationChanged();
        emitPendingCallbacks(removed, false);
    }
}

void PluginAiHub::emitPendingCallbacks(const std::vector<PendingConfirm>& removed, bool approved) {
    for (const auto& p : removed) {
        if (p.callback) {
            const std::function<void(bool)> cb = p.callback;
            // 延迟到下一轮事件循环执行回调，避免在 UI 按钮点击栈内直接触发新一轮网络请求或重入
            QTimer::singleShot(0, this, [cb, approved]() { cb(approved); });
        }
    }
}

bool PluginAiHub::registerAdapter(PluginContext* owner, const QString& name,
                                  const std::shared_ptr<QJSValue>& buildRequest,
                                  const std::shared_ptr<QJSValue>& parseResponse) {
    if (!owner || owner->isDisposed() || name.isEmpty()) return false;
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{2,40}$"));
    if (!re.match(name).hasMatch()) return false;
    if (!buildRequest && !parseResponse) return false;

    for (auto it = m_adapters.begin(); it != m_adapters.end();) {
        if (it->name == name) {
            // 同名覆盖仅限原属主插件自己更新，避免其他插件劫持已注册的适配器
            if (it->owner.data() != owner) return false;
            it = m_adapters.erase(it);
        } else {
            ++it;
        }
    }

    AdapterEntry e;
    e.owner = owner;
    e.pluginId = owner->pluginId();
    e.name = name;
    e.buildRequest = buildRequest;
    e.parseResponse = parseResponse;
    m_adapters.append(e);
    emit adapterListChanged();

    const QPointer<PluginAiHub> self(this);
    const QPointer<PluginContext> ownerGuard(owner);
    owner->addCppDisposer([self, ownerGuard]() {
        if (self && ownerGuard) self->removeAdaptersFor(ownerGuard.data());
    });
    return true;
}

bool PluginAiHub::unregisterAdapter(PluginContext* owner, const QString& name) {
    for (int i = m_adapters.size() - 1; i >= 0; --i) {
        if (m_adapters.at(i).name == name && m_adapters.at(i).owner.data() == owner) {
            m_adapters.removeAt(i);
            emit adapterListChanged();
            return true;
        }
    }
    return false;
}

void PluginAiHub::removeAdaptersFor(PluginContext* owner) {
    if (!owner) return;
    bool changed = false;
    for (int i = m_adapters.size() - 1; i >= 0; --i) {
        if (m_adapters.at(i).owner.data() == owner) {
            m_adapters.removeAt(i);
            changed = true;
        }
    }
    if (changed) emit adapterListChanged();
}

bool PluginAiHub::lookupAdapter(const QString& name, QPointer<PluginContext>* owner,
                                std::shared_ptr<QJSValue>* buildRequest,
                                std::shared_ptr<QJSValue>* parseResponse) const {
    for (const AdapterEntry& e : m_adapters) {
        if (e.name != name) continue;
        if (!e.owner || e.owner->isDisposed()) continue;
        if (owner) *owner = e.owner;
        if (buildRequest) *buildRequest = e.buildRequest;
        if (parseResponse) *parseResponse = e.parseResponse;
        return true;
    }
    return false;
}

QVariantList PluginAiHub::adapterList() const {
    QVariantList out;
    for (const AdapterEntry& e : m_adapters) {
        if (!e.owner || e.owner->isDisposed()) continue;
        out.append(QVariantMap{
            {QStringLiteral("name"), e.name},
            {QStringLiteral("pluginId"), e.pluginId},
        });
    }
    return out;
}

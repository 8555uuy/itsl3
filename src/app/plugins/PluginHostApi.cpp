#include "PluginHostApi.h"

#include "launch/ILaunchHook.h"
#include "launch/LaunchHookRegistry.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QJSEngine>
#include <QMetaObject>
#include <QPointer>
#include <QSaveFile>
#include <QThread>
#include <QUrl>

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

// 把 QML 插件传入的 JS 函数包装成 ILaunchHook，钩子上下文里绝不泄露账号令牌。
class CallbackLaunchHook final : public ILaunchHook {
public:
    CallbackLaunchHook(QString id, QJSValue fn, PluginHostApi* host)
        : m_id(std::move(id)), m_fn(std::make_shared<QJSValue>(fn)), m_host(host), m_thread(host->thread()) {}

    QString id() const override { return m_id; }

    void apply(const LaunchHookContext& context, LaunchHookOptions& out) const override {
        if (m_fn->isNull() || m_fn->isUndefined() || !m_host) return;
        QVariantMap ctx;
        ctx.insert(QStringLiteral("versionId"), context.versionId);
        ctx.insert(QStringLiteral("gameVersion"), context.gameVersion);
        ctx.insert(QStringLiteral("instanceDir"), context.instanceDir);
        ctx.insert(QStringLiteral("javaPath"), context.javaPath);
        QVariantMap safeAcc;
        const QVariantMap rawAcc = context.account.toVariantMap();
        for (const char* key : {"id", "name", "type", "uuid"}) {
            const QString k = QString::fromLatin1(key);
            safeAcc.insert(k, rawAcc.value(k).toString());
        }
        ctx.insert(QStringLiteral("account"), safeAcc);
        LaunchHookOptions parsed;
        bool called = false;
        const auto runOnGui = [this, &ctx, &parsed, &called]() {
            if (!m_host) return;
            QJSEngine* eng = m_host->internalQmlEngine();
            if (!eng) return;
            QJSValue arg = eng->toScriptValue(ctx);
            QJSValue ret = m_fn->call(QJSValueList{arg});
            called = true;
            if (ret.isError()) {
                const QString detail = ret.toString().left(300);
                m_host->emitHookErrorNotice(detail);
                return;
            }
            if (!ret.isObject()) return; // undefined / 非对象视为不修改
            const QVariantMap map = ret.toVariant().toMap();
            parsed.jvmArgs = cleanStringList(map.value(QStringLiteral("jvmArgs")));
            parsed.gameArgs = cleanStringList(map.value(QStringLiteral("gameArgs")));
            parsed.environment = cleanEnvironment(map.value(QStringLiteral("environment")));
            parsed.cancelled = map.value(QStringLiteral("cancelled")).toBool();
            parsed.cancelReason = map.value(QStringLiteral("cancelReason")).toString().left(300);
        };

        if (QThread::currentThread() == m_thread) {
            runOnGui();
        } else if (m_host) {
            // 跨线程调用切回 QML 引擎所在线程；宿主对象若已销毁则 invokeMethod 自动不执行
            const bool invoked = QMetaObject::invokeMethod(m_host.data(), runOnGui, Qt::BlockingQueuedConnection);
            if (!invoked) return;
        }

        if (!called) return;
        out.jvmArgs.append(parsed.jvmArgs);
        out.gameArgs.append(parsed.gameArgs);
        for (auto it = parsed.environment.constBegin(); it != parsed.environment.constEnd(); ++it) {
            out.environment.insert(it.key(), it.value());
        }
        if (parsed.cancelled) {
            out.cancelled = true;
            out.cancelReason = parsed.cancelReason;
        }
    }

private:
    QString m_id;
    std::shared_ptr<QJSValue> m_fn;
    QPointer<PluginHostApi> m_host;
    QThread* m_thread;
};

} // namespace

PluginHostApi::PluginHostApi(const QString& pluginId, const QString& pluginName, const QString& pluginVersion,
                             const QStringList& grantedPermissions,
                             const QString& storageFilePath, const PluginHostServices& services,
                             QObject* parent, const QString& hookScope)
    : QObject(parent), m_pluginId(pluginId), m_pluginName(pluginName), m_pluginVersion(pluginVersion),
      m_permissions(grantedPermissions), m_storageFilePath(storageFilePath), m_services(services),
      m_hookId(QStringLiteral("plugin-launch-hook:") + pluginId
               + (hookScope.isEmpty() ? QString() : QStringLiteral(":") + hookScope)),
      m_hookRegistry(services.launchHooks) {
    loadStorage();
}

PluginHostApi::~PluginHostApi() {
    if (m_hookRegistry) m_hookRegistry->removeHook(m_hookId);
}

bool PluginHostApi::hasPermission(const QString& name) const {
    return m_permissions.contains(name);
}

bool PluginHostApi::requirePermission(const QString& name) {
    if (hasPermission(name)) return true;
    emit noticeRequested(QStringLiteral("插件「%1」未获授权：%2").arg(m_pluginName, name), true);
    return false;
}

QVariantList PluginHostApi::getInstances() {
    QVariantList result;
    if (!requirePermission(QStringLiteral("instances.read"))) return result;
    return m_services.listInstances ? m_services.listInstances() : QVariantList();
}

bool PluginHostApi::launchInstance(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("game.launch")) || !m_services.launchInstance) return false;
    const QString id = instanceId.trimmed();
    if (id.isEmpty()) return false;
    return m_services.launchInstance(id);
}

QString PluginHostApi::currentAccountName() {
    if (!requirePermission(QStringLiteral("account.read")) || !m_services.currentAccountName) return QString();
    return m_services.currentAccountName();
}

bool PluginHostApi::openUrl(const QString& url) {
    if (!requirePermission(QStringLiteral("shell.openUrl"))) return false;
    const QUrl parsed(url.trimmed());
    const QString scheme = parsed.scheme().toLower();
    if (!parsed.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https")))
        return false;
    return QDesktopServices::openUrl(parsed);
}

bool PluginHostApi::isInstanceRunning(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("game.control")) || !m_services.isInstanceRunning) return false;
    return m_services.isInstanceRunning(instanceId);
}

void PluginHostApi::terminateInstance(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("game.control")) || !m_services.terminateInstance) return;
    const QString id = instanceId.trimmed();
    if (!id.isEmpty()) m_services.terminateInstance(id);
}

bool PluginHostApi::openInstanceFolder(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("instances.open")) || !m_services.openInstanceDir) return false;
    return m_services.openInstanceDir(instanceId, QString());
}

bool PluginHostApi::openInstanceSubDir(const QString& instanceId, const QString& subDir) {
    if (!requirePermission(QStringLiteral("instances.open")) || !m_services.openInstanceDir) return false;
    return m_services.openInstanceDir(instanceId, subDir);
}

QVariantList PluginHostApi::getMods(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("mods.read")) || !m_services.listMods) return {};
    return m_services.listMods(instanceId);
}

bool PluginHostApi::setModEnabled(const QString& instanceId, const QString& fileName, bool enabled) {
    if (!requirePermission(QStringLiteral("mods.manage")) || !m_services.setModEnabled) return false;
    return m_services.setModEnabled(instanceId, fileName, enabled);
}

bool PluginHostApi::openModsFolder(const QString& instanceId) {
    if (!requirePermission(QStringLiteral("mods.manage")) || !m_services.openModsDir) return false;
    return m_services.openModsDir(instanceId);
}

QVariantList PluginHostApi::getAccounts() {
    if (!requirePermission(QStringLiteral("accounts.manage")) || !m_services.listAccounts) return {};
    return m_services.listAccounts();
}

bool PluginHostApi::selectAccount(const QString& accountId) {
    if (!requirePermission(QStringLiteral("accounts.manage")) || !m_services.selectAccount) return false;
    const QString id = accountId.trimmed();
    if (id.isEmpty()) return false;
    return m_services.selectAccount(id);
}

bool PluginHostApi::registerLaunchHook(const QJSValue& callback) {
    if (!requirePermission(QStringLiteral("launch.hook"))) return false;
    if (!m_hookRegistry || !m_qmlEngine) {
        emit noticeRequested(QStringLiteral("启动钩子服务当前不可用（页面尚未完成初始化）"), true);
        return false;
    }
    if (!callback.isCallable()) {
        emit noticeRequested(QStringLiteral("registerLaunchHook 需要一个函数参数"), true);
        return false;
    }
    m_hookRegistry->addHook(std::make_unique<CallbackLaunchHook>(m_hookId, callback, this));
    return true;
}

void PluginHostApi::unregisterLaunchHook() {
    if (!m_hookRegistry) return;
    m_hookRegistry->removeHook(m_hookId);
}

bool PluginHostApi::hasLaunchHook() const {
    if (!hasPermission(QStringLiteral("launch.hook")) || !m_hookRegistry) return false;
    return m_hookRegistry->hasHook(m_hookId);
}

bool PluginHostApi::loadStorage() {
    QFile file(m_storageFilePath);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return false;
    m_storage = doc.object();
    return true;
}

QVariant PluginHostApi::getStorage(const QString& key, const QVariant& fallback) const {
    if (!m_storage.contains(key)) return fallback;
    return m_storage.value(key).toVariant();
}

bool PluginHostApi::setStorage(const QString& key, const QVariant& value) {
    if (key.isEmpty() || key.size() > 64) return false;
    QJsonObject next = m_storage;
    next.insert(key, QJsonValue::fromVariant(value));
    const QByteArray bytes = QJsonDocument(next).toJson(QJsonDocument::Compact);
    if (bytes.size() > 1024 * 1024) return false; // 限制单插件本地存储 1 MiB

    QDir().mkpath(QFileInfo(m_storageFilePath).absolutePath());
    QSaveFile file(m_storageFilePath);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(bytes) != bytes.size() || !file.commit()) return false;
    m_storage = next;
    return true;
}

void PluginHostApi::notify(const QString& message) {
    emit noticeRequested(message.left(300), false);
}

void PluginHostApi::navigate(const QString& pageId) {
    emit navigateRequested(pageId);
}

void PluginHostApi::emitHookErrorNotice(const QString& detail) {
    emit noticeRequested(QStringLiteral("插件「%1」启动钩子执行出错（已跳过本次钩子）：%2").arg(m_pluginName, detail), true);
}

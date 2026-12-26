#include "PluginInstanceScopes.h"

#include "PluginContext.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrl>

bool PluginInstanceScope::allow(const QString& permission) {
    if (m_context->hasPermission(permission)) return true;
    m_context->reportPermissionDenied(permission);
    return false;
}

QVariantList PluginInstanceScope::list() {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("instances.read")) || !s.listInstances) return {};
    return s.listInstances();
}

bool PluginInstanceScope::launch(const QString& instanceId) {
    const auto& s = m_context->hostServices();
    const QString id = instanceId.trimmed();
    if (!allow(QStringLiteral("game.launch")) || id.isEmpty() || !s.launchInstance) return false;
    return s.launchInstance(id);
}

bool PluginInstanceScope::isRunning(const QString& instanceId) {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("game.control")) || !s.isInstanceRunning) return false;
    return s.isInstanceRunning(instanceId);
}

void PluginInstanceScope::terminate(const QString& instanceId) {
    const auto& s = m_context->hostServices();
    const QString id = instanceId.trimmed();
    if (allow(QStringLiteral("game.control")) && !id.isEmpty() && s.terminateInstance) s.terminateInstance(id);
}

bool PluginInstanceScope::openFolder(const QString& instanceId, const QString& subDir) {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("instances.open")) || !s.openInstanceDir) return false;
    return s.openInstanceDir(instanceId, subDir);
}

QVariantList PluginInstanceScope::mods(const QString& instanceId) {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("mods.read")) || !s.listMods) return {};
    return s.listMods(instanceId);
}

bool PluginInstanceScope::setModEnabled(const QString& instanceId, const QString& fileName, bool enabled) {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("mods.manage")) || !s.setModEnabled) return false;
    return s.setModEnabled(instanceId, fileName, enabled);
}

bool PluginInstanceScope::openModsFolder(const QString& instanceId) {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("mods.manage")) || !s.openModsDir) return false;
    return s.openModsDir(instanceId);
}

QVariantList PluginInstanceScope::accounts() {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("accounts.manage")) || !s.listAccounts) return {};
    return s.listAccounts();
}

bool PluginInstanceScope::selectAccount(const QString& accountId) {
    const auto& s = m_context->hostServices();
    const QString id = accountId.trimmed();
    if (!allow(QStringLiteral("accounts.manage")) || id.isEmpty() || !s.selectAccount) return false;
    return s.selectAccount(id);
}

QString PluginInstanceScope::currentAccountName() {
    const auto& s = m_context->hostServices();
    if (!allow(QStringLiteral("account.read")) || !s.currentAccountName) return {};
    return s.currentAccountName();
}

PluginStorageScope::PluginStorageScope(const QString& filePath, QObject* parent)
    : QObject(parent), m_filePath(filePath) {
    QFile f(m_filePath);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) m_data = doc.object().toVariantMap();
    }
}

QVariant PluginStorageScope::get(const QString& key, const QVariant& fallback) const {
    return m_data.value(key, fallback);
}

bool PluginStorageScope::set(const QString& key, const QVariant& value) {
    if (key.isEmpty() || key.size() > 64) return false;
    QVariantMap next = m_data;
    next.insert(key, value);
    return writeFile(next);
}

bool PluginStorageScope::remove(const QString& key) {
    if (!m_data.contains(key)) return true;
    QVariantMap next = m_data;
    next.remove(key);
    return writeFile(next);
}

bool PluginStorageScope::writeFile(const QVariantMap& next) {
    const QByteArray bytes = QJsonDocument::fromVariant(next).toJson(QJsonDocument::Compact);
    if (bytes.size() > 1024 * 1024) return false;
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) return false;
    m_data = next;
    return true;
}

bool PluginShellScope::openUrl(const QString& url) {
    if (!m_context->hasPermission(QStringLiteral("shell.openUrl"))) {
        m_context->reportPermissionDenied(QStringLiteral("shell.openUrl"));
        return false;
    }
    const QUrl parsed(url.trimmed());
    const QString scheme = parsed.scheme().toLower();
    if (!parsed.isValid() || (scheme != QLatin1String("http") && scheme != QLatin1String("https"))) return false;
    return QDesktopServices::openUrl(parsed);
}

bool PluginDevScope::allow() {
    if (!m_context->hasPermission(QStringLiteral("files.fullAccess"))) {
        m_context->reportPermissionDenied(QStringLiteral("files.fullAccess"));
        return false;
    }
    return true;
}

QString PluginDevScope::pluginsDir() {
    if (!allow()) return {};
    const QString dataDir = m_context->pluginDataDir(); // <pluginsRoot>/data/<pluginId>
    return QDir::cleanPath(QDir(dataDir).absoluteFilePath(QStringLiteral("../..")));
}

QVariantMap PluginDevScope::syncPermissions(const QString& id, const QVariantList& permissions) {
    if (!allow()) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 files.fullAccess 权限")}};
    if (!m_context->hostServices().syncDevPermissions)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("宿主未提供开发权限同步接口")}};
    return m_context->hostServices().syncDevPermissions(id, permissions);
}

QVariantMap PluginDevScope::installPackage(const QString& packagePath, const QVariantList& permissions) {
    if (!allow()) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 files.fullAccess 权限")}};
    if (!m_context->hostServices().installDevPackage)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("宿主未提供本地包安装接口")}};
    return m_context->hostServices().installDevPackage(packagePath, permissions);
}

QVariantMap PluginDevScope::registerMarketSource(const QString& name, const QString& url, const QString& publicKey) {
    if (!allow()) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 files.fullAccess 权限")}};
    if (!m_context->hostServices().registerMarketSource)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("宿主未提供市场源注册接口")}};
    return m_context->hostServices().registerMarketSource(name, url, publicKey);
}

QVariantMap PluginDevScope::installFromMarket(const QString& id) {
    if (!allow()) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 files.fullAccess 权限")}};
    if (!m_context->hostServices().installMarketPlugin)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("宿主未提供市场安装接口")}};
    return m_context->hostServices().installMarketPlugin(id);
}

bool PluginDevScope::openPluginsFolder() {
    if (!allow()) return false;
    const QString dir = pluginsDir();
    return !dir.isEmpty() && QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

#include "PluginHostApi.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSaveFile>
#include <QUrl>

PluginHostApi::PluginHostApi(const QString& pluginId, const QString& pluginName, const QString& pluginVersion,
                             const QStringList& grantedPermissions,
                             const QString& storageFilePath, const PluginHostServices& services, QObject* parent)
    : QObject(parent), m_pluginId(pluginId), m_pluginName(pluginName), m_pluginVersion(pluginVersion),
      m_permissions(grantedPermissions), m_storageFilePath(storageFilePath), m_services(services) {
    loadStorage();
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

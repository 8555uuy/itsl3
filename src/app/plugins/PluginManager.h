#pragma once

#include "PluginHostApi.h"
#include "PluginPackage.h"
#include "PluginContext.h"
#include "PluginRuntime.h"
#include "PluginSecrets.h"
#include "PluginUiBridge.h"
#include "PluginAiHub.h"

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>


class PluginMarketplace;
class PluginCommandHub;
class QFileSystemWatcher;
class QTimer;

/// QML 插件运行时管理器：扫描/安装/启停/卸载 .itslpack 插件、
/// 持久化用户批准的权限与启用状态、拉取官方 plugins.json 并校验 Ed25519 签名。
class PluginManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList pagePlugins READ pagePlugins NOTIFY pagePluginsChanged)
    Q_PROPERTY(QVariantList sidebarPluginPages READ sidebarPluginPages NOTIFY pagePluginsChanged)
    Q_PROPERTY(QVariantMap trippedPlugins READ trippedPlugins NOTIFY runtimeErrorsChanged)
    Q_PROPERTY(QObject* uiHub READ uiHub CONSTANT)
    Q_PROPERTY(QObject* marketplace READ marketplace CONSTANT)
    Q_PROPERTY(PluginAiHub* aiHub READ aiHub CONSTANT)
    Q_PROPERTY(QVariantList officialPlugins READ officialPlugins NOTIFY officialPluginsChanged)
    Q_PROPERTY(QVariantMap runtimeErrors READ runtimeErrors NOTIFY runtimeErrorsChanged)
    Q_PROPERTY(bool registryBusy READ registryBusy NOTIFY registryChanged)
    Q_PROPERTY(QString registryStatus READ registryStatus NOTIFY registryChanged)
    Q_PROPERTY(bool installBusy READ installBusy NOTIFY installBusyChanged)
    Q_PROPERTY(QString appVersionString READ appVersionString CONSTANT)
    Q_PROPERTY(bool developerMode READ developerMode NOTIFY developerModeChanged)
    Q_PROPERTY(bool autoReload READ autoReload NOTIFY autoReloadChanged)
    Q_PROPERTY(int autoReloadCount READ autoReloadCount NOTIFY autoReloadCountChanged)
    Q_PROPERTY(QObject* commandHub READ commandHub CONSTANT)

public:
    explicit PluginManager(const QString& rootDir, const PluginHostServices& services = {}, QObject* parent = nullptr);
    ~PluginManager() override;

    QVariantList plugins() const { return m_plugins; }
    QVariantList pagePlugins() const { return m_pagePlugins; }
    QVariantList sidebarPluginPages() const;
    QVariantMap trippedPlugins() const { return m_trippedPlugins; }
    QObject* uiHub() const { return m_uiHub; }
    QObject* marketplace() const;
    PluginAiHub* aiHub() const { return m_aiHub; }
    QVariantList officialPlugins() const { return m_officialPlugins; }
    QVariantMap runtimeErrors() const { return m_runtimeErrors; }
    bool registryBusy() const { return m_registryBusy; }
    QString registryStatus() const { return m_registryStatus; }
    bool installBusy() const { return m_installBusy; }
    QString appVersionString() const { return m_services.appVersion; }
    bool developerMode() const { return m_developerMode; }
    bool autoReload() const { return m_autoReload; }
    int autoReloadCount() const { return m_autoReloadCount; }
    QObject* commandHub() const;

    QString rootDir() const { return m_rootDir; }

    Q_INVOKABLE void installLocalPluginPackage(const QString& packagePath);
    Q_INVOKABLE QVariantMap inspectPluginPackage(const QString& packagePath);
    Q_INVOKABLE QVariantMap installPluginPackage(const QString& packagePath, const QVariantList& grantedPermissions);
    Q_INVOKABLE void setPluginEnabled(const QString& id, bool enabled);
    Q_INVOKABLE bool uninstallPlugin(const QString& id);
    Q_INVOKABLE void retryPluginPage(const QString& id);
    Q_INVOKABLE void reportRuntimeError(const QString& id, const QString& message);
    Q_INVOKABLE void clearRuntimeError(const QString& id);
    Q_INVOKABLE QObject* hostApiForPlugin(const QString& id);
    Q_INVOKABLE QObject* contextApiForPlugin(const QString& id);
    Q_INVOKABLE void reloadPlugin(const QString& id);
    Q_INVOKABLE QVariantMap getPluginConfig(const QString& id) const;
    Q_INVOKABLE bool setPluginConfigValue(const QString& id, const QString& key, const QVariant& value);
    Q_INVOKABLE QVariantMap pluginRuntimeStats(const QString& id) const;

    void publishEvent(const QString& name, const QVariantMap& payload = {});
    QVariantList collectCrashAnalyses(const QVariantMap& report);
    Q_INVOKABLE void restoreAllOverrides();
    Q_INVOKABLE void notifyInstallFlowFinished(bool installed) { emit installFlowFinished(installed); }

    Q_INVOKABLE void refreshOfficialRegistry();
    Q_INVOKABLE void installOfficialPlugin(const QString& id);
    Q_INVOKABLE void openPluginsFolder();
    Q_INVOKABLE void setDeveloperMode(bool enabled);
    Q_INVOKABLE void setAutoReload(bool enabled);
    Q_INVOKABLE void navigateToManager() { emit navigateRequested(QStringLiteral("plugins")); }

    Q_INVOKABLE QVariantList permissionCatalog() const { return itsl3::PluginPackage::permissionCatalog(); }

signals:
    void pluginsChanged();
    void pagePluginsChanged();
    void officialPluginsChanged();
    void runtimeErrorsChanged();
    void registryChanged();
    void installBusyChanged();
    void developerModeChanged();
    void autoReloadChanged();
    void autoReloadCountChanged();

    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);
    void pluginInstallPreviewReady(const QVariantMap& preview);
    void retryRequested(const QString& id);
    void installFlowFinished(bool installed);
    void pluginConfigChanged(const QString& pluginId, const QString& key, const QVariant& value);

private:
    void loadState();
    bool saveState() const;
    void rescan();
    void rebuildOfficialList();
    void syncOfficialRegistryFromMarket();
    QVariantMap enrichPreview(const itsl3::PluginPackage::InspectResult& inspected);
    bool checkOfficialSignature(const QString& packagePath, const itsl3::PluginPackage::InspectResult& inspected,
                                bool* officialSigned, bool* signatureInvalid, QString* statusText,
                                bool* sourceVerified = nullptr) const;
    void startOfficialDownload(const QVariantMap& entry);
    QString storageFilePath(const QString& id) const;
    QString dataDirPath(const QString& id) const;
    itsl3::PluginSecretsStore secretsStoreFor(const QString& id) const;
    QStringList grantedPermissionsFor(const QString& id) const;
    void handleCircuitBreaker(const QString& id, const QString& reason);
    QVariantMap findState(const QString& id) const;
    void syncJsRuntimes();
    void stopJsRuntime(const QString& id);
    QVariant getPluginConfigValue(const QString& id, const QString& key, const QVariant& fallback) const;
    QJsonObject configSchemaForPlugin(const QString& id) const;
    void refreshWatches();
    void handleWatchedDirChanged(const QString& path);
    void handleWatchedFileChanged(const QString& path);
    void schedulePluginReloadForPath(const QString& path, bool fromRootDir);
    void flushAutoReloads();

    QString m_rootDir;
    PluginHostServices m_services;
    QVariantList m_plugins;
    QVariantList m_pagePlugins;
    QVariantList m_officialPlugins;
    QVariantMap m_runtimeErrors;
    QVariantMap m_state; // id -> {enabled, grantedPermissions(QStringList), officialSigned, sha256}
    QVector<QVariantMap> m_officialRegistry;
    QHash<QString, PluginHostApi*> m_hosts;
    QHash<QString, PluginRuntime*> m_jsRuntimes;
    PluginEventHub* m_eventHub = nullptr;
    PluginServiceHub* m_serviceHub = nullptr;
    PluginUiHub* m_uiHub = nullptr;
    PluginMarketplace* m_marketplace = nullptr;
    PluginAiHub* m_aiHub = nullptr;
    PluginCommandHub* m_commandHub = nullptr;
    QFileSystemWatcher* m_fsWatcher = nullptr;
    QTimer* m_reloadTimer = nullptr;
    QSet<QString> m_pendingReloadIds;
    bool m_rootRescanPending = false;
    int m_internalFsChanges = 0;
    qint64 m_suppressAutoReloadUntilMs = 0;
    bool m_autoReload = true;
    int m_autoReloadCount = 0;
    QVariantMap m_trippedPlugins; // 插件 id -> 熔断原因（保留 enabled=true，但停止后台运行时直至用户恢复）
    QSet<QString> m_suspendingPages;

    bool m_registryBusy = false;
    QString m_registryStatus;
    bool m_installBusy = false;
    bool m_developerMode = false;
    QNetworkAccessManager m_downloadNetwork;
};

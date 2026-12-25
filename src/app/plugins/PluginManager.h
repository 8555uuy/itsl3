#pragma once

#include "PluginHostApi.h"
#include "PluginPackage.h"

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>


/// QML 插件运行时管理器：扫描/安装/启停/卸载 .itslpack 插件、
/// 持久化用户批准的权限与启用状态、拉取官方 plugins.json 并校验 Ed25519 签名。
class PluginManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList pagePlugins READ pagePlugins NOTIFY pagePluginsChanged)
    Q_PROPERTY(QVariantList officialPlugins READ officialPlugins NOTIFY officialPluginsChanged)
    Q_PROPERTY(QVariantMap runtimeErrors READ runtimeErrors NOTIFY runtimeErrorsChanged)
    Q_PROPERTY(bool registryBusy READ registryBusy NOTIFY registryChanged)
    Q_PROPERTY(QString registryStatus READ registryStatus NOTIFY registryChanged)
    Q_PROPERTY(bool installBusy READ installBusy NOTIFY installBusyChanged)

public:
    explicit PluginManager(const QString& rootDir, const PluginHostServices& services = {}, QObject* parent = nullptr);
    ~PluginManager() override;

    QVariantList plugins() const { return m_plugins; }
    QVariantList pagePlugins() const { return m_pagePlugins; }
    QVariantList officialPlugins() const { return m_officialPlugins; }
    QVariantMap runtimeErrors() const { return m_runtimeErrors; }
    bool registryBusy() const { return m_registryBusy; }
    QString registryStatus() const { return m_registryStatus; }
    bool installBusy() const { return m_installBusy; }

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

    Q_INVOKABLE void refreshOfficialRegistry();
    Q_INVOKABLE void installOfficialPlugin(const QString& id);
    Q_INVOKABLE void openPluginsFolder();
    Q_INVOKABLE void navigateToManager() { emit navigateRequested(QStringLiteral("plugins")); }

    Q_INVOKABLE QVariantList permissionCatalog() const { return itsl3::PluginPackage::permissionCatalog(); }

signals:
    void pluginsChanged();
    void pagePluginsChanged();
    void officialPluginsChanged();
    void runtimeErrorsChanged();
    void registryChanged();
    void installBusyChanged();

    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);
    void pluginInstallPreviewReady(const QVariantMap& preview);
    void retryRequested(const QString& id);

private:
    void loadState();
    bool saveState() const;
    void rescan();
    void rebuildOfficialList();
    QVariantMap enrichPreview(const itsl3::PluginPackage::InspectResult& inspected);
    bool checkOfficialSignature(const QString& packagePath, const itsl3::PluginPackage::InspectResult& inspected,
                                bool* officialSigned, bool* signatureInvalid, QString* statusText) const;
    void startOfficialDownload(const QVariantMap& entry);
    void fetchRegistryUrl(const QStringList& urls, int index);
    QString storageFilePath(const QString& id) const;
    QVariantMap findState(const QString& id) const;

    QString m_rootDir;
    PluginHostServices m_services;
    QVariantList m_plugins;
    QVariantList m_pagePlugins;
    QVariantList m_officialPlugins;
    QVariantMap m_runtimeErrors;
    QVariantMap m_state; // id -> {enabled, grantedPermissions(QStringList), officialSigned, sha256}
    QVector<QVariantMap> m_officialRegistry;
    QHash<QString, PluginHostApi*> m_hosts;
    QSet<QString> m_suspendingPages;

    bool m_registryBusy = false;
    QString m_registryStatus;
    bool m_installBusy = false;
    QNetworkAccessManager m_network;
    QNetworkAccessManager m_downloadNetwork;
};

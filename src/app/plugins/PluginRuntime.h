#pragma once

#include "PluginHostApi.h"
#include "PluginPackage.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class LaunchHookRegistry;
class PluginCommandHub;
class PluginContext;
class PluginEventHub;
class PluginServiceHub;
class PluginUiHub;
class PluginAiHub;

/// 单个 main.js 插件的运行实例：拥有专属 QJSEngine、PluginHostApi（JS 命名空间）与 PluginContext。
/// 严格按「先 dispose ctx（注销钩子/视图/子进程并释放 QJSValue）→ 再删引擎」的顺序停止。
class PluginRuntime : public QObject {
    Q_OBJECT
public:
    struct ConfigBridge {
        std::function<QVariant(const QString&, const QVariant&)> get;
        std::function<bool(const QString&, const QVariant&)> set;
        std::function<QVariantMap()> all;
    };

    PluginRuntime(const QString& pluginDir, const itsl3::PluginManifest& manifest,
                  const QStringList& grantedPermissions, const QString& storageFilePath,
                  const PluginHostServices& hostServices,
                  LaunchHookRegistry* hooks, PluginEventHub* eventHub, PluginServiceHub* serviceHub,
                  const ConfigBridge& configBridge, QObject* parent = nullptr,
                  const QString& dataDir = QString(), PluginUiHub* uiHub = nullptr, PluginAiHub* aiHub = nullptr, PluginCommandHub* commandHub = nullptr);
    ~PluginRuntime() override;

    bool start(QString* error = nullptr);
    void stop();
    void notifyConfigChanged(const QString& key, const QVariant& value);

    bool isRunning() const;
    PluginContext* context() const { return m_context; }

signals:
    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);
    void scriptFailed(const QString& message);
    void circuitBreakerTripped(const QString& reason);

private:
    QString m_pluginDir;
    itsl3::PluginManifest m_manifest;
    QStringList m_grantedPermissions;
    QString m_storageFilePath;
    QString m_dataDir;
    PluginHostServices m_hostServices;
    LaunchHookRegistry* m_hooks = nullptr;
    PluginEventHub* m_eventHub = nullptr;
    PluginServiceHub* m_serviceHub = nullptr;
    PluginUiHub* m_uiHub = nullptr;
    PluginAiHub* m_aiHub = nullptr;
    PluginCommandHub* m_commandHub = nullptr;
    ConfigBridge m_configBridge;

    QJSEngine* m_engine = nullptr;
    PluginHostApi* m_hostApi = nullptr;
    PluginContext* m_context = nullptr;
};

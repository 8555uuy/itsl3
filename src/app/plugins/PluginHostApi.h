#pragma once

#include <QHash>
#include <QJSEngine>
#include <QJsonObject>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <functional>

class LaunchHookRegistry;

struct PluginHostServices {
    QString appVersion;
    QString settingsFilePath; // 宿主 settings.ini 路径（供 AI 全局开关等共享设置读取）
    LaunchHookRegistry* launchHooks = nullptr;
    std::function<QVariantList()> listInstances;
    std::function<bool(const QString&)> launchInstance;
    std::function<QString()> currentAccountName;
    std::function<bool(const QString&)> isInstanceRunning;
    std::function<void(const QString&)> terminateInstance;
    std::function<bool(const QString&, const QString&)> openInstanceDir; // (instanceId, subDir 或空)
    std::function<QVariantList(const QString&)> listMods;
    std::function<bool(const QString&, const QString&, bool)> setModEnabled;
    std::function<bool(const QString&)> openModsDir;
    std::function<QVariantList()> listAccounts;
    std::function<bool(const QString&)> selectAccount;
    // v1.0.0 扩展宿主桥接（可选）：实例游戏运行目录与游戏版本对应的最佳 Java 路径
    std::function<QString(const QString&)> instanceRunDir;
    std::function<QString(const QString&)> javaForGameVersion;
};

/// 暴露给 QML 插件的受控宿主接口（context property 名称：host）。
/// 敏感能力按用户批准的权限逐方法校验；插件不直接拿到 Backend 指针。
class PluginHostApi : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString pluginId READ pluginId CONSTANT)
    Q_PROPERTY(QString pluginName READ pluginName CONSTANT)
    Q_PROPERTY(QString pluginVersion READ pluginVersion CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QStringList permissions READ permissions CONSTANT)

public:
    PluginHostApi(const QString& pluginId, const QString& pluginName, const QString& pluginVersion,
                  const QStringList& grantedPermissions,
                  const QString& storageFilePath, const PluginHostServices& services,
                  QObject* parent = nullptr, const QString& hookScope = QString());
    ~PluginHostApi() override;

    QString pluginId() const { return m_pluginId; }
    QString pluginName() const { return m_pluginName; }
    QString pluginVersion() const { return m_pluginVersion; }
    QString appVersion() const { return m_services.appVersion; }
    QStringList permissions() const { return m_permissions; }
    const PluginHostServices& services() const { return m_services; }

    Q_INVOKABLE bool hasPermission(const QString& name) const;
    Q_INVOKABLE QVariantList getInstances();
    Q_INVOKABLE bool launchInstance(const QString& instanceId);
    Q_INVOKABLE QString currentAccountName();
    Q_INVOKABLE bool openUrl(const QString& url);

    // Phase 3：实例运行控制、目录打开、Mod 查询与管理、账号切换
    Q_INVOKABLE bool isInstanceRunning(const QString& instanceId);
    Q_INVOKABLE void terminateInstance(const QString& instanceId);
    Q_INVOKABLE bool openInstanceFolder(const QString& instanceId);
    Q_INVOKABLE bool openInstanceSubDir(const QString& instanceId, const QString& subDir);
    Q_INVOKABLE QVariantList getMods(const QString& instanceId);
    Q_INVOKABLE bool setModEnabled(const QString& instanceId, const QString& fileName, bool enabled);
    Q_INVOKABLE bool openModsFolder(const QString& instanceId);
    Q_INVOKABLE QVariantList getAccounts();
    Q_INVOKABLE bool selectAccount(const QString& accountId);

    // Phase 3：启动钩子（callback(context) => { jvmArgs, gameArgs, environment, cancelled, cancelReason }）
    Q_INVOKABLE bool registerLaunchHook(const QJSValue& callback);
    Q_INVOKABLE void unregisterLaunchHook();
    Q_INVOKABLE bool hasLaunchHook() const;

    Q_INVOKABLE QVariant getStorage(const QString& key, const QVariant& fallback = QVariant()) const;
    Q_INVOKABLE bool setStorage(const QString& key, const QVariant& value);

    Q_INVOKABLE void notify(const QString& message);
    Q_INVOKABLE void navigate(const QString& pageId);

    // 由 PluginView 注入所属 QML 引擎（插件不可见、不可调用）
    void setQmlEngine(QJSEngine* engine) { m_qmlEngine = engine; }
    QJSEngine* internalQmlEngine() const { return m_qmlEngine.data(); }

    // 供内部钩子包装器在出错时回调通知
    void emitHookErrorNotice(const QString& detail);

signals:
    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);

private:
    bool requirePermission(const QString& name);
    bool loadStorage();

    QString m_pluginId;
    QString m_pluginName;
    QString m_pluginVersion;
    QStringList m_permissions;
    QString m_storageFilePath;
    PluginHostServices m_services;
    QJsonObject m_storage;
    QString m_hookId;
    LaunchHookRegistry* m_hookRegistry = nullptr;
    QPointer<QJSEngine> m_qmlEngine;
};

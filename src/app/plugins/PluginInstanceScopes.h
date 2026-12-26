#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class LaunchHookRegistry;
class PluginContext;

/// 宿主提供给插件的运行环境回调集合（不含账号令牌等敏感字段）。
struct PluginHostServices {
    QString appVersion;
    QString settingsFilePath;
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
    std::function<QString(const QString&)> instanceRunDir;
    std::function<QString(const QString&)> javaForGameVersion;
    // 开发与本地源工具回调（供 ctx.dev 使用，由 PluginManager 注入；权限由 PluginDevScope 校验）
    std::function<QVariantMap(const QString&, const QVariantList&)> syncDevPermissions;
    std::function<QVariantMap(const QString&, const QVariantList&)> installDevPackage;
    std::function<QVariantMap(const QString&, const QString&, const QString&)> registerMarketSource;
    std::function<QVariantMap(const QString&)> installMarketPlugin;
};

/// ctx.instances：按权限查询/启动实例、读取与启停 Mod、查询与切换账号。
class PluginInstanceScope : public QObject {
    Q_OBJECT
public:
    explicit PluginInstanceScope(PluginContext* ctx, QObject* parent = nullptr) : QObject(parent), m_context(ctx) {}

    Q_INVOKABLE QVariantList list();
    Q_INVOKABLE bool launch(const QString& instanceId);
    Q_INVOKABLE bool isRunning(const QString& instanceId);
    Q_INVOKABLE void terminate(const QString& instanceId);
    Q_INVOKABLE bool openFolder(const QString& instanceId, const QString& subDir = QString());
    Q_INVOKABLE QVariantList mods(const QString& instanceId);
    Q_INVOKABLE bool setModEnabled(const QString& instanceId, const QString& fileName, bool enabled);
    Q_INVOKABLE bool openModsFolder(const QString& instanceId);
    Q_INVOKABLE QVariantList accounts();
    Q_INVOKABLE bool selectAccount(const QString& accountId);
    Q_INVOKABLE QString currentAccountName();

private:
    bool allow(const QString& permission);
    PluginContext* m_context;
};

/// ctx.storage：插件私有 KV 持久化（storage/<id>.json，上限 1 MiB）。
class PluginStorageScope : public QObject {
    Q_OBJECT
public:
    explicit PluginStorageScope(const QString& filePath, QObject* parent = nullptr);

    Q_INVOKABLE QVariant get(const QString& key, const QVariant& fallback = QVariant()) const;
    Q_INVOKABLE bool set(const QString& key, const QVariant& value);
    Q_INVOKABLE bool remove(const QString& key);

private:
    bool writeFile(const QVariantMap& next);

    QString m_filePath;
    QVariantMap m_data;
};

/// ctx.shell：受控打开外部链接（仅 http/https，需 shell.openUrl 权限）。
class PluginShellScope : public QObject {
    Q_OBJECT
public:
    explicit PluginShellScope(PluginContext* ctx, QObject* parent = nullptr) : QObject(parent), m_context(ctx) {}
    Q_INVOKABLE bool openUrl(const QString& url);

private:
    PluginContext* m_context;
};

/// ctx.dev：插件开发/调试桥（pluginsDir 查询、开发权限同步、本地包安装、本地源注册）。
/// 全部方法要求 files.fullAccess 权限，面向「插件开发工作台」等开发工具类插件。
class PluginDevScope : public QObject {
    Q_OBJECT
public:
    explicit PluginDevScope(PluginContext* ctx, QObject* parent = nullptr) : QObject(parent), m_context(ctx) {}

    Q_INVOKABLE QString pluginsDir();
    Q_INVOKABLE QVariantMap syncPermissions(const QString& id, const QVariantList& permissions);
    Q_INVOKABLE QVariantMap installPackage(const QString& packagePath, const QVariantList& permissions);
    Q_INVOKABLE QVariantMap registerMarketSource(const QString& name, const QString& url, const QString& publicKey);
    Q_INVOKABLE QVariantMap installFromMarket(const QString& id);
    Q_INVOKABLE bool openPluginsFolder();

private:
    bool allow();
    PluginContext* m_context;
};

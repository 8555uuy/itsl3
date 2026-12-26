#pragma once

#include "PluginCoreScopes.h"
#include "PluginHubs.h"
#include "PluginInstanceScopes.h"
#include "PluginPackage.h"

#include <QHash>
#include <QJSEngine>
#include <QJSValue>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <vector>

class PluginUiHub;
class PluginAiHub;
class PluginUiScope;
class PluginDevScope;
class PluginNetScope;
class PluginProcessScope;
class PluginFileScope;
class PluginAiScope;
class PluginSecretsScope;
class PluginCrashScope;
class PluginCordisBridge;
class PluginServerScope;
class PluginCommandHub;
class PluginCommandScope;

/// 暴露给插件 main.js 的 ctx 上下文（Cordis 风格）。
/// 所有经 ctx 注册的副作用（钩子、事件订阅、服务提供、界面、子进程、网络任务与自定义清理）
/// 均在 dispose 时逆序自动回收，插件作者无需手写 unregister。
class PluginContext : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString pluginId READ pluginId CONSTANT)
    Q_PROPERTY(QVariantMap pluginInfo READ pluginInfo CONSTANT)
    Q_PROPERTY(QObject* instances READ instances CONSTANT)
    Q_PROPERTY(QObject* storage READ storage CONSTANT)
    Q_PROPERTY(QObject* shell READ shell CONSTANT)
    Q_PROPERTY(QObject* launch READ launch CONSTANT)
    Q_PROPERTY(QObject* events READ events CONSTANT)
    Q_PROPERTY(QObject* config READ config CONSTANT)
    Q_PROPERTY(QObject* services READ services CONSTANT)
    Q_PROPERTY(QObject* ui READ ui CONSTANT)
    Q_PROPERTY(QObject* net READ net CONSTANT)
    Q_PROPERTY(QObject* processes READ processes CONSTANT)
    Q_PROPERTY(QObject* fs READ fs CONSTANT)
    Q_PROPERTY(QObject* ai READ ai CONSTANT)
    Q_PROPERTY(QObject* secrets READ secrets CONSTANT)
    Q_PROPERTY(QObject* crash READ crash CONSTANT)
    Q_PROPERTY(QObject* cordis READ cordis CONSTANT)
    Q_PROPERTY(QObject* server READ server CONSTANT)
    Q_PROPERTY(QObject* commands READ commands CONSTANT)
    Q_PROPERTY(QObject* clipboard READ clipboard CONSTANT)
    Q_PROPERTY(QObject* dev READ dev CONSTANT)
    Q_PROPERTY(bool disposed READ isDisposed NOTIFY disposedChanged)

public:
    static constexpr int kHookBudgetMs = 500;        // 同步启动钩子单次耗时预算（ms）
    static constexpr int kCallbackBudgetMs = 2000;   // 事件/UI/服务回调单次耗时预算（ms）

    PluginContext(const QString& pluginId, const QVariantMap& pluginInfo,
                  const QStringList& grantedPermissions,
                  const PluginHostServices& hostServices, QJSEngine* engine,
                  LaunchHookRegistry* hooks, PluginEventHub* eventHub, PluginServiceHub* serviceHub,
                  const std::function<QVariant(const QString&, const QVariant&)>& configGet,
                  const std::function<bool(const QString&, const QVariant&)>& configSet,
                  const std::function<QVariantMap()>& configAll,
                  QObject* parent = nullptr,
                  PluginUiHub* uiHub = nullptr,
                  const QString& dataDir = QString(),
                  PluginAiHub* aiHub = nullptr, PluginCommandHub* commandHub = nullptr,
                  const QString& storageFilePath = QString());
    ~PluginContext() override;

    QString pluginId() const { return m_pluginId; }
    QVariantMap pluginInfo() const { return m_pluginInfo; }
    QStringList grantedPermissions() const { return m_grantedPermissions; }
    Q_INVOKABLE bool hasPermission(const QString& p) const { return m_grantedPermissions.contains(p); }

    QObject* instances() const;
    QObject* storage() const;
    QObject* shell() const;
    QObject* launch() const;
    QObject* events() const;
    QObject* config() const;
    QObject* services() const;
    QObject* ui() const;
    QObject* net() const;
    QObject* processes() const;
    QObject* fs() const;
    QObject* ai() const;
    QObject* secrets() const;
    QObject* crash() const;
    QObject* cordis() const;
    QObject* server() const;
    QObject* commands() const;
    QObject* clipboard() const;
    QObject* dev() const;

    QJSEngine* engine() const { return m_engine; }
    PluginEventHub* eventHub() const { return m_eventHub; }
    PluginServiceHub* serviceHub() const { return m_serviceHub; }
    PluginCordisBridge* cordisBridge() const { return m_cordisBridge; }
    bool isDisposed() const { return m_disposed; }
    bool isCircuitTripped() const { return m_circuitTripped; }

    PluginLaunchScope* launchScope() const { return m_launchScope; }
    PluginEventScope* eventScope() const { return m_eventScope; }

    // 沙箱路径与宿主目录解析（供内部各 scope 调用）
    QString pluginDataDir() const { return m_pluginDataDir; }
    QString pluginSecretsFile() const;
    QString instanceRunDirFor(const QString& instanceId) const;
    QString javaPathForGameVersion(const QString& gameVersion) const;
    PluginHostServices hostServices() const { return m_hostServices; }
    QString resolveReadablePath(const QString& rawPath, QString* error = nullptr) const;
    QString resolveWritablePath(const QString& rawPath, QString* error = nullptr) const;
    void reportPermissionDenied(const QString& permission);

    // 崩溃分析器注册与汇总执行（由 PluginCrashScope 调用）
    void addCrashAnalyzer(const std::shared_ptr<QJSValue>& fn);
    QVariantList runCrashAnalyzers(const QVariantMap& crashInfo);

    // Cordis 风格 Effect 与清理栈
    Q_INVOKABLE bool effect(const QJSValue& setup);
    Q_INVOKABLE bool onDispose(const QJSValue& disposer);
    void addCppDisposer(std::function<void()> disposer);
    void addJsDisposer(const QJSValue& fn);
    void trackConnection(const QMetaObject::Connection& conn);

    // 可独立回收的副作用分组（用于 ctx.inject 依赖就绪运行、依赖失效精准清理）
    quint64 beginDisposerGroup();
    bool commitDisposerGroup(quint64 id);
    bool rollbackDisposerGroup();
    void disposeDisposerGroup(quint64 id);

    Q_INVOKABLE void dispose();

    // 统一执行 JS 函数：带耗时预算计时与异常/连续超时熔断统计，返回结果并标记是否成功
    QJSValue callJsFunction(const QJSValue& fn, const QJSValueList& args,
                            const QString& where, int budgetMs, bool* ok = nullptr);
    void invokeCallback(const std::shared_ptr<QJSValue>& fn, const QVariantList& args = {});
    void reportScriptError(const QString& where, const QString& detail);

signals:
    void disposedChanged();
    void disposed();
    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);
    void scriptError(const QString& detail);
    void circuitBreakerTripped(const QString& reason);

private:
    QString m_pluginId;
    QVariantMap m_pluginInfo;
    QStringList m_grantedPermissions;
    QString m_pluginDataDir;
    PluginHostServices m_hostServices;
    QJSEngine* m_engine = nullptr;
    bool m_disposed = false;
    bool m_disposing = false;
    bool m_circuitTripped = false;

    int m_timeoutCount = 0;
    int m_consecutiveErrors = 0;
    QHash<QString, qint64> m_lastPermissionNotice;

    struct DisposerGroup {
        quint64 id = 0;
        std::vector<QJSValue> js;
        std::vector<std::function<void()>> cpp;
    };
    std::vector<DisposerGroup> m_groupStack;
    QHash<quint64, DisposerGroup> m_independentGroups;
    quint64 m_nextGroupId = 1;
    void disposeGroupContents(DisposerGroup& group);
    QVector<std::shared_ptr<QJSValue>> m_crashAnalyzers;

    PluginLaunchScope* m_launchScope = nullptr;
    PluginEventScope* m_eventScope = nullptr;
    PluginConfigScope* m_configScope = nullptr;
    PluginServicesScope* m_servicesScope = nullptr;
    PluginUiScope* m_uiScope = nullptr;
    PluginNetScope* m_netScope = nullptr;
    PluginProcessScope* m_processScope = nullptr;
    PluginFileScope* m_fileScope = nullptr;
    PluginAiScope* m_aiScope = nullptr;
    PluginSecretsScope* m_secretsScope = nullptr;
    PluginCrashScope* m_crashScope = nullptr;
    PluginCordisBridge* m_cordisBridge = nullptr;
    PluginServerScope* m_serverScope = nullptr;
    PluginCommandScope* m_commandScope = nullptr;
    PluginClipboardScope* m_clipboardScope = nullptr;
    PluginInstanceScope* m_instanceScope = nullptr;
    PluginStorageScope* m_storageScope = nullptr;
    PluginDevScope* m_devScope;
    PluginShellScope* m_shellScope = nullptr;
    PluginEventHub* m_eventHub = nullptr;
    PluginServiceHub* m_serviceHub = nullptr;
};

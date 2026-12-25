#pragma once
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

// 启动钩子上下文：在启动参数拼装完成后、创建 Java 进程前提供给钩子
struct LaunchHookContext {
    QString versionId;
    QString gameVersion;
    QString instanceDir;
    QString javaPath;
    QJsonObject account;
};

// 钩子对启动过程的修改：只追加参数和环境变量（JVM 参数由宿主保证插在 mainClass 之前）
struct LaunchHookOptions {
    QStringList jvmArgs;
    QStringList gameArgs;
    QHash<QString, QString> environment;
    bool cancelled = false;
    QString cancelReason;
};

// 启动钩子接口（Phase 1 预留；后续 QML / Sidecar 插件通过注册表包装接入）
class ILaunchHook {
public:
    virtual ~ILaunchHook() = default;

    virtual QString id() const = 0;
    // 数值小的先执行，默认 0
    virtual int priority() const { return 0; }

    virtual void apply(const LaunchHookContext& context, LaunchHookOptions& out) const = 0;
};

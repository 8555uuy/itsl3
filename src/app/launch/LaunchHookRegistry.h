#pragma once
#include "ILaunchHook.h"
#include <QMutex>
#include <memory>
#include <vector>

// 启动钩子注册表：按 priority 升序执行；负责把钩子输出合并进最终 Java 参数列表
class LaunchHookRegistry {
public:
    void addHook(std::unique_ptr<ILaunchHook> hook);
    bool removeHook(const QString& id);
    bool hasHook(const QString& id) const;
    void clear();
    bool isEmpty() const;
    int count() const;

    // 依次执行所有钩子并合并输出
    LaunchHookOptions runAll(const LaunchHookContext& context) const;

    // 把 JVM 参数插到 mainClass 之前、游戏参数追加到末尾；返回是否成功（钩子取消时返回 false）
    bool applyToArguments(QStringList& arguments, const QString& mainClass,
                          const LaunchHookContext& context, QString& errorMessage,
                          QHash<QString, QString>& environment) const;

private:
    std::vector<std::unique_ptr<ILaunchHook>> snapshot() const;
    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<ILaunchHook>> m_hooks;
};

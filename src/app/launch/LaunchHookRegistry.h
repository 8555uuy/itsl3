#pragma once
#include "ILaunchHook.h"
#include <memory>
#include <vector>

// 启动钩子注册表：按 priority 升序执行；负责把钩子输出合并进最终 Java 参数列表
class LaunchHookRegistry {
public:
    void addHook(std::unique_ptr<ILaunchHook> hook);
    void clear();
    bool isEmpty() const { return m_hooks.empty(); }
    int count() const { return static_cast<int>(m_hooks.size()); }

    // 依次执行所有钩子并合并输出
    LaunchHookOptions runAll(const LaunchHookContext& context) const;

    // 把 JVM 参数插到 mainClass 之前、游戏参数追加到末尾；返回是否成功（钩子取消时返回 false）
    bool applyToArguments(QStringList& arguments, const QString& mainClass,
                          const LaunchHookContext& context, QString& errorMessage,
                          QHash<QString, QString>& environment) const;

private:
    std::vector<std::unique_ptr<ILaunchHook>> m_hooks;
};

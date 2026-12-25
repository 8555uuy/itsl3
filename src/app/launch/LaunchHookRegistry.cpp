#include "LaunchHookRegistry.h"
#include <algorithm>

void LaunchHookRegistry::addHook(std::unique_ptr<ILaunchHook> hook) {
    if (!hook) return;
    m_hooks.push_back(std::move(hook));
    std::stable_sort(m_hooks.begin(), m_hooks.end(), [](const auto& a, const auto& b) {
        return a->priority() < b->priority();
    });
}

void LaunchHookRegistry::clear() {
    m_hooks.clear();
}

LaunchHookOptions LaunchHookRegistry::runAll(const LaunchHookContext& context) const {
    LaunchHookOptions merged;
    for (const auto& hook : m_hooks) {
        LaunchHookOptions partial;
        hook->apply(context, partial);
        if (partial.cancelled) {
            merged.cancelled = true;
            merged.cancelReason = partial.cancelReason.isEmpty()
                                      ? QStringLiteral("启动被钩子 %1 拦截").arg(hook->id())
                                      : partial.cancelReason;
            return merged;
        }
        merged.jvmArgs.append(partial.jvmArgs);
        merged.gameArgs.append(partial.gameArgs);
        for (auto it = partial.environment.constBegin(); it != partial.environment.constEnd(); ++it) {
            merged.environment.insert(it.key(), it.value());
        }
    }
    return merged;
}

bool LaunchHookRegistry::applyToArguments(QStringList& arguments, const QString& mainClass,
                                          const LaunchHookContext& context, QString& errorMessage,
                                          QHash<QString, QString>& environment) const {
    if (m_hooks.empty()) return true;
    const LaunchHookOptions merged = runAll(context);
    if (merged.cancelled) {
        errorMessage = merged.cancelReason;
        return false;
    }
    if (!merged.jvmArgs.isEmpty()) {
        int mainIndex = arguments.indexOf(mainClass);
        if (mainIndex < 0) mainIndex = arguments.size();
        arguments = arguments.mid(0, mainIndex) + merged.jvmArgs + arguments.mid(mainIndex);
    }
    arguments.append(merged.gameArgs);
    for (auto it = merged.environment.constBegin(); it != merged.environment.constEnd(); ++it) {
        environment.insert(it.key(), it.value());
    }
    return true;
}

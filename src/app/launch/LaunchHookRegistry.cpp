#include "LaunchHookRegistry.h"
#include <QMutexLocker>
#include <algorithm>

void LaunchHookRegistry::addHook(std::unique_ptr<ILaunchHook> hook) {
    if (!hook) return;
    QMutexLocker locker(&m_mutex);
    // 同 id 覆盖，避免同一来源重复注册
    m_hooks.erase(std::remove_if(m_hooks.begin(), m_hooks.end(),
                                 [&](const auto& item) { return item->id() == hook->id(); }),
                  m_hooks.end());
    m_hooks.push_back(std::move(hook));
    std::stable_sort(m_hooks.begin(), m_hooks.end(), [](const auto& a, const auto& b) {
        return a->priority() < b->priority();
    });
}

bool LaunchHookRegistry::removeHook(const QString& id) {
    QMutexLocker locker(&m_mutex);
    const auto oldSize = m_hooks.size();
    m_hooks.erase(std::remove_if(m_hooks.begin(), m_hooks.end(),
                                 [&](const auto& item) { return item->id() == id; }),
                  m_hooks.end());
    return m_hooks.size() != oldSize;
}

bool LaunchHookRegistry::hasHook(const QString& id) const {
    QMutexLocker locker(&m_mutex);
    for (const auto& item : m_hooks) {
        if (item->id() == id) return true;
    }
    return false;
}

void LaunchHookRegistry::clear() {
    QMutexLocker locker(&m_mutex);
    m_hooks.clear();
}

bool LaunchHookRegistry::isEmpty() const {
    QMutexLocker locker(&m_mutex);
    return m_hooks.empty();
}

int LaunchHookRegistry::count() const {
    QMutexLocker locker(&m_mutex);
    return static_cast<int>(m_hooks.size());
}

LaunchHookOptions LaunchHookRegistry::runAll(const LaunchHookContext& context) const {
    std::vector<const ILaunchHook*> hooks;
    {
        QMutexLocker locker(&m_mutex);
        hooks.reserve(m_hooks.size());
        for (const auto& h : m_hooks) hooks.push_back(h.get());
    }
    LaunchHookOptions merged;
    for (const ILaunchHook* hook : hooks) {
        if (!hook) continue;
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
    if (isEmpty()) return true;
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

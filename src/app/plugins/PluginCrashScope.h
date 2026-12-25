#pragma once

#include "PluginContext.h"

#include <QJSValue>

/// ctx.crash：注册崩溃日志分析器（需 crash.analyze 权限）。
/// 分析函数入参为 { instanceId, exitCode, logPath, crashFile, summary, findings, logTail, gameVersion }，
/// 返回 { title, summary, suggestions: [字符串...], severity?: "info"|"warning"|"critical" }。
/// 插件停用时自动注销，插件抛错或超时不影响内置崩溃诊断。
class PluginCrashScope : public QObject {
    Q_OBJECT
public:
    explicit PluginCrashScope(PluginContext* ctx, QObject* parent = nullptr)
        : QObject(parent), m_context(ctx) {}

    Q_INVOKABLE bool registerAnalyzer(const QJSValue& callback) {
        if (!callback.isCallable() || m_context->isDisposed()) return false;
        if (!m_context->hasPermission(QStringLiteral("crash.analyze"))) {
            m_context->reportPermissionDenied(QStringLiteral("crash.analyze"));
            return false;
        }
        m_context->addCrashAnalyzer(std::make_shared<QJSValue>(callback));
        return true;
    }

private:
    PluginContext* m_context;
};

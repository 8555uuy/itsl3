#pragma once

#include "PluginContext.h"
#include "PluginSecrets.h"

#include <QJSValue>

/// ctx.secrets：读写插件私有加密密钥库（需 secrets.use 权限）。
/// 存储在插件安装目录的 secrets.json 中（Windows DPAPI 加密），卸载插件时自动清除。
class PluginSecretsScope : public QObject {
    Q_OBJECT
public:
    explicit PluginSecretsScope(PluginContext* ctx, QObject* parent = nullptr)
        : QObject(parent), m_context(ctx) {}

    Q_INVOKABLE bool set(const QString& name, const QString& value) {
        if (!allowed() || name.isEmpty() || m_context->isDisposed()) return false;
        return itsl3::PluginSecretsStore(m_context->pluginSecretsFile()).set(name, value);
    }

    Q_INVOKABLE QString get(const QString& name) {
        if (!allowed() || name.isEmpty() || m_context->isDisposed()) return {};
        QString out;
        itsl3::PluginSecretsStore(m_context->pluginSecretsFile()).get(name, &out);
        return out;
    }

    Q_INVOKABLE bool remove(const QString& name) {
        if (!allowed() || name.isEmpty() || m_context->isDisposed()) return false;
        return itsl3::PluginSecretsStore(m_context->pluginSecretsFile()).remove(name);
    }

    Q_INVOKABLE bool has(const QString& name) {
        if (!allowed() || name.isEmpty() || m_context->isDisposed()) return false;
        return itsl3::PluginSecretsStore(m_context->pluginSecretsFile()).get(name, nullptr);
    }

private:
    bool allowed() {
        if (m_context->hasPermission(QStringLiteral("secrets.use"))) return true;
        m_context->reportPermissionDenied(QStringLiteral("secrets.use"));
        return false;
    }

    PluginContext* m_context;
};

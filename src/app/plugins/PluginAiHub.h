#pragma once

#include "PluginInstanceScopes.h"

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <vector>

class PluginContext;

/// 宿主级 AI 协调中心（由 PluginManager 持有）：
/// - 全局一键关闭 AI 总开关（ai/enabled）与敏感工具确认开关（ai/confirmSensitive）
/// - 敏感操作确认弹窗的排队与用户决策回传（插件停用时自动拒绝其待确认请求）
/// - 跨插件共享的接口格式适配器注册表（OpenAI 默认格式不完全兼容时由插件/用户接管序列化与解析）
class PluginAiHub : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool confirmSensitive READ confirmSensitive WRITE setConfirmSensitive NOTIFY confirmSensitiveChanged)
    Q_PROPERTY(QVariantMap currentConfirmation READ currentConfirmation NOTIFY currentConfirmationChanged)
    Q_PROPERTY(QVariantList adapterList READ adapterList NOTIFY adapterListChanged)

public:
    explicit PluginAiHub(const PluginHostServices& services,
                         const QString& settingsFilePath = QString(), QObject* parent = nullptr);

    bool enabled() const;
    void setEnabled(bool on);
    bool confirmSensitive() const;
    void setConfirmSensitive(bool on);
    QVariantMap currentConfirmation() const;
    QVariantList adapterList() const;

    const PluginHostServices& services() const { return m_services; }

    Q_INVOKABLE void respondConfirmation(const QString& id, bool approved);

    // 供 PluginAiScope 内部调用（不作为插件 JS API 暴露）
    void requestConfirmation(PluginContext* ctx, const QVariantMap& info, std::function<void(bool)> callback);
    void rejectPendingForContext(PluginContext* ctx);

    bool registerAdapter(PluginContext* owner, const QString& name,
                         const std::shared_ptr<QJSValue>& buildRequest,
                         const std::shared_ptr<QJSValue>& parseResponse);
    bool unregisterAdapter(PluginContext* owner, const QString& name);
    void removeAdaptersFor(PluginContext* owner);
    bool lookupAdapter(const QString& name, QPointer<PluginContext>* owner,
                       std::shared_ptr<QJSValue>* buildRequest,
                       std::shared_ptr<QJSValue>* parseResponse) const;

signals:
    void enabledChanged();
    void confirmSensitiveChanged();
    void currentConfirmationChanged();
    void adapterListChanged();

private:
    struct PendingConfirm {
        QString id;
        QPointer<PluginContext> ctx;
        QVariantMap info;
        std::function<void(bool)> callback;
    };

    QVariant readSetting(const QString& key, const QVariant& fallback) const;
    void writeSetting(const QString& key, const QVariant& value) const;
    void emitPendingCallbacks(const std::vector<PendingConfirm>& removed, bool approved);

    PluginHostServices m_services;
    QString m_settingsFilePath;
    std::vector<PendingConfirm> m_pending;
    struct AdapterEntry {
        QString name;
        QPointer<PluginContext> owner;
        QString pluginId;
        std::shared_ptr<QJSValue> buildRequest;
        std::shared_ptr<QJSValue> parseResponse;
    };
    QList<AdapterEntry> m_adapters;
};

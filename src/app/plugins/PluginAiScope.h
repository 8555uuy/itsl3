#pragma once

#include <QHash>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

#include <memory>

class PluginContext;
class PluginAiHub;
class QNetworkAccessManager;
class QNetworkReply;
struct AiChatSession;

/// 自定义工具异步完成回调桥（Qt 6.4 无 QJSEngine::newFunction，通过 Q_INVOKABLE 暴露给 JS 闭包调用）
class AiToolCallbackBridge : public QObject {
    Q_OBJECT
public:
    explicit AiToolCallbackBridge(QObject* parent = nullptr) : QObject(parent) {}
    void setHandler(std::function<void(const QVariant&)> fn) { m_fn = std::move(fn); }
    Q_INVOKABLE void complete(const QVariant& value) { if (m_fn) m_fn(value); }
private:
    std::function<void(const QVariant&)> m_fn;
};

/// ctx.ai：AI 调用、函数调用（工具流）与接口格式适配器。
/// - 默认使用 OpenAI /chat/completions 格式；格式不完全兼容时可通过 registerAdapter 提供自定义请求/响应转换函数
/// - 支持函数调用循环：内置只读工具（查日志、搜崩溃报告、读受控文件）+ 插件自注册工具
/// - 受全局「AI 总开关」控制；敏感工具执行前弹出全局确认弹窗（用户可关闭该确认）
/// - API Key 支持直接传 apiKey 或由 C++ 侧按 apiKeySecret 从加密密钥库取出注入请求头
class PluginAiScope : public QObject {
    Q_OBJECT
public:
    explicit PluginAiScope(PluginContext* ctx, PluginAiHub* hub = nullptr, QObject* parent = nullptr);
    ~PluginAiScope() override;

    Q_INVOKABLE bool isEnabled() const;
    Q_INVOKABLE void chat(const QJSValue& options, const QJSValue& callback);
    Q_INVOKABLE bool registerTool(const QJSValue& definition);
    Q_INVOKABLE bool unregisterTool(const QString& name);
    Q_INVOKABLE QVariantList listTools() const;

    Q_INVOKABLE bool registerAdapter(const QString& name, const QJSValue& adapter);
    Q_INVOKABLE bool unregisterAdapter(const QString& name);
    Q_INVOKABLE QVariantList listAdapters() const;

private:
    struct ToolEntry {
        QString name;
        QString description;
        QJsonObject parameters;
        bool sensitive = false;
        std::shared_ptr<QJSValue> handler;
    };

    friend struct AiChatSession;

    PluginContext* m_context;
    PluginAiHub* m_hub = nullptr;
    std::unique_ptr<PluginAiHub> m_ownedHub;
    QNetworkAccessManager* m_nam = nullptr;
    QList<ToolEntry> m_tools;
    QHash<int, std::shared_ptr<AiChatSession>> m_sessions;
    int m_nextSessionId = 1;
    QSet<QNetworkReply*> m_replies;
    QJSValue m_doneFactory;

    QVariantList mergedToolDefinitions(bool includeBuiltin) const;
    void startChatRound(int sessionId);
    void handleHttpResponse(int sessionId, int status, const QByteArray& rawBytes, const QString& netError);
    void runNextTool(int sessionId);
    void executeCustomTool(const ToolEntry& entry, const QVariantMap& args, int sessionId, const QString& token);
    void finishToolStep(int sessionId, const QString& token, const QString& resultText);
    void finishSession(int sessionId, const QVariantMap& result);
    void emitProgress(int sessionId, const QVariantMap& event);
};

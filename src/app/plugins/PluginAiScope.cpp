#include "PluginAiScope.h"

#include "PluginAiHub.h"
#include "PluginAiTools.h"
#include "PluginContext.h"
#include "PluginSecrets.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

namespace {

QString variantToToolText(const QVariant& var) {
    if (!var.isValid() || var.isNull()) return QString();
    if (var.metaType().id() == QMetaType::QString) return var.toString();
    if (var.metaType().id() == QMetaType::QVariantMap || var.metaType().id() == QMetaType::QVariantList)
        return QString::fromUtf8(QJsonDocument::fromVariant(var).toJson(QJsonDocument::Compact));
    return var.toString();
}

QString contentFromVariant(const QJSValue& v) {
    if (v.isUndefined() || v.isNull()) return QString();
    if (v.isString()) return v.toString();
    return variantToToolText(v.toVariant());
}

QJsonArray openAiToolSpecs(const QVariantList& defs) {
    QJsonArray out;
    for (const QVariant& v : defs) {
        const QVariantMap m = v.toMap();
        QJsonObject fn{
            {QStringLiteral("name"), m.value(QStringLiteral("name")).toString()},
            {QStringLiteral("description"), m.value(QStringLiteral("description")).toString()},
            {QStringLiteral("parameters"), QJsonObject::fromVariantMap(m.value(QStringLiteral("parameters")).toMap())},
        };
        out.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("function")}, {QStringLiteral("function"), fn}});
    }
    return out;
}

} // namespace

struct AiChatSession {
    int id = 0;
    QJsonArray messages;
    QJsonArray wireTools;
    QVariantMap options;
    QString endpoint;
    QString apiKey;
    QString adapterName;
    QPointer<PluginContext> adapterOwner;
    std::shared_ptr<QJSValue> adapterBuild;
    std::shared_ptr<QJSValue> adapterParse;
    std::shared_ptr<QJSValue> callback;
    std::shared_ptr<QJSValue> onProgress;
    int round = 0;
    int maxRounds = 6;
    int toolCallsMade = 0;
    bool useTools = true;
    QJsonArray pendingToolCalls;
    int pendingToolIndex = 0;
    QString pendingToolToken;
    QString pendingToolCallId;
};

namespace {

QJsonObject buildDefaultBody(const std::shared_ptr<AiChatSession>& s) {
    QJsonObject body{
        {QStringLiteral("model"), s->options.value(QStringLiteral("model")).toString()},
        {QStringLiteral("messages"), s->messages},
    };
    if (s->useTools && !s->wireTools.isEmpty()) {
        body.insert(QStringLiteral("tools"), s->wireTools);
        body.insert(QStringLiteral("tool_choice"), QStringLiteral("auto"));
    }
    if (s->options.contains(QStringLiteral("temperature")))
        body.insert(QStringLiteral("temperature"), s->options.value(QStringLiteral("temperature")).toDouble());
    if (s->options.value(QStringLiteral("maxTokens")).toInt() > 0)
        body.insert(QStringLiteral("max_tokens"), s->options.value(QStringLiteral("maxTokens")).toInt());
    // 部分兼容接口在同时开启 tools 和 response_format 时会报 400，仅在无工具时附加 JSON 模式
    if (s->options.value(QStringLiteral("jsonObject")).toBool() && s->wireTools.isEmpty())
        body.insert(QStringLiteral("response_format"), QJsonObject{{QStringLiteral("type"), QStringLiteral("json_object")}});
    return body;
}

} // namespace

PluginAiScope::PluginAiScope(PluginContext* ctx, PluginAiHub* hub, QObject* parent)
    : QObject(parent), m_context(ctx), m_hub(hub), m_nam(new QNetworkAccessManager(this)) {
    if (!m_hub) {
        m_ownedHub = std::make_unique<PluginAiHub>(ctx->hostServices(), QString(), this);
        m_hub = m_ownedHub.get();
    }
    m_doneFactory = m_context->engine() ? m_context->engine()->evaluate(
        QStringLiteral("(function(b){ return function(v){ b.complete(v); }; })")) : QJSValue();
    m_context->addCppDisposer([this]() {
        // 释放顺序：先断开并中止网络任务，再释放所有 QJSValue 与待确认回调（引擎此时尚未析构）
        m_nam->disconnect(this);
        for (QNetworkReply* reply : m_replies) {
            reply->disconnect();
            reply->abort();
        }
        m_replies.clear();
        m_doneFactory = QJSValue();
        m_sessions.clear();
        m_tools.clear();
        if (m_hub) {
            m_hub->rejectPendingForContext(m_context);
            m_hub->removeAdaptersFor(m_context);
        }
    });
}

PluginAiScope::~PluginAiScope() = default;

bool PluginAiScope::isEnabled() const {
    return m_hub && m_hub->enabled();
}

bool PluginAiScope::registerTool(const QJSValue& definition) {
    if (m_context->isDisposed() || !definition.isObject()) return false;
    const QString name = definition.property(QStringLiteral("name")).toString().trimmed();
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_]{2,64}$")).match(name).hasMatch()) return false;
    if (itsl3::AiBuiltinTools::isBuiltinTool(name)) return false; // 不允许遮蔽宿主内置工具名
    QJSValue exec = definition.property(QStringLiteral("execute"));
    if (!exec.isCallable()) exec = definition.property(QStringLiteral("handler"));
    if (!exec.isCallable()) return false;

    ToolEntry entry;
    entry.name = name;
    entry.description = definition.property(QStringLiteral("description")).toString().left(1000);
    const QVariantMap params = definition.property(QStringLiteral("parameters")).toVariant().toMap();
    entry.parameters = params.isEmpty()
        ? QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("properties"), QJsonObject{}}}
        : QJsonObject::fromVariantMap(params);
    entry.sensitive = definition.property(QStringLiteral("sensitive")).toBool();
    entry.handler = std::make_shared<QJSValue>(exec);

    for (int i = m_tools.size() - 1; i >= 0; --i)
        if (m_tools.at(i).name == name) m_tools.removeAt(i);
    m_tools.append(entry);
    return true;
}

bool PluginAiScope::unregisterTool(const QString& name) {
    for (int i = m_tools.size() - 1; i >= 0; --i) {
        if (m_tools.at(i).name == name) {
            m_tools.removeAt(i);
            return true;
        }
    }
    return false;
}

QVariantList PluginAiScope::listTools() const {
    QVariantList out;
    for (const QVariant& v : itsl3::AiBuiltinTools::definitions()) {
        QVariantMap m = v.toMap();
        m.insert(QStringLiteral("builtin"), true);
        out.append(m);
    }
    for (const ToolEntry& t : m_tools) {
        out.append(QVariantMap{
            {QStringLiteral("name"), t.name},
            {QStringLiteral("description"), t.description},
            {QStringLiteral("parameters"), t.parameters.toVariantMap()},
            {QStringLiteral("sensitive"), t.sensitive},
            {QStringLiteral("builtin"), false},
        });
    }
    return out;
}

QVariantList PluginAiScope::mergedToolDefinitions(bool includeBuiltin) const {
    QVariantList defs = includeBuiltin ? itsl3::AiBuiltinTools::definitions() : QVariantList();
    for (const ToolEntry& t : m_tools) {
        defs.append(QVariantMap{
            {QStringLiteral("name"), t.name},
            {QStringLiteral("description"), t.description},
            {QStringLiteral("parameters"), t.parameters.toVariantMap()},
        });
    }
    return defs;
}

bool PluginAiScope::registerAdapter(const QString& name, const QJSValue& adapter) {
    if (m_context->isDisposed() || !adapter.isObject() || !m_hub) return false;
    QJSValue buildFn = adapter.property(QStringLiteral("buildRequest"));
    QJSValue parseFn = adapter.property(QStringLiteral("parseResponse"));
    std::shared_ptr<QJSValue> buildPtr = buildFn.isCallable() ? std::make_shared<QJSValue>(buildFn) : nullptr;
    std::shared_ptr<QJSValue> parsePtr = parseFn.isCallable() ? std::make_shared<QJSValue>(parseFn) : nullptr;
    return m_hub->registerAdapter(m_context, name.trimmed(), buildPtr, parsePtr);
}

bool PluginAiScope::unregisterAdapter(const QString& name) {
    return m_hub && m_hub->unregisterAdapter(m_context, name);
}

QVariantList PluginAiScope::listAdapters() const {
    return m_hub ? m_hub->adapterList() : QVariantList();
}

void PluginAiScope::chat(const QJSValue& options, const QJSValue& callback) {
    std::shared_ptr<QJSValue> cb = callback.isCallable() ? std::make_shared<QJSValue>(callback) : nullptr;
    const QPointer<PluginContext> ctx(m_context);
    auto deliverOnce = [ctx, cb](const QVariantMap& res) {
        if (ctx && cb) ctx->invokeCallback(cb, {res});
    };

    if (m_context->isDisposed()) {
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("插件上下文已释放")}});
        return;
    }
    if (!isEnabled()) {
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("disabled"), true}, {QStringLiteral("error"), QStringLiteral("AI 已被全局总开关关闭（可在「设置 → AI 能力」中重新开启）")}});
        return;
    }
    if (!m_context->hasPermission(QStringLiteral("ai.request")) || !m_context->hasPermission(QStringLiteral("network.http"))) {
        if (!m_context->hasPermission(QStringLiteral("ai.request")))
            m_context->reportPermissionDenied(QStringLiteral("ai.request"));
        if (!m_context->hasPermission(QStringLiteral("network.http")))
            m_context->reportPermissionDenied(QStringLiteral("network.http"));
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 ai.request 或 network.http 权限")}});
        return;
    }
    if (!options.isObject()) {
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("chat(options, callback) 的 options 必须是对象")}});
        return;
    }

    QString baseUrl = options.property(QStringLiteral("baseUrl")).toString().trimmed();
    if (baseUrl.isEmpty()) baseUrl = QStringLiteral("https://api.deepseek.com/v1");
    while (baseUrl.endsWith(QLatin1Char('/'))) baseUrl.chop(1);
    QString endpoint = baseUrl;
    if (!endpoint.endsWith(QStringLiteral("/chat/completions"), Qt::CaseInsensitive))
        endpoint += QStringLiteral("/chat/completions");
    const QUrl url(endpoint);
    if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http")) || url.host().isEmpty()) {
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("baseUrl 不合法（仅支持 http/https）：") + baseUrl}});
        return;
    }

    QString model = options.property(QStringLiteral("model")).toString().trimmed();
    if (model.isEmpty()) model = QStringLiteral("deepseek-chat");

    QJsonArray messages;
    const QJSValue msgsVal = options.property(QStringLiteral("messages"));
    if (msgsVal.isArray()) {
        const int len = qMin(msgsVal.property(QStringLiteral("length")).toInt(), 400);
        for (int i = 0; i < len; ++i) {
            const QJSValue m = msgsVal.property(i);
            if (m.isObject()) messages.append(QJsonObject::fromVariantMap(m.toVariant().toMap()));
        }
    } else {
        const QString prompt = options.property(QStringLiteral("prompt")).toString();
        if (!prompt.isEmpty())
            messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), prompt}});
    }
    const QString systemPrompt = options.property(QStringLiteral("systemPrompt")).toString();
    if (!systemPrompt.isEmpty())
        messages.prepend(QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), systemPrompt}});
    if (model.isEmpty() || messages.isEmpty()) {
        deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("model 与 messages（或 prompt）不能为空")}});
        return;
    }

    QString apiKey = options.property(QStringLiteral("apiKey")).toString();
    const QString secretName = options.property(QStringLiteral("apiKeySecret")).toString().trimmed();
    if (apiKey.isEmpty() && !secretName.isEmpty()) {
        if (!m_context->hasPermission(QStringLiteral("secrets.use"))) {
            m_context->reportPermissionDenied(QStringLiteral("secrets.use"));
            deliverOnce({{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("从密钥库读取 API Key 需要 secrets.use 权限")}});
            return;
        }
        itsl3::PluginSecretsStore(m_context->pluginSecretsFile()).get(secretName, &apiKey);
    }

    auto s = std::make_shared<AiChatSession>();
    s->id = m_nextSessionId++;
    s->endpoint = endpoint;
    s->apiKey = apiKey;
    s->messages = messages;
    s->options = options.toVariant().toMap();
    s->options.insert(QStringLiteral("model"), model);
    s->options.insert(QStringLiteral("timeoutMs"), qBound(5000, options.property(QStringLiteral("timeoutMs")).toInt() > 0
        ? options.property(QStringLiteral("timeoutMs")).toInt() : 120000, 300000));

    s->useTools = !options.property(QStringLiteral("useTools")).isBool() || options.property(QStringLiteral("useTools")).toBool();
    const bool includeBuiltin = !options.property(QStringLiteral("builtinTools")).isBool() || options.property(QStringLiteral("builtinTools")).toBool();
    if (s->useTools) s->wireTools = openAiToolSpecs(mergedToolDefinitions(includeBuiltin));
    s->maxRounds = qBound(1, options.property(QStringLiteral("maxToolRounds")).toInt() > 0
        ? options.property(QStringLiteral("maxToolRounds")).toInt() : 6, 12);

    s->callback = cb;
    const QJSValue progFn = options.property(QStringLiteral("onProgress"));
    if (progFn.isCallable()) s->onProgress = std::make_shared<QJSValue>(progFn);

    const QString adapterName = options.property(QStringLiteral("adapter")).toString().trimmed();
    if (!adapterName.isEmpty()) {
        QPointer<PluginContext> adapterOwner;
        if (m_hub && m_hub->lookupAdapter(adapterName, &adapterOwner, &s->adapterBuild, &s->adapterParse)) {
            s->adapterName = adapterName;
            s->adapterOwner = adapterOwner;
        } else {
            // 适配器不存在时不直接报错：回退默认 OpenAI 格式并在结果中附带 warning
            s->options.insert(QStringLiteral("adapterWarning"),
                              QStringLiteral("适配器 %1 未注册或不属于运行中的插件，已回退 OpenAI 默认格式").arg(adapterName));
        }
    }

    const int sessionId = s->id;
    m_sessions.insert(sessionId, s);
    startChatRound(sessionId);
}

void PluginAiScope::startChatRound(int sessionId) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end() || !m_context->engine() || m_context->isDisposed() || !isEnabled()) return;
    const std::shared_ptr<AiChatSession> s = it.value();
    if (m_context->isDisposed()) return;

    QJsonObject body = buildDefaultBody(s);
    QString urlString = s->endpoint;
    QVariantMap extraHeaders;

    if (s->adapterBuild && s->adapterOwner && !s->adapterOwner->isDisposed() && s->adapterOwner->engine()) {
        QVariantMap reqInfo{
            {QStringLiteral("url"), urlString},
            {QStringLiteral("body"), QJsonDocument(body).toVariant().toMap()},
            {QStringLiteral("model"), s->options.value(QStringLiteral("model")).toString()},
            {QStringLiteral("round"), s->round},
        };
        bool ok = false;
        QJSValue reqArgs = s->adapterOwner->engine()->toScriptValue(reqInfo);
        QJSValue out = s->adapterOwner->callJsFunction(*s->adapterBuild, QJSValueList{reqArgs},
                                                       QStringLiteral("ai.adapter.buildRequest"), 2000, &ok);
        if (ok && out.isObject()) {
            const QVariantMap m = out.toVariant().toMap();
            if (m.contains(QStringLiteral("body")) || m.contains(QStringLiteral("url")) || m.contains(QStringLiteral("headers"))) {
                if (m.value(QStringLiteral("body")).isValid()) body = QJsonObject::fromVariantMap(m.value(QStringLiteral("body")).toMap());
                if (!m.value(QStringLiteral("url")).toString().trimmed().isEmpty()) urlString = m.value(QStringLiteral("url")).toString().trimmed();
                extraHeaders = m.value(QStringLiteral("headers")).toMap();
            } else {
                body = QJsonObject::fromVariantMap(m);
            }
        }
    }

    const QUrl url(urlString);
    if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
        finishSession(sessionId, {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("适配器返回了不合法的请求 URL：") + urlString.left(200)}});
        return;
    }

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(s->options.value(QStringLiteral("timeoutMs"), 120000).toInt());
    req.setRawHeader("User-Agent", "itsl3-plugin-ai/1.0.2");
    if (!s->apiKey.isEmpty()) req.setRawHeader("Authorization", ("Bearer " + s->apiKey).toUtf8());
    for (auto itH = extraHeaders.constBegin(); itH != extraHeaders.constEnd(); ++itH) {
        if (itH.key().compare(QStringLiteral("Authorization"), Qt::CaseInsensitive) == 0 && s->apiKey.isEmpty()) {
            req.setRawHeader("Authorization", itH.value().toByteArray());
        } else if (itH.key().compare(QStringLiteral("Content-Type"), Qt::CaseInsensitive) != 0) {
            req.setRawHeader(itH.key().toUtf8(), itH.value().toByteArray());
        }
    }

    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_replies.insert(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, sessionId]() {
        m_replies.remove(reply);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray rawBytes = reply->read(8 * 1024 * 1024);
        const QString netErr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        handleHttpResponse(sessionId, status, rawBytes, netErr);
    });
}

void PluginAiScope::handleHttpResponse(int sessionId, int status, const QByteArray& rawBytes, const QString& netError) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end() || m_context->isDisposed()) return;
    const std::shared_ptr<AiChatSession> s = it.value();
    const QString rawText = QString::fromUtf8(rawBytes);

    if (status < 200 || status >= 300 || !netError.isEmpty()) {
        QString detail = netError;
        const QJsonObject root = QJsonDocument::fromJson(rawBytes).object();
        const QString apiMsg = root.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
        if (!apiMsg.isEmpty()) detail = apiMsg;
        if (detail.isEmpty()) detail = QStringLiteral("HTTP %1").arg(status);
        QVariantMap res{
            {QStringLiteral("ok"), false},
            {QStringLiteral("status"), status},
            {QStringLiteral("error"), detail.left(600)},
            {QStringLiteral("rawBody"), rawText.left(4000)},
        };
        if (s->options.contains(QStringLiteral("adapterWarning"))) res.insert(QStringLiteral("warning"), s->options.value(QStringLiteral("adapterWarning")));
        finishSession(sessionId, res);
        return;
    }

    QString content;
    QJsonArray toolCalls;
    QJsonObject assistantMsg;
    bool parsedByAdapter = false;

    if (s->adapterParse && s->adapterOwner && !s->adapterOwner->isDisposed() && s->adapterOwner->engine()) {
        bool ok = false;
        QJSValue out = s->adapterOwner->callJsFunction(
            *s->adapterParse,
            QJSValueList{QJSValue(rawText), QJSValue(status)},
            QStringLiteral("ai.adapter.parseResponse"), 2000, &ok);
        if (ok && !out.isUndefined() && !out.isNull()) {
            parsedByAdapter = true;
            if (out.isString()) {
                content = out.toString();
            } else if (out.isObject()) {
                content = out.property(QStringLiteral("content")).toString();
                if (content == QLatin1String("undefined")) content.clear();
                const QJSValue tcVal = out.property(QStringLiteral("toolCalls"));
                const int tcLen = tcVal.isArray() ? qMin(tcVal.property(QStringLiteral("length")).toInt(), 64) : 0;
                for (int i = 0; i < tcLen; ++i) {
                    const QVariantMap tm = tcVal.property(i).toVariant().toMap();
                    const QString id = tm.value(QStringLiteral("id"), QStringLiteral("call_%1_%2").arg(s->round).arg(i)).toString();
                    const QString name = tm.value(QStringLiteral("name"), tm.value(QStringLiteral("tool")).toString()).toString();
                    const QString args = tm.value(QStringLiteral("arguments")).isValid()
                        ? tm.value(QStringLiteral("arguments")).toString() : QStringLiteral("{}");
                    if (name.isEmpty()) continue;
                    toolCalls.append(QJsonObject{
                        {QStringLiteral("id"), id},
                        {QStringLiteral("type"), QStringLiteral("function")},
                        {QStringLiteral("function"), QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), args}}},
                    });
                }
                if (out.property(QStringLiteral("assistantMessage")).isObject())
                    assistantMsg = QJsonObject::fromVariantMap(out.property(QStringLiteral("assistantMessage")).toVariant().toMap());
            }
        }
    }

    if (!parsedByAdapter) {
        const QJsonObject root = QJsonDocument::fromJson(rawBytes).object();
        const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
        if (!choices.isEmpty()) {
            assistantMsg = choices.first().toObject().value(QStringLiteral("message")).toObject();
            const QJsonValue cv = assistantMsg.value(QStringLiteral("content"));
            if (cv.isString()) content = cv.toString();
            else if (cv.isArray()) {
                for (const QJsonValue& part : cv.toArray())
                    if (part.isObject()) content += part.toObject().value(QStringLiteral("text")).toString();
            }
            toolCalls = assistantMsg.value(QStringLiteral("tool_calls")).toArray();
        }
    }

    if (s->useTools && !toolCalls.isEmpty() && s->round < s->maxRounds) {
        if (assistantMsg.isEmpty()) {
            assistantMsg = QJsonObject{
                {QStringLiteral("role"), QStringLiteral("assistant")},
                {QStringLiteral("content"), content.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(content)},
            };
        }
        if (!assistantMsg.contains(QStringLiteral("tool_calls")))
            assistantMsg.insert(QStringLiteral("tool_calls"), toolCalls);
        s->messages.append(assistantMsg);
        if (toolCalls.size() > 32) {
            QJsonArray capped;
            for (int i = 0; i < 32; ++i) capped.append(toolCalls.at(i));
            toolCalls = capped;
        }
        emitProgress(sessionId, {{QStringLiteral("type"), QStringLiteral("round")}, {QStringLiteral("round"), s->round + 1}, {QStringLiteral("toolCount"), toolCalls.size()}});
        s->pendingToolCalls = toolCalls;
        s->pendingToolIndex = 0;
        runNextTool(sessionId);
        return;
    }

    QVariantMap res{
        {QStringLiteral("ok"), !content.isEmpty()},
        {QStringLiteral("status"), status},
        {QStringLiteral("content"), content},
        {QStringLiteral("rounds"), s->round + 1},
        {QStringLiteral("toolCallsMade"), s->toolCallsMade},
    };
    if (!s->adapterName.isEmpty()) res.insert(QStringLiteral("adapterUsed"), s->adapterName);
    if (s->options.contains(QStringLiteral("adapterWarning"))) res.insert(QStringLiteral("warning"), s->options.value(QStringLiteral("adapterWarning")));
    if (content.isEmpty()) {
        res.insert(QStringLiteral("error"), QStringLiteral("AI 接口未返回可解析的文本内容（若是自定义接口格式，可通过 ctx.ai.registerAdapter 编写 parseResponse）"));
        res.insert(QStringLiteral("rawBody"), rawText.left(4000));
    }
    finishSession(sessionId, res);
}

void PluginAiScope::runNextTool(int sessionId) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end() || m_context->isDisposed()) return;
    const std::shared_ptr<AiChatSession> s = it.value();

    if (s->pendingToolIndex >= s->pendingToolCalls.size()) {
        s->pendingToolCalls = QJsonArray();
        s->pendingToolIndex = 0;
        ++s->round;
        startChatRound(sessionId);
        return;
    }

    const QJsonObject tc = s->pendingToolCalls.at(s->pendingToolIndex).toObject();
    const QString tcId = tc.value(QStringLiteral("id")).toString();
    const QJsonObject fnObj = tc.value(QStringLiteral("function")).toObject();
    const QString toolName = fnObj.value(QStringLiteral("name")).toString();
    const QString rawArgs = fnObj.value(QStringLiteral("arguments")).toString();
    QVariantMap argsMap = QJsonDocument::fromJson(rawArgs.toUtf8()).object().toVariantMap();
    if (argsMap.isEmpty() && !rawArgs.trimmed().isEmpty() && rawArgs.trimmed() != QLatin1String("{}"))
        argsMap.insert(QStringLiteral("input"), rawArgs.left(8192));

    const QString token = QStringLiteral("%1:%2:%3").arg(sessionId).arg(s->round).arg(s->pendingToolIndex);
    s->pendingToolToken = token;
    s->pendingToolCallId = tcId;

    emitProgress(sessionId, {{QStringLiteral("type"), QStringLiteral("tool_call")}, {QStringLiteral("name"), toolName}, {QStringLiteral("arguments"), argsMap}});

    if (itsl3::AiBuiltinTools::isBuiltinTool(toolName)) {
        const QVariantMap out = itsl3::AiBuiltinTools::execute(toolName, argsMap, m_hub->services());
        finishToolStep(sessionId, token, QString::fromUtf8(QJsonDocument::fromVariant(out).toJson(QJsonDocument::Compact)));
        return;
    }

    ToolEntry entry;
    bool found = false;
    for (const ToolEntry& item : m_tools) {
        if (item.name == toolName) { entry = item; found = true; break; }
    }
    if (!found) {
        finishToolStep(sessionId, token, QStringLiteral("{\"error\":\"工具未注册或已随插件卸载\"}"));
        return;
    }

    if (entry.sensitive && m_hub) {
        const QVariantMap confirmInfo{
            {QStringLiteral("pluginId"), m_context->pluginId()},
            {QStringLiteral("toolName"), toolName},
            {QStringLiteral("title"), QStringLiteral("AI 请求调用敏感工具：") + toolName},
            {QStringLiteral("detail"), QStringLiteral("插件 %1 的 AI 工具正在请求执行敏感操作，参数如下：\n").arg(m_context->pluginId())
                                     + QString::fromUtf8(QJsonDocument::fromVariant(argsMap).toJson(QJsonDocument::Indented)).left(2000)},
        };
        const QPointer<PluginAiScope> self(this);
        const QPointer<PluginContext> ctxGuard(m_context);
        m_hub->requestConfirmation(m_context, confirmInfo,
            [self, ctxGuard, sessionId, token, toolName, argsMap](bool approved) {
                if (!self || !ctxGuard || ctxGuard->isDisposed()) return;
                if (!approved) {
                    self->finishToolStep(sessionId, token, QStringLiteral("{\"error\":\"用户拒绝了本次敏感操作\"}"));
                    return;
                }
                ToolEntry current;
                bool exists = false;
                for (const ToolEntry& t : self->m_tools) {
                    if (t.name == toolName) { current = t; exists = true; break; }
                }
                if (!exists) {
                    self->finishToolStep(sessionId, token, QStringLiteral("{\"error\":\"工具已注销\"}"));
                    return;
                }
                self->executeCustomTool(current, argsMap, sessionId, token);
            });
        return;
    }

    executeCustomTool(entry, argsMap, sessionId, token);
}

void PluginAiScope::executeCustomTool(const ToolEntry& entry, const QVariantMap& args, int sessionId, const QString& token) {
    // 回调桥由 scope 持有并在插件停用时随 Qt 对象树销毁；lambda 只捕获 QPointer/字符串，不含任何 QJSValue
    auto doneState = std::make_shared<bool>(false);
    auto* bridge = new AiToolCallbackBridge(this);
    const QPointer<PluginAiScope> self(this);
    bridge->setHandler([self, sessionId, token, doneState](const QVariant& value) {
        if (*doneState || !self || !self->m_context || self->m_context->isDisposed()) return;
        *doneState = true;
        self->finishToolStep(sessionId, token, variantToToolText(value));
    });
    connect(bridge, &QObject::destroyed, this, [doneState]() { *doneState = true; });

    QJSValue doneFn;
    if (m_doneFactory.isCallable()) {
        const QJSValue bridgeObj = m_context->engine()->newQObject(bridge);
        doneFn = m_doneFactory.call(QJSValueList{bridgeObj});
    }

    bool ok = false;
    QJSValue argsJs = m_context->engine()->toScriptValue(args);
    QJSValue ret = doneFn.isCallable()
        ? m_context->callJsFunction(*entry.handler, QJSValueList{argsJs, doneFn},
                                    QStringLiteral("ai.tool.execute"), 15000, &ok)
        : QJSValue();
    if (!doneFn.isCallable()) ok = false;
    bridge->deleteLater();

    if (!*doneState) {
        *doneState = true;
        if (!ok || ret.isError()) {
            const QString msg = ret.isError() ? ret.toString() : QStringLiteral("异常或超时");
            finishToolStep(sessionId, token, QString::fromUtf8(QJsonDocument::fromVariant(
                QVariantMap{{QStringLiteral("error"), QStringLiteral("工具执行失败：") + msg.left(200)}}).toJson(QJsonDocument::Compact)));
        } else if (!ret.isUndefined()) {
            finishToolStep(sessionId, token, contentFromVariant(ret));
        }
    }
}

void PluginAiScope::finishToolStep(int sessionId, const QString& token, const QString& resultText) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end() || m_context->isDisposed()) return;
    const std::shared_ptr<AiChatSession> s = it.value();
    if (s->pendingToolToken != token || token.isEmpty()) return;
    const QString callId = s->pendingToolCallId;
    s->pendingToolToken.clear();
    ++s->toolCallsMade;
    s->messages.append(QJsonObject{
        {QStringLiteral("role"), QStringLiteral("tool")},
        {QStringLiteral("tool_call_id"), callId},
        {QStringLiteral("content"), resultText.left(32768)},
    });
    ++s->pendingToolIndex;
    emitProgress(sessionId, {{QStringLiteral("type"), QStringLiteral("tool_result")}});
    runNextTool(sessionId);
}

void PluginAiScope::finishSession(int sessionId, const QVariantMap& result) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end()) return;
    const std::shared_ptr<AiChatSession> s = it.value();
    m_sessions.erase(it);
    if (!m_context->isDisposed() && s->callback) m_context->invokeCallback(s->callback, {result});
}

void PluginAiScope::emitProgress(int sessionId, const QVariantMap& event) {
    auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end() || m_context->isDisposed() || !it.value()->onProgress) return;
    m_context->invokeCallback(it.value()->onProgress, {event});
}

#include "PluginServerScope.h"

#include "PluginContext.h"
#include "PluginHttpServer.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

void PluginServerResponder::reply(const QVariant& resp) {
    auto cb = std::move(m_cb);
    m_cb = nullptr; // 只生效一次，重复调用安全忽略
    if (!cb) return;
    QVariantMap map = resp.toMap();
    if (map.isEmpty() && resp.metaType().id() == QMetaType::QString)
        map.insert(QStringLiteral("body"), resp.toString());
    cb(map);
}

namespace {

QVariantMap okServerMap(const QVariantMap& extra) {
    QVariantMap m{{QStringLiteral("ok"), true}};
    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it) m.insert(it.key(), it.value());
    return m;
}

QVariantMap errServerMap(const QString& msg) {
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), msg.left(400)}};
}

} // namespace

PluginServerScope::PluginServerScope(PluginContext* ctx, QObject* parent)
    : QObject(parent), m_context(ctx) {
    if (m_context->engine()) {
        m_respondFactory = m_context->engine()->evaluate(
            QStringLiteral("(function(t){ return function(r){ t.reply(r || {}); }; })"));
    }
    m_context->addCppDisposer([this]() {
        m_servers.clear(); // 先释放回调 shared_ptr<QJSValue>，再销毁引擎
        m_respondFactory = QJSValue();
        const QList<PluginHttpServer*> all = findChildren<PluginHttpServer*>();
        for (PluginHttpServer* s : all) {
            s->stop();
            s->deleteLater();
        }
    });
}

PluginServerScope::~PluginServerScope() = default;

bool PluginServerScope::requirePermission() {
    if (m_context->isDisposed()) return false;
    if (!m_context->hasPermission(QStringLiteral("network.listen"))) {
        m_context->reportPermissionDenied(QStringLiteral("network.listen"));
        return false;
    }
    return true;
}

PluginServerScope::ServerEntry* PluginServerScope::find(const QString& id) {
    auto it = m_servers.find(id);
    return it != m_servers.end() ? &it.value() : nullptr;
}

const PluginServerScope::ServerEntry* PluginServerScope::find(const QString& id) const {
    auto it = m_servers.constFind(id);
    return it != m_servers.constEnd() ? &it.value() : nullptr;
}

QVariantMap PluginServerScope::infoMap(const ServerEntry& e) const {
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("id"), e.id},
        {QStringLiteral("host"), e.host},
        {QStringLiteral("port"), static_cast<int>(e.port)},
        {QStringLiteral("url"), e.url},
        {QStringLiteral("authUrl"), e.authUrl},
        {QStringLiteral("token"), e.token},
        {QStringLiteral("authRequired"), e.authRequired},
        {QStringLiteral("lan"), e.lan},
        {QStringLiteral("listening"), e.server && e.server->isListening()},
        {QStringLiteral("clients"), e.server ? static_cast<int>(e.server->clients().size()) : 0},
    };
}

QVariantMap PluginServerScope::listen(const QJSValue& options) {
    if (!requirePermission()) return errServerMap(QStringLiteral("缺少 network.listen 权限（启动本地网站服务）"));
    if (!options.isObject()) return errServerMap(QStringLiteral("listen(options) 需要配置对象"));

    ServerEntry entry;
    const QJSValue idVal = options.property(QStringLiteral("id"));
    entry.id = idVal.isString() ? idVal.toString().trimmed() : QString();
    if (entry.id.isEmpty()) entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    if (!QRegularExpression(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$")).match(entry.id).hasMatch())
        return errServerMap(QStringLiteral("服务 id 只能包含 1~64 位字母、数字、点、下划线或短横线"));

    entry.lan = options.property(QStringLiteral("lan")).toBool();
    const QJSValue hostVal = options.property(QStringLiteral("host"));
    entry.host = hostVal.isString() ? hostVal.toString().trimmed()
                                    : (entry.lan ? QStringLiteral("0.0.0.0") : QStringLiteral("127.0.0.1"));
    if (entry.host.isEmpty() || entry.host.contains(QChar('\0')))
        return errServerMap(QStringLiteral("host 不合法"));
    entry.lan = entry.lan || entry.host == QLatin1String("0.0.0.0") || entry.host == QLatin1String("::");

    PluginHttpServer::Options opts;
    opts.host = entry.host;
    opts.port = options.property(QStringLiteral("port")).toInt();
    opts.authRequired = options.property(QStringLiteral("auth")).isBool()
                        ? options.property(QStringLiteral("auth")).toBool() : true;
    const QJSValue tokenVal = options.property(QStringLiteral("authToken"));
    entry.token = tokenVal.isString() ? tokenVal.toString().trimmed() : QString();
    if (entry.token.isEmpty()) {
        entry.token = QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'))
                      + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8).remove(QLatin1Char('-'));
    }
    if (entry.token.size() < 16) opts.authRequired = false;
    opts.authToken = entry.token;
    opts.spaFallback = options.property(QStringLiteral("spaFallback")).toBool();
    opts.cors = options.property(QStringLiteral("cors")).toBool();
    opts.maxBodyMb = options.property(QStringLiteral("maxBodyMb")).isNumber()
                     ? options.property(QStringLiteral("maxBodyMb")).toInt() : 32;

    const QJSValue staticDirVal = options.property(QStringLiteral("staticDir"));
    if (staticDirVal.isString() && !staticDirVal.toString().trimmed().isEmpty()) {
        QString pathErr;
        const QString resolved = m_context->resolveReadablePath(staticDirVal.toString(), &pathErr);
        if (resolved.isEmpty() || !QFileInfo::exists(resolved) || !QFileInfo(resolved).isDir())
            return errServerMap(QStringLiteral("staticDir 目录不可访问（超出白名单或不存在，若需任意目录请授予 files.fullAccess）：") + pathErr);
        opts.staticDir = QDir(resolved).absolutePath();
    }

    const QJSValue onReqVal = options.property(QStringLiteral("onRequest"));
    if (onReqVal.isCallable()) entry.onRequest = std::make_shared<QJSValue>(onReqVal);
    const QJSValue onWsVal = options.property(QStringLiteral("onWebSocket"));
    const QJSValue wsFn = onWsVal.isCallable() ? onWsVal : options.property(QStringLiteral("onWs"));
    if (wsFn.isCallable()) entry.onWs = std::make_shared<QJSValue>(wsFn);
    opts.websocketEnabled = true;
    entry.authRequired = opts.authRequired;

    auto* http = new PluginHttpServer(this);
    QString err;
    if (!http->listen(opts, &err)) {
        http->deleteLater();
        return errServerMap(err);
    }
    entry.server = http;
    entry.port = http->serverPort();
    const QString localHost = (entry.host == QLatin1String("0.0.0.0") || entry.host == QLatin1String("::"))
                              ? QStringLiteral("127.0.0.1") : entry.host;
    entry.url = QStringLiteral("http://%1:%2/").arg(localHost).arg(entry.port);
    entry.authUrl = entry.authRequired
        ? entry.url + QStringLiteral("?token=") + entry.token : entry.url;

    const QString serverId = entry.id;
    // 先建立强回调闭包再覆盖同 id 旧服务，确保回调不引用栈上临时对象
    http->onRequestHandler = [this, serverId](const QVariantMap& req, std::function<void(const QVariantMap&)> respond) {
        ServerEntry* e = find(serverId);
        if (!e || !m_context || m_context->isDisposed()) { respond(errServerMap(QStringLiteral("服务已停止"))); return; }
        auto fn = e->onRequest;
        if (!fn || !fn->isCallable()) { respond(QVariantMap()); return; }

        // 异步响应桥：respond 调用后立即销毁，并由超时保护兜底回收对象
        const QString reqToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto* responder = new PluginServerResponder([this, serverId, respond](const QVariantMap& r) {
            respond(r);
        }, this);
        QTimer::singleShot(25000, responder, [responder]() { responder->deleteLater(); });

        QJSValue respondFn = m_respondFactory.isCallable()
            ? m_respondFactory.call(QJSValueList{m_context->engine()->newQObject(responder)})
            : QJSValue();

        QJSValue reqJs = m_context->engine()->toScriptValue(req);
        bool ok = false;
        QJSValue ret = m_context->callJsFunction(*fn, QJSValueList{reqJs, respondFn},
                                                 QStringLiteral("server.onRequest"), PluginContext::kCallbackBudgetMs, &ok);
        if (!ok || ret.isError()) {
            respond(QVariantMap{{QStringLiteral("status"), 500},
                                {QStringLiteral("json"), QVariantMap{{QStringLiteral("error"), QStringLiteral("插件路由处理异常或超时")}}}});
            responder->deleteLater();
            return;
        }

        if (ret.isObject()) {
            const QJSValue thenFn = ret.property(QStringLiteral("then"));
            if (thenFn.isCallable()) {
                // Promise 返回：then 回调复用 respondFn，响应完成后由服务端响应或空返回兜底
                QJSValue errFn = m_context->engine()->evaluate(
                    QStringLiteral("(function(){ return function(){ return {}; }; })()"));
                QJSValueList promiseArgs{respondFn, errFn};
                thenFn.callWithInstance(ret, promiseArgs);
                return;
            }
            if (ret.property(QStringLiteral("passthrough")).toBool()) { responder->deleteLater(); respond(QVariantMap()); return; }
            responder->deleteLater();
            respond(ret.toVariant().toMap());
            return;
        }

        if (respondFn.isCallable()) {
            const int expectedArgs = fn->property(QStringLiteral("length")).toInt();
            if (expectedArgs < 2) { responder->deleteLater(); respond(QVariantMap()); } // 未同步返回且未声明 respond 参数：走静态兜底
            // expectedArgs >= 2 时由插件稍后调用 respond(...) 完成响应（20 秒超时保护）
        } else {
            responder->deleteLater();
            respond(errServerMap(QStringLiteral("无法创建响应回调")));
        }
    };

    http->onWsEventHandler = [this, serverId](const QVariantMap& ev) {
        ServerEntry* e = find(serverId);
        if (!e || !e->onWs || m_context->isDisposed()) return;
        m_context->invokeCallback(e->onWs, {ev});
    };

    m_servers.insert(entry.id, entry);
    m_context->addCppDisposer([this, serverId]() { stop(serverId); });
    return infoMap(entry);
}

bool PluginServerScope::onRequest(const QString& serverId, const QJSValue& callback) {
    ServerEntry* e = find(serverId);
    if (!e || !callback.isCallable()) return false;
    e->onRequest = std::make_shared<QJSValue>(callback);
    return true;
}

bool PluginServerScope::onWebSocket(const QString& serverId, const QJSValue& callback) {
    ServerEntry* e = find(serverId);
    if (!e || !callback.isCallable()) return false;
    e->onWs = std::make_shared<QJSValue>(callback);
    return true;
}

bool PluginServerScope::send(const QString& serverId, const QString& clientId, const QString& text) {
    ServerEntry* e = find(serverId);
    return e && e->server && e->server->sendWs(clientId, text.toUtf8(), false);
}

bool PluginServerScope::sendBinary(const QString& serverId, const QString& clientId, const QString& base64) {
    ServerEntry* e = find(serverId);
    return e && e->server && e->server->sendWs(clientId, QByteArray::fromBase64(base64.toLatin1()), true);
}

int PluginServerScope::broadcast(const QString& serverId, const QString& text, const QString& excludeClientId) {
    ServerEntry* e = find(serverId);
    return e && e->server ? e->server->broadcastWs(text.toUtf8(), false, excludeClientId) : 0;
}

bool PluginServerScope::closeClient(const QString& serverId, const QString& clientId) {
    ServerEntry* e = find(serverId);
    return e && e->server && e->server->closeWs(clientId, 1000, QStringLiteral("closed by plugin"));
}

QVariantList PluginServerScope::clients(const QString& serverId) const {
    const ServerEntry* e = find(serverId);
    return e && e->server ? e->server->clients() : QVariantList();
}

bool PluginServerScope::stop(const QString& serverId) {
    auto it = m_servers.find(serverId);
    if (it == m_servers.end()) return false;
    ServerEntry entry = it.value(); // 拷贝出 shared_ptr 后再从表删除，避免删除过程中仍有栈引用
    m_servers.erase(it);
    entry.onRequest.reset();
    entry.onWs.reset();
    if (entry.server) {
        entry.server->disconnect(this);
        entry.server->onRequestHandler = nullptr;
        entry.server->onWsEventHandler = nullptr;
        entry.server->stop();
        entry.server->deleteLater();
    }
    return true;
}

QVariantList PluginServerScope::list() const {
    QVariantList out;
    for (auto it = m_servers.constBegin(); it != m_servers.constEnd(); ++it) out.append(infoMap(it.value()));
    return out;
}

bool PluginServerScope::openBrowser(const QString& serverId) {
    const ServerEntry* e = find(serverId);
    if (!e || e->authUrl.isEmpty()) return false;
    return QDesktopServices::openUrl(QUrl(e->authUrl));
}

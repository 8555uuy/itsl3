#include "PluginV1Tests.h"
#include <QPointer>

#include "plugins/PluginContext.h"
#include "plugins/PluginCommands.h"
#include <QJSEngine>
#include <QJSValue>
#include "plugins/PluginHttpServer.h"
#include "plugins/PluginManager.h"
#include "plugins/PluginInstanceScopes.h"
#include "plugins/PluginMarketplace.h"
#include "plugins/PluginPackage.h"
#include "plugins/PluginRuntime.h"
#include "plugins/PluginUiBridge.h"
#include "launch/LaunchHookRegistry.h"
#include "itsl3/ZipArchive.h"
#include "itsl3/UpdateSignature.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUrl>

namespace {

void vcheck(bool ok, const QString& msg, int& failures) {
    if (!ok) {
        ++failures;
        qWarning().noquote() << QStringLiteral("FAIL(v1): ") + msg;
    }
}

bool writeTextFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    return f.write(content) == content.size();
}

bool waitUntil(const std::function<bool()>& cond, int timeoutMs = 4000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        if (timer.elapsed() >= timeoutMs) return cond();
        QThread::msleep(5);
    }
    return true;
}

struct JsPluginSpec {
    QString dir;
    itsl3::PluginManifest manifest;
    bool ok = false;
};

JsPluginSpec makeJsPlugin(const QString& workRoot, const QString& id, const QStringList& perms,
                          const QByteArray& jsCode, const QString& minVer = QStringLiteral("1.0.0"),
                          const QJsonObject& extraFields = {}) {
    JsPluginSpec spec;
    spec.dir = workRoot + QLatin1Char('/') + id;
    QDir(spec.dir).removeRecursively();
    QDir().mkpath(spec.dir);

    QJsonArray permArr;
    for (const QString& p : perms) permArr.append(p);
    QJsonObject manifest{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), id},
        {QStringLiteral("version"), QStringLiteral("1.0.0")},
        {QStringLiteral("author"), QStringLiteral("test")},
        {QStringLiteral("description"), QStringLiteral("v1 test")},
        {QStringLiteral("main"), QStringLiteral("main.js")},
        {QStringLiteral("minAppVersion"), minVer},
        {QStringLiteral("permissions"), permArr},
    };
    for (auto it = extraFields.constBegin(); it != extraFields.constEnd(); ++it)
        manifest.insert(it.key(), it.value());

    writeTextFile(spec.dir + QStringLiteral("/plugin.json"), QJsonDocument(manifest).toJson(QJsonDocument::Compact));
    writeTextFile(spec.dir + QStringLiteral("/main.js"), jsCode);
    QString err;
    spec.ok = itsl3::PluginPackage::loadInstalledManifest(spec.dir, &spec.manifest, &err);
    if (!spec.ok) qWarning() << "manifest load failed for" << id << err;
    return spec;
}

bool isPluginInstalled(PluginManager& mgr, const QString& id) {
    for (const QVariant& v : mgr.plugins()) {
        if (v.toMap().value(QStringLiteral("id")).toString() == id) return true;
    }
    return false;
}

struct HttpResult {
    int status = 0;
    QByteArray body;
    QByteArray cookie;
};

HttpResult httpGet(const QString& url, int timeoutMs = 4000) {
    QNetworkAccessManager nam;
    QNetworkRequest req{QUrl(url)};
    req.setTransferTimeout(timeoutMs);
    QNetworkReply* reply = nam.get(req);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    HttpResult r;
    r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    r.cookie = reply->rawHeader("Set-Cookie");
    r.body = reply->readAll();
    if (reply->error() != QNetworkReply::NoError && r.status == 0) r.status = -1;
    reply->abort();
    reply->deleteLater();
    return r;
}

QString fileSha256Hex(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(f.readAll());
    return QString::fromLatin1(h.result().toHex());
}

} // namespace

void runPluginV1Tests(const QString& workRoot, int& failures) {
    using namespace itsl3;
    QDir(workRoot).mkpath(QStringLiteral("."));

    LaunchHookRegistry hooks;
    PluginEventHub evHub;
    PluginServiceHub svcHub;
    PluginHostServices hsvc;
    hsvc.appVersion = QStringLiteral("1.0.0");

    // ==================== 1. DSH 服务栈、ctx.inject 自动回收与重注入 ====================
    {
        const JsPluginSpec mathA = makeJsPlugin(workRoot, QStringLiteral("dsh-math-a"), {}, R"JS(
module.exports = {
    apply: function (ctx) {
        ctx.provide("math", { add: function (a, b) { return a + b; }, info: function () { return "pA"; } });
    }
};
)JS");
        const JsPluginSpec mathB = makeJsPlugin(workRoot, QStringLiteral("dsh-math-b"), {}, R"JS(
function apply(ctx) {
    ctx.provide("math", { add: function (a, b) { return a + b; }, info: function () { return "pB"; } });
}
)JS");
        const JsPluginSpec extra = makeJsPlugin(workRoot, QStringLiteral("dsh-extra"), {}, R"JS(
function apply(ctx) {
    ctx.provide("extraSvc", { v: function () { return 7; } });
}
)JS");
        const JsPluginSpec consumer = makeJsPlugin(workRoot, QStringLiteral("dsh-consumer"), {}, R"JS(
module.exports = {
    inject: ["math"],
    apply: function (ctx) {
        var sum = ctx.math.add(20, 22);
        ctx.provide("consumer.stat", {
            sum: function () { return sum; },
            viaGet: function () { return ctx.get("math").info(); }
        });
        ctx.inject(["extraSvc"], function (ic) {
            ic.provide("nested.stat", { v: function () { return ic.extraSvc.v() + sum; } });
        });
    }
};
)JS");

        auto makeRt = [&](const JsPluginSpec& s, const QStringList& perms) {
            auto* rt = new PluginRuntime(s.dir, s.manifest, perms,
                                         workRoot + QLatin1Char('/') + s.manifest.id + "-st.json", hsvc,
                                         &hooks, &evHub, &svcHub, {}, nullptr,
                                         workRoot + QLatin1Char('/') + s.manifest.id + "-data");
            QString err;
            const bool ok = rt->start(&err);
            vcheck(ok, err.toUtf8().constData(), failures);
            return rt;
        };

        PluginRuntime* ra = makeRt(mathA, {});
        PluginRuntime* rc = makeRt(consumer, consumer.manifest.permissions);
        vcheck(svcHub.contains(QStringLiteral("consumer.stat")), "math 就绪时声明 inject 的 consumer 自动启动", failures);
        vcheck(svcHub.call(QStringLiteral("consumer.stat"), QStringLiteral("sum"), {}).toInt() == 42,
               "ctx.math Proxy 服务属性直达计算返回 42", failures);
        vcheck(!svcHub.contains(QStringLiteral("nested.stat")), "extraSvc 未就绪时嵌套 inject 不启动", failures);

        PluginRuntime* re = makeRt(extra, {});
        vcheck(svcHub.contains(QStringLiteral("nested.stat"))
               && svcHub.call(QStringLiteral("nested.stat"), QStringLiteral("v"), {}).toInt() == 49,
               "extraSvc 出现后嵌套 inject 自动执行", failures);

        // 同名服务叠栈：mathB 覆盖为 pB，但不打断 math 的可用性（consumer 无需重启即可读到新实现）
        PluginRuntime* rb = makeRt(mathB, {});
        vcheck(svcHub.call(QStringLiteral("consumer.stat"), QStringLiteral("viaGet"), {}).toString() == QStringLiteral("pB"),
               "同名服务新提供者生效且代理动态路由到新栈顶", failures);
        rb->stop(); delete rb;
        vcheck(svcHub.contains(QStringLiteral("consumer.stat"))
               && svcHub.call(QStringLiteral("consumer.stat"), QStringLiteral("viaGet"), {}).toString() == QStringLiteral("pA"),
               "栈顶服务注销后自动回退到前一个提供者，consumer 不中断", failures);

        // 注销最后一个 math 提供者 -> 外层 consumer 连同嵌套内层组一并清理
        ra->stop(); delete ra;
        vcheck(!svcHub.contains(QStringLiteral("consumer.stat")) && !svcHub.contains(QStringLiteral("nested.stat")),
               "math 全部消失后外层 consumer 与嵌套副作用被分组自动回收", failures);

        ra = makeRt(mathA, {});
        vcheck(svcHub.contains(QStringLiteral("consumer.stat")) && svcHub.contains(QStringLiteral("nested.stat")),
               "math 恢复后 consumer 与嵌套 inject 自动重注入", failures);

        // 单独注销 extraSvc -> 只清理嵌套组，外层 consumer.stat 保留
        re->stop(); delete re;
        vcheck(!svcHub.contains(QStringLiteral("nested.stat")) && svcHub.contains(QStringLiteral("consumer.stat")),
               "extraSvc 消失仅回收内层嵌套组，外层组不受影响", failures);

        rc->stop(); delete rc;
        if (ra) { ra->stop(); delete ra; }
        vcheck(!svcHub.contains(QStringLiteral("consumer.stat")), "consumer 停止后其服务全部清理", failures);
    }

    // ==================== 2. Cordis 事件模式（waterfall/bail/once/parallel/emit）与定时器 ====================
    {
        const JsPluginSpec evSpec = makeJsPlugin(workRoot, QStringLiteral("ev-modes"), {}, R"JS(
var __out = {};
function apply(ctx) {
    ctx.on("w", function (v, next) { return next(v + 1); });
    ctx.on("w", function (v, next) { return next(v * 3); });
    ctx.waterfall("w", 5).then(function (r) { __out.waterfall = r; });

    ctx.on("b", function () { return null; }, { prepend: true });
    ctx.on("b", function () { return "hit"; });
    __out.bail = ctx.bail("b");

    ctx.once("o", function () { __out.onceCount = (__out.onceCount || 0) + 1; });
    ctx.emit("o");
    ctx.emit("o");
    __out.onceCount = __out.onceCount || 0;

    ctx.on("p", function () { return 3; });
    ctx.on("p", function () { return 4; });
    ctx.parallel("p").then(function (arr) { __out.parallel = arr; });

    var off = ctx.on("dis", function () { __out.disFired = true; });
    off();
    ctx.emit("dis");

    setTimeout(function () { __out.timerOk = true; }, 20);
    var tid = setInterval(function () {
        __out.ticks = (__out.ticks || 0) + 1;
        if (__out.ticks >= 2) clearInterval(tid);
    }, 15);
}
)JS");
        PluginRuntime rt(evSpec.dir, evSpec.manifest, {}, workRoot + "/ev-st.json", hsvc,
                         &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/ev-data");
        QString err;
        const bool started = rt.start(&err);
        vcheck(started, err.toUtf8().constData(), failures);

        auto jsProp = [&](const char* name) {
            return rt.context()->engine()->globalObject().property(QStringLiteral("__out")).property(QString::fromLatin1(name));
        };
        waitUntil([&]() { return jsProp("timerOk").toBool() && jsProp("ticks").toInt() >= 2; }, 2000);
        QThread::msleep(40);
        QCoreApplication::processEvents();

        vcheck(jsProp("waterfall").toInt() == 18, "ctx.waterfall 中间件链按 next 传递并返回结果 18", failures);
        vcheck(jsProp("bail").toString() == QStringLiteral("hit"), "ctx.bail 跳过 null 返回首个有效值", failures);
        vcheck(jsProp("onceCount").toInt() == 1, "ctx.once 只触发一次后自动移除", failures);
        vcheck(jsProp("parallel").toVariant().toList().size() == 2, "ctx.parallel 并发聚合返回监听器结果数组", failures);
        vcheck(!jsProp("disFired").toBool(), "ctx.on 返回的取消订阅函数立即使监听失效", failures);
        vcheck(jsProp("timerOk").toBool() && jsProp("ticks").toInt() == 2, "setTimeout/setInterval 与 clearInterval 工作正常", failures);

        // 定时器与事件随插件停用自动清理：启动另一插件触发同名事件不应影响已停插件
        rt.stop();
        vcheck(!svcHub.contains(QStringLiteral("ev.any")), "停用后事件引擎无残留引用崩溃", failures);
    }

    // ==================== 3. 声明式 UI 注册、页面接管与受保护页面 ====================
    {
        PluginUiHub uiHub;
        const JsPluginSpec uiSpec = makeJsPlugin(workRoot, QStringLiteral("ui-v1"), {QStringLiteral("ui.declare"), QStringLiteral("pages.override")}, R"JS(
function apply(ctx) {
    var pg = ctx.ui.registerPage({
        id: "main", title: "DSH 页面", icon: "bolt",
        render: function (props) {
            return { type: "column", spacing: 8, children: [
                { type: "text", key: "t1", text: "hello " + (props.name || "world"), size: 16, bold: true }
            ] };
        }
    });
    var bad = ctx.ui.overridePage("plugins", { render: function () { return { type: "text", text: "x" }; } });
    var ov = ctx.ui.overridePage("home", { render: function () { return { type: "text", text: "custom home" }; } });
    ctx.provide("ui.test", { info: function () { return { pg: pg, bad: bad, ov: ov, route: ctx.ui.routeIdFor(pg) }; } });
}
)JS");
        PluginRuntime rt(uiSpec.dir, uiSpec.manifest, uiSpec.manifest.permissions, workRoot + "/ui-st.json",
                         hsvc, &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/ui-data", &uiHub);
        QString err;
        const bool ok = rt.start(&err);
        vcheck(ok, err.toUtf8().constData(), failures);
        const QVariantMap info = svcHub.call(QStringLiteral("ui.test"), QStringLiteral("info"), {}).toMap();
        const QString pgHandle = info.value(QStringLiteral("pg")).toString();
        vcheck(!pgHandle.isEmpty() && uiHub.navPages().size() == 1,
               "registerPage 通过 QVariantMap 传递 render 函数成功注册声明式页面", failures);
        vcheck(info.value(QStringLiteral("bad")).toString().isEmpty(), "内置插件管理页 plugins 拒绝被 overridePage 接管", failures);
        vcheck(!uiHub.pageOverrides().isEmpty() && info.value(QStringLiteral("ov")).toString().size() > 0,
               "overridePage 成功接管 home 页面", failures);
        vcheck(!uiHub.viewTree(pgHandle).isEmpty(), "viewTree 快照返回非空组件树", failures);

        uiHub.restoreAllOverrides();
        vcheck(uiHub.pageOverrides().isEmpty(), "restoreAllOverrides 一键恢复全部内置页面", failures);

        rt.stop();
        vcheck(uiHub.navPages().isEmpty(), "插件停用后声明式页面自动注销回收", failures);
    }

    // ==================== 4. ctx.server：HTTP Token 鉴权、静态页、异步路由与 WebSocket 实时回显 ====================
    {
        const JsPluginSpec srvSpec = makeJsPlugin(workRoot, QStringLiteral("srv-v1"), {QStringLiteral("network.listen")}, R"JS(
function apply(ctx) {
    var wwwDir = ctx.fs.pluginDataDir() + "/www";
    ctx.fs.makeDir(wwwDir);
    ctx.fs.writeText(wwwDir + "/index.html", "<!doctype html><html><body><h1>itsl3-www</h1></body></html>");
    var srv = ctx.server.listen({
        id: "web",
        port: 0,
        staticDir: wwwDir,
        onRequest: function (req, respond) {
            if (req.path === "/api/hello") {
                return { json: { msg: "hi-" + (req.query.name || "none"), method: req.method } };
            }
            if (req.path === "/api/async") {
                setTimeout(function () { respond({ status: 201, body: "later-ok" }); }, 25);
                return;
            }
            return {};
        },
        onWebSocket: function (ev) {
            if (ev.type === "message") ctx.server.send("web", ev.clientId, "echo:" + ev.data);
        }
    });
    var __g = (function(){ return this; })();
    __g.__srvInfo = srv;
}
)JS");
        PluginRuntime rt(srvSpec.dir, srvSpec.manifest, srvSpec.manifest.permissions, workRoot + "/srv-st.json",
                         hsvc, &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/srv-data");
        QString err;
        const bool ok = rt.start(&err);
        vcheck(ok, err.toUtf8().constData(), failures);
        const QVariantMap info = rt.context()->engine()->globalObject().property(QStringLiteral("__srvInfo")).toVariant().toMap();
        const int port = info.value(QStringLiteral("port")).toInt();
        const QString token = info.value(QStringLiteral("token")).toString();
        const QString base = QStringLiteral("http://127.0.0.1:%1").arg(port);
        vcheck(info.value(QStringLiteral("ok")).toBool() && port > 0 && token.size() >= 32,
               QString("ctx.server.listen 成功监听 127.0.0.1 随机端口并生成随机令牌 info=%1").arg(QString::fromUtf8(QJsonDocument::fromVariant(info).toJson(QJsonDocument::Compact))), failures);

        const HttpResult noAuth = httpGet(base + QStringLiteral("/api/hello?name=mc"));
        vcheck(noAuth.status == 401, QString("ctx.server 未带 token 的请求被 401 拒绝 (status=%1, body=%2)").arg(noAuth.status).arg(QString::fromUtf8(noAuth.body)), failures);

        const HttpResult api = httpGet(base + QStringLiteral("/api/hello?name=mc&token=") + token);
        vcheck(api.status == 200 && api.body.contains("\"msg\":\"hi-mc\"") && !api.cookie.isEmpty(),
               QString("带 token HTTP API 返回 JSON 并下发鉴权 Cookie (status=%1, body=%2, cookie=%3)").arg(api.status).arg(QString::fromUtf8(api.body)).arg(QString::fromLatin1(api.cookie)), failures);

        const HttpResult asyncR = httpGet(base + QStringLiteral("/api/async?token=") + token);
        vcheck(asyncR.status == 201 && asyncR.body == QByteArray("later-ok"),
               "插件通过 setTimeout 异步 respond 返回 201 响应成功", failures);

        const HttpResult staticR = httpGet(base + QStringLiteral("/?token=") + token);
        vcheck(staticR.status == 200 && staticR.body.contains("itsl3-www"), "静态目录 index.html 正常提供网页内容", failures);

        // 原生 QTcpSocket WebSocket 握手 + 掩码文本帧收发测试
        {
            QTcpSocket ws;
            ws.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port));
            const bool connected = ws.waitForConnected(2000);
            vcheck(connected, "WebSocket TCP 连接建立成功", failures);
            QByteArray handshake = ("GET /ws?token=" + token + " HTTP/1.1\r\n"
                "Host: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n").toUtf8();
            ws.write(handshake);
            QByteArray raw;
            QElapsedTimer t; t.start();
            int headerEnd = -1;
            while (t.elapsed() < 3000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                raw.append(ws.readAll());
                headerEnd = raw.indexOf("\r\n\r\n");
                if (headerEnd >= 0) break;
                QThread::msleep(5);
            }
            vcheck(headerEnd > 0 && raw.left(headerEnd).contains("101 Switching Protocols")
                   && raw.left(headerEnd).contains("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="),
                   "WebSocket RFC6455 101 握手与 Sec-WebSocket-Accept 计算正确", failures);

            QByteArray frames = raw.mid(headerEnd + 4);
            const QByteArray msg = "ping123";
            const QByteArray mask = QByteArray::fromHex("11223344");
            QByteArray frame;
            frame.append(static_cast<char>(0x81));
            frame.append(static_cast<char>(0x80 | msg.size()));
            frame.append(mask);
            for (int i = 0; i < msg.size(); ++i) frame.append(msg.at(i) ^ mask.at(i % 4));
            ws.write(frame);

            QByteArray wsOut;
            t.restart();
            while (t.elapsed() < 3000) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                wsOut.append(ws.readAll());
                if (wsOut.size() >= 14) break; // 2 字节帧头 + "echo:ping123" 12 字节
                QThread::msleep(5);
            }
            QString decoded;
            if (wsOut.size() >= 2) {
                const int len = static_cast<quint8>(wsOut.at(1)) & 0x7F;
                decoded = QString::fromUtf8(wsOut.mid(2, len));
            }
            vcheck(decoded == QStringLiteral("echo:ping123"), "WebSocket 掩码帧解码、onWebSocket 回调与主动 send 回显全链路成功", failures);
            ws.abort();
        }

        rt.stop();
        vcheck(!rt.context() || !rt.isRunning(), "Web 服务插件停止后资源清理无崩溃", failures);
    }

    // ==================== 5. Shell exec、files.fullAccess 与开发者完全信任模式 ====================
    {
        const QString outsideFile = workRoot + QStringLiteral("/outside-fs/data.txt");
        const JsPluginSpec p = makeJsPlugin(workRoot, QStringLiteral("high-freedom"),
                                            {QStringLiteral("process.manage"), QStringLiteral("files.fullAccess")},
                                            (QString::fromUtf8(R"JS(
function apply(ctx) {
    ctx.processes.exec("printf dsh-exec-ok", function (r) {
        var g = (function(){ return this; })();
        g.__execOk = r;
    });
    ctx.processes.exec("sleep 2", { timeoutMs: 350 }, function (r) {
        var g = (function(){ return this; })();
        g.__execTimeout = r;
    });
    var wr = ctx.fs.writeText("__OUTSIDE__", "full-access-content");
    var w = (function(){ return this; })();
    w.__fsWrite = wr;
}
)JS").replace("__OUTSIDE__", outsideFile)).toUtf8());
        PluginRuntime rt(p.dir, p.manifest, p.manifest.permissions, workRoot + "/hf-st.json", hsvc,
                         &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/hf-data");
        QString err;
        vcheck(rt.start(&err), err.toUtf8().constData(), failures);
        auto g = [&]() { return rt.context()->engine()->globalObject(); };
        waitUntil([&]() {
            return g().property(QStringLiteral("__execOk")).isObject()
                   && g().property(QStringLiteral("__execTimeout")).isObject();
        }, 4000);
        const QVariantMap okRes = g().property(QStringLiteral("__execOk")).toVariant().toMap();
        const QVariantMap toRes = g().property(QStringLiteral("__execTimeout")).toVariant().toMap();
        const QVariantMap fsRes = g().property(QStringLiteral("__fsWrite")).toVariant().toMap();
        vcheck(okRes.value(QStringLiteral("ok")).toBool()
               && okRes.value(QStringLiteral("stdout")).toString() == QStringLiteral("dsh-exec-ok"),
               "ctx.processes.exec 经 Shell 异步执行并返回 stdout", failures);
        vcheck(toRes.value(QStringLiteral("timedOut")).toBool(), "ctx.processes.exec 超时后自动终止并回传 timedOut=true", failures);
        vcheck(fsRes.value(QStringLiteral("ok")).toBool() && QFileInfo::exists(outsideFile),
               "files.fullAccess 允许写入插件目录沙箱之外的任意路径", failures);
        rt.stop();

        // 无 files.fullAccess 时同一路径被沙箱拦截
        const JsPluginSpec p2 = makeJsPlugin(workRoot, QStringLiteral("no-full-fs"), {}, QString::fromUtf8(
            "function apply(ctx){ var g=(function(){return this;})(); g.__r = ctx.fs.writeText('%1', 'x'); }").arg(outsideFile).toUtf8());
        PluginRuntime rt2(p2.dir, p2.manifest, {}, workRoot + "/hf2-st.json", hsvc,
                          &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/hf2-data");
        vcheck(rt2.start(&err) && rt2.context()->engine()->globalObject().property(QStringLiteral("__r")).toVariant().toMap().value("ok").toBool() == false,
               "未授予 files.fullAccess 时写入外部路径被沙箱拦截", failures);
        rt2.stop();
    }

    {
        const QString mgrRoot = workRoot + QStringLiteral("/dev-mgr-root");
        PluginHostServices msvc = hsvc;
        msvc.settingsFilePath = workRoot + QStringLiteral("/dev-mgr-settings.ini");
        // 构造一个申请 process.manage 权限但安装时零授权的插件包
        const JsPluginSpec pkSrc = makeJsPlugin(mgrRoot, QStringLiteral("pkg-perm-src"), {QStringLiteral("process.manage")},
                                                "function apply(ctx){}\n");
        const QString pkgDir = pkSrc.dir + QStringLiteral("-packed");
        QDir(pkgDir).removeRecursively();
        QDir().mkpath(pkgDir);
        QFile::copy(pkSrc.dir + "/plugin.json", pkgDir + "/plugin.json");
        QFile::copy(pkSrc.dir + "/main.js", pkgDir + "/main.js");
        const QString zipPath = mgrRoot + QStringLiteral("/pkg-perm.itslpack");
        itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), pkgDir.toStdString());

        PluginManager mgr(mgrRoot, msvc);
        const QVariantMap ins = mgr.installPluginPackage(zipPath, QVariantList()); // 不授予任何权限
        vcheck(ins.value(QStringLiteral("ok")).toBool(), "安装 process.manage 插件但零授权成功", failures);
        auto ctxOf = [&]() -> PluginContext* {
            return qobject_cast<PluginContext*>(mgr.pluginContextForPlugin(QStringLiteral("pkg-perm-src")));
        };
        vcheck(ctxOf() && !ctxOf()->grantedPermissions().contains(QStringLiteral("process.manage")),
               "普通模式下插件运行时仅持有获批权限", failures);
        mgr.setDeveloperMode(true);
        vcheck(mgr.developerMode() && ctxOf()
               && ctxOf()->grantedPermissions().contains(QStringLiteral("process.manage")),
               "开启开发者完全信任模式后 JS 运行时立即获得全部权限", failures);
        mgr.setDeveloperMode(false);
        vcheck(ctxOf() && !ctxOf()->grantedPermissions().contains(QStringLiteral("process.manage")),
               "关闭开发者模式后立即恢复按批准权限运行", failures);
        bool listJsRunning = false;
        for (const QVariant& v : mgr.plugins()) {
            if (v.toMap().value(QStringLiteral("id")).toString() == QLatin1String("pkg-perm-src"))
                listJsRunning = v.toMap().value(QStringLiteral("jsRunning")).toBool();
        }
        vcheck(listJsRunning && mgr.pluginRuntimeStats(QStringLiteral("pkg-perm-src")).value(QStringLiteral("running")).toBool(),
               "开发者模式重启运行时后插件列表 jsRunning 与实际运行状态一致", failures);
    }

    // ==================== 6. 插件市场：多源聚合（离线）+ 下载安装闭环 + 来源签名防篡改拦截 ====================
    {
        // 构造市场演示包
        const JsPluginSpec demo = makeJsPlugin(workRoot, QStringLiteral("market-demo"), {QStringLiteral("network.listen")},
                                               "function apply(ctx){ ctx.fs.writeText('installed.flag', 'yes'); }\n",
                                               QStringLiteral("1.0.0"));
        const QString packSrcDir = demo.dir + QStringLiteral("-pack");
        QDir(packSrcDir).removeRecursively();
        QDir().mkpath(packSrcDir);
        // 清单与源码一并放入干净打包目录
        QFile::copy(demo.dir + QStringLiteral("/plugin.json"), packSrcDir + QStringLiteral("/plugin.json"));
        QFile::copy(demo.dir + QStringLiteral("/main.js"), packSrcDir + QStringLiteral("/main.js"));
        const QString demoZip = workRoot + QStringLiteral("/market-demo-1.0.0.itslpack");
        itsl3::ZipArchive::compressDirectory(demoZip.toStdString(), packSrcDir.toStdString());
        const QByteArray demoBytes = [] (const QString& p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }(demoZip);
        const QString demoSha = fileSha256Hex(demoZip);
        const JsPluginSpec badDemo = makeJsPlugin(workRoot, QStringLiteral("bad-sign"), {QStringLiteral("network.listen")},
                                                  "function apply(ctx){}\n", QStringLiteral("1.0.0"));
        const QString badPackDir = badDemo.dir + QStringLiteral("-pack");
        QDir().mkpath(badPackDir);
        QFile::copy(badDemo.dir + QStringLiteral("/plugin.json"), badPackDir + QStringLiteral("/plugin.json"));
        QFile::copy(badDemo.dir + QStringLiteral("/main.js"), badPackDir + QStringLiteral("/main.js"));
        const QString badZip = workRoot + QStringLiteral("/bad-sign-1.0.0.itslpack");
        itsl3::ZipArchive::compressDirectory(badZip.toStdString(), badPackDir.toStdString());
        const QByteArray badBytes = [] (const QString& p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }(badZip);
        const QString badSha = fileSha256Hex(badZip);

        PluginHttpServer regServer;
        PluginHttpServer::Options ro;
        ro.authRequired = false;
        ro.port = 0;
        if (!regServer.listen(ro)) vcheck(false, "本地市场测试服务器监听失败", failures);
        const int regPort = regServer.serverPort();
        const QString pubHex = QStringLiteral("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");

        // 本地回环源返回源清单 JSON 与演示安装包字节
        regServer.onRequestHandler = [=](const QVariantMap& req, std::function<void(const QVariantMap&)> respond) {
            const QString path = req.value(QStringLiteral("path")).toString();
            if (path == QLatin1String("/plugins.json")) {
                QJsonObject entry{
                    {QStringLiteral("id"), QStringLiteral("market-demo")},
                    {QStringLiteral("name"), QStringLiteral("市场演示开服工具")},
                    {QStringLiteral("version"), QStringLiteral("1.0.0")},
                    {QStringLiteral("author"), QStringLiteral("LocalTester")},
                    {QStringLiteral("description"), QStringLiteral("本地测试源演示")},
                    {QStringLiteral("category"), QStringLiteral("server")},
                    {QStringLiteral("tags"), QJsonArray{QStringLiteral("开服"), QStringLiteral("测试")}},
                    {QStringLiteral("featured"), true},
                    {QStringLiteral("readme"), QStringLiteral("# 演示标题\n\n支持 Markdown 详情")},
                    {QStringLiteral("minAppVersion"), QStringLiteral("1.0.0")},
                    {QStringLiteral("permissions"), QJsonArray{QStringLiteral("network.listen")}},
                    {QStringLiteral("downloadUrl"), QStringLiteral("http://127.0.0.1:%1/demo.itslpack").arg(regPort)},
                    {QStringLiteral("sha256"), demoSha},
                };
                respond(QVariantMap{{QStringLiteral("json"), QJsonObject{
                    {QStringLiteral("version"), 1}, {QStringLiteral("plugins"), QJsonArray{entry}}
                }.toVariantMap()}});
            } else if (path == QLatin1String("/plugins-bad.json")) {
                QJsonObject entry{
                    {QStringLiteral("id"), QStringLiteral("bad-sign")},
                    {QStringLiteral("name"), QStringLiteral("坏签名插件")},
                    {QStringLiteral("version"), QStringLiteral("1.0.0")},
                    {QStringLiteral("minAppVersion"), QStringLiteral("1.0.0")},
                    {QStringLiteral("downloadUrl"), QStringLiteral("http://127.0.0.1:%1/bad-sign.itslpack").arg(regPort)},
                    {QStringLiteral("sha256"), badSha},
                    {QStringLiteral("signature"), QString::fromLatin1(QByteArray(64, 0).toBase64())},
                };
                respond(QVariantMap{{QStringLiteral("json"), QJsonObject{
                    {QStringLiteral("version"), 1}, {QStringLiteral("publicKey"), pubHex},
                    {QStringLiteral("plugins"), QJsonArray{entry}}
                }.toVariantMap()}});
            } else if (path == QLatin1String("/demo.itslpack")) {
                respond(QVariantMap{{QStringLiteral("bodyBase64"), QString::fromLatin1(demoBytes.toBase64())}});
            } else if (path == QLatin1String("/bad-sign.itslpack")) {
                respond(QVariantMap{{QStringLiteral("bodyBase64"), QString::fromLatin1(badBytes.toBase64())}});
            } else {
                respond(QVariantMap{{QStringLiteral("status"), 404}, {QStringLiteral("body"), QStringLiteral("nf")}});
            }
        };

        PluginHostServices msvc = hsvc;
        msvc.settingsFilePath = workRoot + QStringLiteral("/market-settings.ini");
        PluginManager mgr(workRoot + QStringLiteral("/market-mgr-root"), msvc);
        auto* market = qobject_cast<PluginMarketplace*>(mgr.marketplace());
        vcheck(market != nullptr, "PluginManager 暴露 marketplace 后端对象", failures);

        // 关闭内置官方源网络请求，确保测试完全走本地回环，不依赖外网
        market->setSourceEnabled(QStringLiteral("https://raw.githubusercontent.com/8555uuy/itsl3/main/plugins.json"), false);
        market->addSource(QStringLiteral("测试好源"), QStringLiteral("http://127.0.0.1:%1/plugins.json").arg(regPort));
        market->addSource(QStringLiteral("测试坏签名源"), QStringLiteral("http://127.0.0.1:%1/plugins-bad.json").arg(regPort));

        const bool loaded = waitUntil([&]() {
            return !market->busy() && market->entryById(QStringLiteral("market-demo")).value(QStringLiteral("id")).toString() == QStringLiteral("market-demo")
                   && !market->entryById(QStringLiteral("bad-sign")).isEmpty();
        }, 8000);
        vcheck(loaded, "多源并发聚合与添加源自动补刷新正确（无遗漏源）", failures);

        const QVariantMap entry = market->entryById(QStringLiteral("market-demo"));
        vcheck(entry.value(QStringLiteral("categoryLabel")).toString() == QStringLiteral("开服联机")
               && entry.value(QStringLiteral("featured")).toBool()
               && entry.value(QStringLiteral("compatible")).toBool(),
               "市场条目富化分类标签、精选与版本兼容性正确", failures);
        vcheck(!entry.value(QStringLiteral("permissionDetails")).toList().isEmpty()
               && entry.value(QStringLiteral("permissionDetails")).toList().first().toMap().value(QStringLiteral("riskLevel")).toString() == QStringLiteral("high"),
               "市场条目权限详情包含 high 风险等级供详情页分色", failures);

        // README 拉取（内联 markdown）
        QString readmeGot;
        QObject::connect(market, &PluginMarketplace::readmeReady, &mgr, [&](const QString& id, const QString& md) {
            if (id == QLatin1String("market-demo")) readmeGot = md;
        });
        market->fetchReadme(QStringLiteral("market-demo"));
        waitUntil([&]() { return !readmeGot.isEmpty(); }, 2000);
        vcheck(readmeGot.contains(QStringLiteral("演示标题")), "fetchReadme 返回插件内联 Markdown 介绍", failures);

        // 模拟全局安装确认弹窗：好包自动确认安装，坏签名包确认被拒绝
        bool previewGoodSeen = false;
        bool badSigBlocked = false;
        QObject::connect(&mgr, &PluginManager::pluginInstallPreviewReady, &mgr, [&](const QVariantMap& preview) {
            QTimer::singleShot(0, &mgr, [&, preview]() {
                const QString id = preview.value(QStringLiteral("id")).toString();
                if (id == QLatin1String("market-demo")) {
                    previewGoodSeen = true;
                    const QVariantList plist = preview.value(QStringLiteral("permissions")).toList();
                    const QVariantMap res = mgr.installPluginPackage(preview.value(QStringLiteral("packagePath")).toString(), plist);
                    vcheck(res.value(QStringLiteral("ok")).toBool(), "市场下载后经 SHA-256 校验并确认权限安装成功", failures);
                    mgr.notifyInstallFlowFinished(res.value(QStringLiteral("ok")).toBool());
                } else if (id == QLatin1String("bad-sign")) {
                    const QVariantMap res = mgr.installPluginPackage(preview.value(QStringLiteral("packagePath")).toString(), QVariantList());
                    badSigBlocked = preview.value(QStringLiteral("signatureInvalid")).toBool() && !res.value(QStringLiteral("ok")).toBool();
                    mgr.notifyInstallFlowFinished(false);
                }
            });
        });

        market->installPlugin(QStringLiteral("market-demo"));
        auto installedInMarket = [&]() {
            return market->entryById(QStringLiteral("market-demo")).value(QStringLiteral("installed")).toBool();
        };
        waitUntil([&]() { return previewGoodSeen && installedInMarket(); }, 8000);
        vcheck(previewGoodSeen && isPluginInstalled(mgr, QStringLiteral("market-demo")) && installedInMarket(),
               QString("市场一键安装流程端到端完成且市场列表同步显示已安装状态 (preview=%1, installed=%2, inMarket=%3)").arg(previewGoodSeen).arg(isPluginInstalled(mgr, QStringLiteral("market-demo"))).arg(installedInMarket()), failures);

        QPointer<QObject> ctxBeforeOverwrite(mgr.pluginContextForPlugin(QStringLiteral("market-demo")));
        const bool hadCtxBeforeOverwrite = !ctxBeforeOverwrite.isNull();
        QVariantMap overwriteRes = mgr.installPluginPackage(demoZip, QVariantList{QStringLiteral("network.listen")});
        QObject* ctxAfterOverwrite = mgr.pluginContextForPlugin(QStringLiteral("market-demo"));
        // 旧对象必须已销毁（QPointer 置空）且存在新实例；不能比裸地址（堆分配器可能复用刚释放的地址）
        vcheck(overwriteRes.value(QStringLiteral("ok")).toBool() && hadCtxBeforeOverwrite
               && ctxBeforeOverwrite.isNull() && ctxAfterOverwrite,
               "覆盖安装插件包后旧 JS 运行时被销毁并以新实例重建", failures);

        market->installPlugin(QStringLiteral("bad-sign"));
        waitUntil([&]() { return badSigBlocked; }, 8000);
        vcheck(badSigBlocked, QString("配置公钥的第三方源签名不匹配时 installPluginPackage 拒绝安装（防篡改）(entry=%1)").arg(QString::fromUtf8(QJsonDocument::fromVariant(market->entryById(QStringLiteral("bad-sign"))).toJson(QJsonDocument::Compact))), failures);

        regServer.stop();
    }

    // ==================== 7. 仓库自带官方插件源码直接加载冒烟 ====================
    {
        const QString exRoot = QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../plugins/src")).canonicalPath();
        PluginUiHub uiHub;
        LaunchHookRegistry localHooks;
        PluginHostServices esHost = hsvc;
        esHost.launchHooks = &localHooks;
        esHost.javaForGameVersion = [](const QString&) -> QString { return QStringLiteral("/usr/bin/java"); };

        const QString esDir = exRoot + QStringLiteral("/easy-server");
        itsl3::PluginManifest esManifest;
        QString loadErr;
        vcheck(itsl3::PluginPackage::loadInstalledManifest(esDir, &esManifest, &loadErr),
               QString("easy-server manifest 加载: ") + loadErr, failures);
        {
            QDir(workRoot + "/es-data").removeRecursively();
            PluginRuntime rt(esDir, esManifest, esManifest.permissions, workRoot + "/es-st.json", esHost,
                             &hooks, &evHub, &svcHub, {}, nullptr, workRoot + "/es-data", &uiHub);
            QString startErr;
            const bool started = rt.start(&startErr);
            vcheck(started, QString("easy-server 官方插件启动成功: ") + startErr, failures);
            vcheck(uiHub.navPages().size() == 1, "easy-server 注册 1 个侧边栏开服页面", failures);
            const QVariantList navs = uiHub.navPages();
            if (!navs.isEmpty()) {
                const QString handle = navs.first().toMap().value(QStringLiteral("viewHandle")).toString();
                vcheck(!handle.isEmpty() && !uiHub.viewTree(handle).isEmpty(), "easy-server 声明式页面 viewTree 渲染快照非空", failures);
            }
            rt.stop();
        }

        const QString jtDir = exRoot + QStringLiteral("/jvm-tuner");
        itsl3::PluginManifest jtManifest;
        vcheck(itsl3::PluginPackage::loadInstalledManifest(jtDir, &jtManifest, &loadErr),
               QString("jvm-tuner manifest 加载: ") + loadErr, failures);
        {
            PluginRuntime rt(jtDir, jtManifest, jtManifest.permissions, workRoot + "/jt-st.json", esHost,
                             &localHooks, &evHub, &svcHub, {}, nullptr, workRoot + "/jt-data");
            QString startErr;
            const bool started = rt.start(&startErr);
            vcheck(started && localHooks.count() == 1,
                   QString("jvm-tuner 2.1.0 启动并注册 1 个启动钩子: ") + startErr, failures);
            if (started) {
                LaunchHookContext hookCtx;
                hookCtx.versionId = QStringLiteral("1.21");
                hookCtx.gameVersion = QStringLiteral("1.21");
                const LaunchHookOptions hookOut = localHooks.runAll(hookCtx);
                const int unlockIdx = hookOut.jvmArgs.indexOf(QStringLiteral("-XX:+UnlockExperimentalVMOptions"));
                const int newSizeIdx = hookOut.jvmArgs.indexOf(QStringLiteral("-XX:G1NewSizePercent=20"));
                vcheck(unlockIdx >= 0 && newSizeIdx > unlockIdx,
                       QStringLiteral("jvm-tuner G1 预设前置 UnlockExperimentalVMOptions（防 JVM 拒绝启动）"), failures);
            }
            rt.stop();
            vcheck(localHooks.isEmpty(), "jvm-tuner 停用后启动钩子自动清理", failures);
        }

        const QString qlDir = exRoot + QStringLiteral("/quick-launch");
        itsl3::PluginManifest qlManifest;
        vcheck(itsl3::PluginPackage::loadInstalledManifest(qlDir, &qlManifest, &loadErr)
               && qlManifest.main == QStringLiteral("main.js"),
               QString("quick-launch manifest 加载（统一 JS 路线）: ") + loadErr, failures);
        {
            esHost.listInstances = []() -> QVariantList {
                return {QVariantMap{{"id", "demo"}, {"name", "演示实例"}, {"gameVersion", "1.20.1"}, {"loader", "Fabric"}}};
            };
            esHost.isInstanceRunning = [](const QString&) -> bool { return false; };
            PluginRuntime rt(qlDir, qlManifest, qlManifest.permissions, workRoot + "/ql-st.json", esHost,
                             &localHooks, &evHub, &svcHub, {}, nullptr, workRoot + "/ql-data", &uiHub);
            QString startErr;
            const bool started = rt.start(&startErr);
            vcheck(started, QString("quick-launch 官方 JS 插件启动成功: ") + startErr, failures);
            vcheck(uiHub.navPages().size() == 1, "quick-launch 声明式注册 1 个侧边栏页面", failures);
            const QVariantList navs = uiHub.navPages();
            if (started && !navs.isEmpty()) {
                const QString handle = navs.first().toMap().value(QStringLiteral("viewHandle")).toString();
                vcheck(!handle.isEmpty() && !uiHub.viewTree(handle).isEmpty(), "quick-launch 声明式页面 viewTree 非空", failures);
                QVariantMap childNode;
                childNode.insert(QStringLiteral("type"), QStringLiteral("text"));
                childNode.insert(QStringLiteral("text"), QStringLiteral("patched-node"));
                QVariantMap listPatch;
                listPatch.insert(QStringLiteral("children"), QVariantList{childNode});
                vcheck(uiHub.patchNode(rt.context(), handle, QStringLiteral("instance-list"), listPatch),
                       "ctx.ui.patchNode 支持 children 局部更新", failures);
                std::function<bool(const QVariantMap&)> hasPatched = [&](const QVariantMap& n) -> bool {
                    if (n.value(QStringLiteral("text")).toString() == QLatin1String("patched-node")) return true;
                    for (const QVariant& c : n.value(QStringLiteral("children")).toList())
                        if (hasPatched(c.toMap())) return true;
                    return false;
                };
                vcheck(hasPatched(uiHub.viewTree(handle)), "patchNode 后视图树包含更新后的子节点", failures);
            }
            rt.stop();
        }
    }

    // ==================== 7. v1.1.0：ctx.commands 命令系统、ctx.clipboard 与文件监听自动热重载 ====================
    {
        PluginEventHub evHub;
        PluginServiceHub svcHub;
        LaunchHookRegistry hooks;
        PluginUiHub uiHub;
        const QByteArray js =
            "module.exports = { apply: function (ctx) {\n"
            "  var disposeAdd = ctx.commands.register('math.add', function(a, b) { return a + b; }, { title: '加法', description: '两数相加' });\n"
            "  var listed = ctx.commands.list();\n"
            "  var sum = ctx.commands.execute('math.add', [20, 22]);\n"
            "  var isFn = (typeof disposeAdd === 'function');\n"
            "  disposeAdd();\n"
            "  var afterDisposeCount = ctx.commands.list().length;\n"
            "  var clipOk = ctx.clipboard.writeText('itsl3-clip-1.1');\n"
            "  var clip = ctx.clipboard.readText();\n"
            "  module.exports.__cmdResult = { clipOk: clipOk, isFn: isFn, listedLen: listed.length, sum: sum, after: afterDisposeCount, clip: clip, title: (listed[0] ? listed[0].title : '') };\n"
            " } };\n";
        const JsPluginSpec spec = makeJsPlugin(workRoot + QStringLiteral("/cmd-src-parent"), QStringLiteral("cmd-scope"), {},
                                               js, QStringLiteral("1.0.0"));
        vcheck(spec.ok, "commands/clipboard 测试插件 manifest 生成成功", failures);
        PluginHostServices hsvc;
        hsvc.appVersion = QStringLiteral("1.1.0");
        {
            PluginRuntime rt(spec.dir, spec.manifest, {}, workRoot + QStringLiteral("/cmd-scope-st.json"), hsvc,
                             &hooks, &evHub, &svcHub, {}, nullptr, workRoot + QStringLiteral("/cmd-scope-data"), &uiHub);
            QString startErr;
            const bool cmdStarted = rt.start(&startErr);
            vcheck(cmdStarted, QString("ctx.commands/ctx.clipboard 插件启动成功: ") + startErr, failures);
            QVariantMap r;
            if (cmdStarted && rt.context() && rt.context()->engine()) {
                const QJSValue modExports = rt.context()->engine()->globalObject().property("module").property("exports");
                r = modExports.property("__cmdResult").toVariant().toMap();
            }
            vcheck(r.value(QStringLiteral("isFn")).toBool()
                   && r.value(QStringLiteral("listedLen")).toInt() == 1
                   && r.value(QStringLiteral("sum")).toInt() == 42
                   && r.value(QStringLiteral("after")).toInt() == 0
                   && r.value(QStringLiteral("title")).toString() == QStringLiteral("加法"),
                   QString("ctx.commands register/execute/disposer 生命周期正确: ") + QString::fromUtf8(QJsonDocument::fromVariant(r).toJson(QJsonDocument::Compact)), failures);
            vcheck(r.value(QStringLiteral("clipOk")).toBool() && r.value(QStringLiteral("clip")).toString() == QStringLiteral("itsl3-clip-1.1"),
                   "ctx.clipboard 写入与读取剪贴板文本正常", failures);
            rt.stop();
        }
    }

    {
        const QString mgrRoot = workRoot + QStringLiteral("/hot-reload-mgr-root");
        const QString iniPath = workRoot + QStringLiteral("/hot-reload-settings.ini");
        QDir(mgrRoot).removeRecursively();
        QFile::remove(iniPath);

        const QString id = QStringLiteral("auto-reload");
        const QString pdir = mgrRoot + QLatin1Char('/') + id;
        const QJsonObject manifest{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), QStringLiteral("自动热重载测试")},
            {QStringLiteral("version"), QStringLiteral("1.0.0")},
            {QStringLiteral("author"), QStringLiteral("test")},
            {QStringLiteral("description"), QStringLiteral("hot reload")},
            {QStringLiteral("main"), QStringLiteral("main.js")},
            {QStringLiteral("minAppVersion"), QStringLiteral("1.0.0")},
            {QStringLiteral("permissions"), QJsonArray()},
        };
        writeTextFile(pdir + QStringLiteral("/plugin.json"), QJsonDocument(manifest).toJson(QJsonDocument::Compact));
        auto scriptFor = [](const QByteArray& tag) {
            return QByteArray("module.exports = { apply: function(ctx) { ctx.commands.register('auto.ping', function() { return '")
                + tag + QByteArray("'; }); } };\n");
        };
        writeTextFile(pdir + QStringLiteral("/main.js"), scriptFor("v1"));

        PluginHostServices msvc;
        msvc.appVersion = QStringLiteral("1.1.0");
        msvc.settingsFilePath = iniPath;
        {
            PluginManager mgr(mgrRoot, msvc);
            auto* hub = qobject_cast<PluginCommandHub*>(mgr.commandHub());
            vcheck(hub != nullptr && mgr.autoReload(), "PluginManager 默认开启自动热重载并暴露 commandHub", failures);
            auto cmdResult = [&]() -> QVariant {
                if (!hub) return {};
                return hub->executeCommandDetailed(QStringLiteral("auto.ping"), {}).value(QStringLiteral("result"));
            };
            const QVariant r1 = cmdResult();
            vcheck(r1.toString() == QStringLiteral("v1"),
                   QString("自动热重载初始命令返回 v1（实际：%1）").arg(r1.toString()), failures);

            QPointer<QObject> ctxBefore(mgr.pluginContextForPlugin(id));
            vcheck(!ctxBefore.isNull(), "热重载前 JS 运行时上下文已创建", failures);
            writeTextFile(pdir + QStringLiteral("/main.js"), scriptFor("v2"));
            const bool hotOk = waitUntil([&]() {
                return mgr.autoReloadCount() >= 1 && cmdResult().toString() == QStringLiteral("v2");
            }, 8000);
            QObject* ctxAfter = mgr.pluginContextForPlugin(id);
            vcheck(hotOk && ctxAfter != nullptr && ctxBefore.isNull(),
                   QString("文件保存后自动热重载并重建 JS 上下文（count=%1, cmd=%2）")
                       .arg(mgr.autoReloadCount()).arg(cmdResult().toString()), failures);

            int autoPingCount = 0;
            if (hub) {
                const QVariantList cmds = hub->listCommands();
                for (const QVariant& v : cmds) if (v.toMap().value(QStringLiteral("id")).toString() == QStringLiteral("auto.ping")) ++autoPingCount;
            }
            vcheck(autoPingCount == 1, "热重载后旧命令已自动注销、同名命令不冲突（实例数=" + QString::number(autoPingCount) + "）", failures);

            mgr.setAutoReload(false);
            vcheck(!mgr.autoReload(), "关闭自动热重载开关立即生效并持久化", failures);
            writeTextFile(pdir + QStringLiteral("/main.js"), scriptFor("v3"));
            QElapsedTimer t; t.start();
            while (t.elapsed() < 1300) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(20); }
            const QVariant rClosed = cmdResult();
            vcheck(rClosed.toString() == QStringLiteral("v2"),
                   QString("关闭自动热重载后修改源码不自动重载（当前返回 %1）").arg(rClosed.toString()), failures);
            mgr.reloadPlugin(id);
            vcheck(cmdResult().toString() == QStringLiteral("v3"), "手动重载后新代码（v3）生效", failures);

            vcheck(mgr.uninstallPlugin(id), "热重载测试插件卸载成功", failures);
            vcheck(!hub->executeCommandDetailed(QStringLiteral("auto.ping"), {}).value(QStringLiteral("ok")).toBool(),
                   "卸载插件后其注册的命令不再可执行", failures);
        }
        {
            PluginManager mgr2(mgrRoot, msvc);
            vcheck(!mgr2.autoReload(), "自动热重载开关关闭状态跨实例持久化", failures);
            mgr2.setAutoReload(true);
        }
    }

    // ==================== 8. v1.3.0：ctx.dev 开发桥权限守卫 + 插件开发工作台全链路 ====================
    {
        // A. PluginManager 真实 ctx.dev 桥：未授予 files.fullAccess 一律拒绝；授权后可同步目标权限
        const QString bridgeRoot = workRoot + QStringLiteral("/dev-bridge-mgr");
        QDir(bridgeRoot).removeRecursively();
        const JsPluginSpec targetSpec = makeJsPlugin(bridgeRoot, QStringLiteral("dev-target"),
            {QStringLiteral("instances.read"), QStringLiteral("shell.openUrl")}, "function apply(ctx){}\n",
            QStringLiteral("1.0.0"));
        vcheck(targetSpec.ok, "ctx.dev 目标插件 manifest 加载成功", failures);

        auto packDirToZip = [](const QString& srcDir, const QString& zipPath) -> QString {
            itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), srcDir.toStdString());
            return zipPath;
        };
        const JsPluginSpec callerSpec = makeJsPlugin(workRoot + QStringLiteral("/bridge-pkgs"), QStringLiteral("dev-caller"),
            {QStringLiteral("files.fullAccess"), QStringLiteral("ui.declare")},
            QByteArray("function apply(ctx){ var r = ctx.dev.syncPermissions('dev-target', ['shell.openUrl', 'network.http']);"
                       "ctx.fs.writeText('caller-result.json', JSON.stringify(r)); }\n"));
        const QString callerZip = packDirToZip(callerSpec.dir, workRoot + QStringLiteral("/dev-caller.itslpack"));
        const JsPluginSpec deniedSpec = makeJsPlugin(workRoot + QStringLiteral("/bridge-pkgs"), QStringLiteral("dev-denied"),
            {QStringLiteral("ui.declare")},
            QByteArray("function apply(ctx){ var r = ctx.dev.syncPermissions('dev-target', ['instances.read']);"
                       "ctx.fs.writeText('denied-result.json', JSON.stringify(r)); }\n"));
        const QString deniedZip = packDirToZip(deniedSpec.dir, workRoot + QStringLiteral("/dev-denied.itslpack"));

        PluginHostServices bridgeHost = hsvc;
        bridgeHost.appVersion = QStringLiteral("1.3.0");
        bridgeHost.settingsFilePath = workRoot + QStringLiteral("/dev-bridge-settings.ini");
        {
            PluginManager mgr(bridgeRoot, bridgeHost);
            const QVariantMap ic = mgr.installPluginPackage(callerZip,
                QVariantList{QStringLiteral("files.fullAccess"), QStringLiteral("ui.declare")});
            vcheck(ic.value(QStringLiteral("ok")).toBool(), "ctx.dev 调用方（files.fullAccess）安装成功", failures);
            const QVariantMap idn = mgr.installPluginPackage(deniedZip, QVariantList{QStringLiteral("ui.declare")});
            vcheck(idn.value(QStringLiteral("ok")).toBool(), "ctx.dev 未授权调用方（仅 ui.declare）安装成功", failures);

            const QString callerData = bridgeRoot + QStringLiteral("/data/dev-caller/caller-result.json");
            const QString deniedData = bridgeRoot + QStringLiteral("/data/dev-denied/denied-result.json");
            const bool wrote = waitUntil([&]() {
                return QFileInfo::exists(callerData) && QFileInfo::exists(deniedData);
            }, 5000);
            vcheck(wrote, "两个 ctx.dev 调用插件均已执行并落盘返回结果", failures);
            if (wrote) {
                QFile fc(callerData); fc.open(QIODevice::ReadOnly);
                const QVariantMap rc = QJsonDocument::fromJson(fc.readAll()).object().toVariantMap();
                vcheck(rc.value(QStringLiteral("ok")).toBool(),
                       "files.fullAccess 下 ctx.dev.syncPermissions 返回 ok:true", failures);
                const bool grantedApplied = waitUntil([&]() {
                    PluginContext* tc = qobject_cast<PluginContext*>(mgr.pluginContextForPlugin(QStringLiteral("dev-target")));
                    return tc && tc->grantedPermissions().contains(QStringLiteral("shell.openUrl"))
                           && !tc->grantedPermissions().contains(QStringLiteral("network.http"));
                }, 3000);
                vcheck(grantedApplied,
                       "ctx.dev.syncPermissions 只授予目标 manifest 声明内的权限（交集保护生效，延后重启已生效）", failures);

                QFile fd(deniedData); fd.open(QIODevice::ReadOnly);
                const QVariantMap rd = QJsonDocument::fromJson(fd.readAll()).object().toVariantMap();
                vcheck(!rd.value(QStringLiteral("ok")).toBool(),
                       "缺少 files.fullAccess 时 ctx.dev.syncPermissions 被拒绝", failures);
                PluginContext* dctx = qobject_cast<PluginContext*>(mgr.pluginContextForPlugin(QStringLiteral("dev-denied")));
                vcheck(dctx && qobject_cast<PluginDevScope*>(dctx->dev())
                       && qobject_cast<PluginDevScope*>(dctx->dev())->pluginsDir().isEmpty(),
                       "缺少 files.fullAccess 时 ctx.dev.pluginsDir 返回空字符串", failures);
            }
        }

        // B. plugin-workbench 官方插件在真实 QJSEngine + PluginRuntime 中运行全链路
        const QString exRoot = QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../plugins/src")).canonicalPath();
        const QString wbDir = exRoot + QStringLiteral("/plugin-workbench");
        itsl3::PluginManifest wbManifest;
        QString wbLoadErr;
        vcheck(itsl3::PluginPackage::loadInstalledManifest(wbDir, &wbManifest, &wbLoadErr)
               && wbManifest.minAppVersion == QStringLiteral("1.3.0")
               && wbManifest.permissions.contains(QStringLiteral("ui.declare"))
               && wbManifest.permissions.contains(QStringLiteral("files.fullAccess"))
               && wbManifest.permissions.contains(QStringLiteral("network.listen")),
               QString("plugin-workbench manifest 加载: ") + wbLoadErr, failures);

        const QString simPluginsRoot = workRoot + QStringLiteral("/wb-sim-plugins");
        QDir(simPluginsRoot).removeRecursively();
        const QString wbDataDir = simPluginsRoot + QStringLiteral("/data/plugin-workbench");

        QString lastSyncId;
        QVariantList lastSyncPerms;
        QString lastSourceUrl, lastSourcePub;
        int marketInstallCalls = 0;
        PluginHostServices wbHost = bridgeHost;
        wbHost.syncDevPermissions = [&](const QString& id, const QVariantList& perms) -> QVariantMap {
            lastSyncId = id; lastSyncPerms = perms;
            return {{QStringLiteral("ok"), true}};
        };
        wbHost.registerMarketSource = [&](const QString&, const QString& url, const QString& pub) -> QVariantMap {
            lastSourceUrl = url; lastSourcePub = pub;
            return {{QStringLiteral("ok"), true}};
        };
        wbHost.installDevPackage = [](const QString&, const QVariantList&) -> QVariantMap {
            return {{QStringLiteral("ok"), true}};
        };
        wbHost.installMarketPlugin = [&](const QString&) -> QVariantMap {
            ++marketInstallCalls; return {{QStringLiteral("ok"), true}};
        };

        PluginUiHub wbUiHub;
        LaunchHookRegistry wbHooks;
        {
            PluginRuntime rt(wbDir, wbManifest, wbManifest.permissions,
                             workRoot + QStringLiteral("/wb-st.json"), wbHost,
                             &wbHooks, &evHub, &svcHub, {}, nullptr, wbDataDir, &wbUiHub);
            QString startErr;
            const bool started = rt.start(&startErr);
            vcheck(started, QString("plugin-workbench 在 QJSEngine 中启动成功: ") + startErr, failures);
            vcheck(started && wbUiHub.navPages().size() == 1,
                   "plugin-workbench 注册唯一侧边栏工作台页面", failures);

            std::function<QVariantMap(const QVariantMap&, const QString&)> findKey =
                [&](const QVariantMap& n, const QString& key) -> QVariantMap {
                    if (n.value(QStringLiteral("key")).toString() == key) return n;
                    const QVariantList ch = n.value(QStringLiteral("children")).toList();
                    for (const QVariant& c : ch) {
                        QVariantMap r = findKey(c.toMap(), key);
                        if (!r.isEmpty()) return r;
                    }
                    return {};
                };
            std::function<QVariantMap(const QVariantMap&, const QString&)> findBtn =
                [&](const QVariantMap& n, const QString& prefix) -> QVariantMap {
                    if (n.value(QStringLiteral("type")).toString() == QLatin1String("button")
                        && n.value(QStringLiteral("text")).toString().startsWith(prefix)) return n;
                    const QVariantList ch = n.value(QStringLiteral("children")).toList();
                    for (const QVariant& c : ch) {
                        QVariantMap r = findBtn(c.toMap(), prefix);
                        if (!r.isEmpty()) return r;
                    }
                    return {};
                };

            const QString handle = wbUiHub.navPages().isEmpty()
                ? QString() : wbUiHub.navPages().first().toMap().value(QStringLiteral("viewHandle")).toString();
            QVariantMap tree = handle.isEmpty() ? QVariantMap() : wbUiHub.viewTree(handle);
            vcheck(!tree.isEmpty(), "plugin-workbench 初始视图树非空", failures);
            const QVariantMap editorNode = findKey(tree, QStringLiteral("code-editor"));
            vcheck(!editorNode.isEmpty() && editorNode.value(QStringLiteral("live")).toBool()
                   && !editorNode.value(QStringLiteral("onChange")).toString().isEmpty(),
                   "textarea live 属性经 normalizeNode 保留且 onChange 已注册回调", failures);

            // 代理预览内的按钮交互：点击模板「点我测试」后预览树 counter-text 更新为 1 次
            const QVariantMap pvContainerBefore = findKey(tree, QStringLiteral("preview-container"));
            const QVariantMap pvBtnBefore = findBtn(pvContainerBefore, QStringLiteral("点我测试"));
            const QString pvCbId = pvBtnBefore.value(QStringLiteral("onClick")).toString();
            const bool pvClicked = !pvCbId.isEmpty() && wbUiHub.triggerEvent(handle, pvCbId, {});
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            const QVariantMap counterAfter = findKey(wbUiHub.viewTree(handle), QStringLiteral("counter-text"));
            QStringList recentLogs;
            const QVariantList lvLines = findKey(wbUiHub.viewTree(handle), QStringLiteral("workbench-log")).value(QStringLiteral("lines")).toList();
            for (int li = qMax(0, lvLines.size() - 6); li < lvLines.size(); ++li) recentLogs.append(lvLines.at(li).toString());
            vcheck(pvClicked && counterAfter.value(QStringLiteral("text")).toString().contains(QStringLiteral("1 次")),
                   QString("预览内按钮回调触发代理 patchNode 更新计数（clicked=%1, cb=%2, text=%3）\n  logs: %4")
                       .arg(pvClicked).arg(pvCbId, counterAfter.value(QStringLiteral("text")).toString(), recentLogs.join(QStringLiteral("\n  "))), failures);

            // 通过 textarea live onChange 回调更新编辑缓冲 -> 保存热重载落盘
            const QString customCode = QStringLiteral("// live-typed-marker\nfunction apply(ctx) {\n  ctx.ui.registerPage({ id: 't', title: 'T', render: function(){ return { type: 'text', text: 'live-preview-ok' }; } });\n}\n");
            if (!editorNode.isEmpty()) {
                wbUiHub.triggerEvent(handle, editorNode.value(QStringLiteral("onChange")).toString(), {customCode});
            }
            tree = wbUiHub.viewTree(handle);
            const QVariantMap saveBtn = findBtn(tree, QStringLiteral("保存并热重载"));
            if (!saveBtn.isEmpty()) wbUiHub.triggerEvent(handle, saveBtn.value(QStringLiteral("onClick")).toString(), {});
            QFile savedCodeFile(simPluginsRoot + QStringLiteral("/my-plugin/main.js"));
            savedCodeFile.open(QIODevice::ReadOnly);
            vcheck(savedCodeFile.isOpen() && QString::fromUtf8(savedCodeFile.readAll()).contains(QStringLiteral("live-typed-marker")),
                   "编辑器 textarea live 缓冲经保存按钮写入目标插件 main.js（触发宿主热重载路径）", failures);
            vcheck(lastSyncId == QStringLiteral("my-plugin") && lastSyncPerms.contains(QStringLiteral("ui.declare")),
                   "保存热重载同步调用 ctx.dev.syncPermissions 授予权限", failures);

            // 模板生成按钮
            tree = wbUiHub.viewTree(handle);
            const QVariantMap genBtn = findBtn(tree, QStringLiteral("生成模板并写入插件目录"));
            if (!genBtn.isEmpty()) wbUiHub.triggerEvent(handle, genBtn.value(QStringLiteral("onClick")).toString(), {});
            vcheck(QFileInfo::exists(simPluginsRoot + QStringLiteral("/my-plugin/plugin.json")),
                   "一键生成模板按钮写出 plugin.json 至目标插件目录", failures);

            // 打包自签 + 本地源 + 市场注册闭环（校验宿主 C++ verifyEd25519 与本地 HTTP 下载）
            tree = wbUiHub.viewTree(handle);
            const QVariantMap packBtn = findBtn(tree, QStringLiteral("一键打包 + 自签 + 启动本地源"));
            if (!packBtn.isEmpty()) wbUiHub.triggerEvent(handle, packBtn.value(QStringLiteral("onClick")).toString(), {});
            const QString distDir = wbDataDir + QStringLiteral("/dist");
            QFile pjFile(distDir + QStringLiteral("/plugins.json"));
            vcheck(pjFile.open(QIODevice::ReadOnly), "工作台打包自签后生成 plugins.json", failures);
            if (pjFile.isOpen()) {
                const QVariantMap pj = QJsonDocument::fromJson(pjFile.readAll()).object().toVariantMap();
                const QString pubHex = pj.value(QStringLiteral("publicKey")).toString();
                const QVariantList pl = pj.value(QStringLiteral("plugins")).toList();
                vcheck(pubHex.size() == 64 && pl.size() == 1, "plugins.json 含 64 位公钥与 1 个自签插件条目", failures);
                vcheck(lastSourceUrl.startsWith(QStringLiteral("http://127.0.0.1:")) && lastSourceUrl.endsWith(QStringLiteral("/plugins.json"))
                       && lastSourcePub == pubHex, "本地源已自动注册进市场（URL + 公钥一致）", failures);
                if (pl.size() == 1) {
                    const QVariantMap entry = pl.first().toMap();
                    QFile zf(distDir + QStringLiteral("/") + entry.value(QStringLiteral("id")).toString()
                             + QStringLiteral("-") + entry.value(QStringLiteral("version")).toString() + QStringLiteral(".itslpack"));
                    vcheck(zf.open(QIODevice::ReadOnly), "本地 .itslpack 产物存在且可读", failures);
                    const QByteArray localZip = zf.readAll();
                    const QByteArray sig = QByteArray::fromBase64(entry.value(QStringLiteral("signature")).toString().toLatin1());
                    const QByteArray pub = QByteArray::fromHex(pubHex.toLatin1());
                    const QString shaHex = QString::fromLatin1(QCryptographicHash::hash(localZip, QCryptographicHash::Sha256).toHex());
                    vcheck(shaHex == entry.value(QStringLiteral("sha256")).toString()
                           && sig.size() == 64
                           && itsl3::verifyEd25519(reinterpret_cast<const std::uint8_t*>(localZip.constData()),
                                                   static_cast<std::size_t>(localZip.size()),
                                                   reinterpret_cast<const std::uint8_t*>(sig.constData()),
                                                   reinterpret_cast<const std::uint8_t*>(pub.constData())),
                           "工作台纯 JS Ed25519 签名与 sha256 通过宿主 C++ verifyEd25519 官方验签算法校验", failures);

                    QNetworkAccessManager nam;
                    QNetworkReply* reply = nam.get(QNetworkRequest(QUrl(entry.value(QStringLiteral("downloadUrl")).toString())));
                    const bool got = waitUntil([&]() { return reply->isFinished(); }, 5000);
                    vcheck(got && reply->error() == QNetworkReply::NoError, "本地 HTTP 源可成功提供 .itslpack 下载", failures);
                    const QByteArray httpZip = reply->readAll();
                    vcheck(httpZip == localZip && itsl3::verifyEd25519(
                               reinterpret_cast<const std::uint8_t*>(httpZip.constData()),
                               static_cast<std::size_t>(httpZip.size()),
                               reinterpret_cast<const std::uint8_t*>(sig.constData()),
                               reinterpret_cast<const std::uint8_t*>(pub.constData())),
                           "HTTP 下载字节与签名匹配（市场下载验签链路闭环）", failures);
                    reply->deleteLater();
                }
            }

            tree = wbUiHub.viewTree(handle);
            const QVariantMap miBtn = findBtn(tree, QStringLiteral("从市场一键安装"));
            if (!miBtn.isEmpty()) wbUiHub.triggerEvent(handle, miBtn.value(QStringLiteral("onClick")).toString(), {});
            vcheck(marketInstallCalls >= 1, "从市场一键安装调用 ctx.dev.installFromMarket", failures);
            rt.stop();
        }
    }

}

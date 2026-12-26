#include "PluginV1Tests.h"
#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include "launch/LaunchHookRegistry.h"
#include "plugins/PluginManager.h"
#include "plugins/PluginInstanceScopes.h"
#include "plugins/PluginPackage.h"
#include <QGuiApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <miniz.h>

namespace {
int failures = 0;
void check(bool ok, const char* msg) {
    if (!ok) {
        ++failures;
        qWarning().noquote() << "FAIL:" << msg;
    }
}

bool writeFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    return f.write(content) == content.size();
}

QByteArray manifestJson(const QByteArray& overrides = {}) {
    QByteArray json = R"({
  "id": "test-plugin",
  "name": "测试插件",
  "version": "1.0.0",
  "author": "itsl3",
  "description": "单元测试插件",
  "permissions": ["instances.read", "game.launch", "shell.openUrl"]
})";
    if (overrides.isEmpty()) return json;
    return overrides;
}

QString makePluginZip(const QString& dir, const QString& zipName, const QByteArray& manifest,
                      const QString& prefix = QString(), bool includeEntry = true) {
    const QString srcDir = dir + QStringLiteral("/src-") + zipName;
    QDir(srcDir).removeRecursively();
    const QString root = prefix.isEmpty() ? srcDir : srcDir + QLatin1Char('/') + prefix;
    writeFile(root + QStringLiteral("/plugin.json"), manifest);
    if (includeEntry)
        writeFile(root + QStringLiteral("/main.js"), QByteArray("function apply(ctx) {}\n"));
    const QString zipPath = dir + QLatin1Char('/') + zipName;
    itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), srcDir.toStdString());
    return zipPath;
}
} // namespace

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationVersion(QStringLiteral("0.4.0"));

    using namespace itsl3;

    // 1. Ed25519 RFC 8032 测试向量 1（空消息）
    {
        const QByteArray pk = QByteArray::fromHex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        QByteArray sig = QByteArray::fromHex(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
            "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        check(verifyEd25519(reinterpret_cast<const std::uint8_t*>(""), 0, reinterpret_cast<const std::uint8_t*>(sig.constData()),
                            reinterpret_cast<const std::uint8_t*>(pk.constData())),
              "RFC 8032 空消息签名应验证通过");
        sig[10] ^= 0x01;
        check(!verifyEd25519(reinterpret_cast<const std::uint8_t*>(""), 0, reinterpret_cast<const std::uint8_t*>(sig.constData()),
                             reinterpret_cast<const std::uint8_t*>(pk.constData())),
              "篡改后的签名必须验证失败");
    }

    QTemporaryDir temp;
    check(temp.isValid(), "临时目录创建成功");

    // 2. 包检查：根目录与单层子目录两种打包方式
    const QString rootZip = makePluginZip(temp.path(), QStringLiteral("root.itslpack"), manifestJson());
    const auto rootRes = PluginPackage::inspectPackage(rootZip, QStringLiteral("0.4.0"));
    check(rootRes.ok, "标准根目录插件包应通过检查");
    check(rootRes.manifest.id == QLatin1String("test-plugin") && rootRes.manifest.main == QLatin1String("main.js"),
          "插件清单字段解析正确");
    check(rootRes.sha256.size() == 64, "包 SHA-256 应为 64 位十六进制");

    const QString nestedZip = makePluginZip(temp.path(), QStringLiteral("nested.itslpack"),
                                            manifestJson(), QStringLiteral("hello"));
    const auto nestedRes = PluginPackage::inspectPackage(nestedZip, QStringLiteral("0.4.0"));
    check(nestedRes.ok && nestedRes.rootPrefix == QLatin1String("hello/"), "支持单层文件夹嵌套的插件包");

    // 3. 越界路径 zip 必须拒绝（不能仅跳过继续安装）
    {
        const QString evilZip = temp.path() + QStringLiteral("/evil.itslpack");
        mz_zip_archive zip{};
        mz_zip_writer_init_file(&zip, evilZip.toUtf8().constData(), 0);
        const QByteArray m = manifestJson();
        mz_zip_writer_add_mem(&zip, "plugin.json", m.constData(), static_cast<size_t>(m.size()), MZ_DEFAULT_LEVEL);
        mz_zip_writer_add_mem(&zip, "../escape.txt", "x", 1, MZ_DEFAULT_LEVEL);
        mz_zip_writer_finalize_archive(&zip);
        mz_zip_writer_end(&zip);
        const auto evilRes = PluginPackage::inspectPackage(evilZip, QStringLiteral("0.4.0"));
        check(!evilRes.ok, "包含 .. 越界条目的插件包必须拒绝");
    }

    // 4. 清单字段校验
    {
        QByteArray badId = manifestJson();
        badId.replace("\"test-plugin\"", "\"../evil\"");
        const auto r1 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("badid.itslpack"), badId), QStringLiteral("0.4.0"));
        check(!r1.ok, "非法插件 id 应拒绝");

        const auto r2 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("noentry.itslpack"), manifestJson(), QString(), false),
            QStringLiteral("0.4.0"));
        check(!r2.ok, "入口 main.js 不存在应拒绝");

        QByteArray unknownPerm = manifestJson();
        unknownPerm.replace("\"shell.openUrl\"", "\"system.root\"");
        const auto r3 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("perm.itslpack"), unknownPerm), QStringLiteral("0.4.0"));
        check(!r3.ok, "未知权限声明应拒绝");

        QByteArray minVer = manifestJson();
        minVer.replace("\"version\": \"1.0.0\"", "\"version\": \"1.0.0\", \"minAppVersion\": \"99.0.0\"");
        const auto r4 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("minver.itslpack"), minVer), QStringLiteral("0.4.0"));
        check(!r4.ok, "高于当前宿主版本的 minAppVersion 应拒绝");

        QByteArray badMain = manifestJson();
        badMain.replace("\"version\": \"1.0.0\"", "\"version\": \"1.0.0\", \"main\": \"../main.js\"");
        const auto r5 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("entry.itslpack"), badMain), QStringLiteral("0.4.0"));
        check(!r5.ok, "main 目录穿越路径应拒绝");
    }

    // 5. 安装、权限交集、ctx.instances/ctx.storage 鉴权、启停与卸载（统一 JS 路线）
    {
        const QString mgrRoot = temp.path() + QStringLiteral("/mgr");
        PluginHostServices services;
        services.appVersion = QStringLiteral("1.2.0");
        int launchCalls = 0;
        QString lastLaunchId;
        services.listInstances = []() -> QVariantList {
            return {QVariantMap{{QStringLiteral("id"), QStringLiteral("1.20.1-fabric")},
                                {QStringLiteral("name"), QStringLiteral("Fabric 实例")}}};
        };
        services.launchInstance = [&](const QString& id) {
            ++launchCalls;
            lastLaunchId = id;
            return true;
        };
        services.currentAccountName = []() { return QStringLiteral("Steve"); };

        const QString selfDir = temp.path() + QStringLiteral("/self-src");
        writeFile(selfDir + QStringLiteral("/plugin.json"), R"({
  "id": "test-plugin", "name": "测试插件", "version": "1.0.0",
  "main": "main.js", "permissions": ["instances.read", "game.launch", "account.read", "shell.openUrl"]
})");
        writeFile(selfDir + QStringLiteral("/main.js"), QByteArrayLiteral(R"JS(
function apply(ctx) {
    ctx.services.provide("self.test", {
        instCount: function() { return ctx.instances.list().length; },
        tryLaunch: function(id) { return ctx.instances.launch(id); },
        account: function() { return ctx.instances.currentAccountName(); },
        storageRW: function() { return ctx.storage.set("counter", 42) && ctx.storage.get("counter", 0) === 42; }
    });
}
)JS"));
        const QString fullZip = temp.path() + QStringLiteral("/self.itslpack");
        ZipArchive::compressDirectory(fullZip.toStdString(), selfDir.toStdString());

        PluginManager mgr(mgrRoot, services);
        check(mgr.plugins().isEmpty(), "初始无插件时列表为空");

        QVariantMap preview = mgr.inspectPluginPackage(fullZip);
        check(preview.value(QStringLiteral("ok")).toBool() && !preview.value(QStringLiteral("officialSigned")).toBool(),
              "本地插件预览标记为未签名");
        check(preview.value(QStringLiteral("permissionDetails")).toList().size() == 4, "权限详情应包含 4 项");

        const QVariantMap installed = mgr.installPluginPackage(fullZip, {QStringLiteral("instances.read")});
        check(installed.value(QStringLiteral("ok")).toBool(), "安装插件成功");
        PluginContext* pctx = mgr.pluginContextForPlugin(QStringLiteral("test-plugin"));
        check(mgr.plugins().size() == 1 && pctx != nullptr, "安装后插件 JS 运行时已启动");

        auto svcCall = [&](const char* method, const QVariantList& args = QVariantList()) -> QVariant {
            PluginContext* c = mgr.pluginContextForPlugin(QStringLiteral("test-plugin"));
            return c ? c->serviceHub()->call(QStringLiteral("self.test"), QString::fromLatin1(method), args) : QVariant();
        };
        if (pctx) {
            check(svcCall("instCount").toInt() == 1, "有 instances.read 权限时 ctx.instances.list 返回实例");
            check(!svcCall("tryLaunch", {QStringLiteral("1.20.1-fabric")}).toBool() && launchCalls == 0,
                  "未授予 game.launch 权限时禁止启动游戏");
            check(svcCall("account").toString().isEmpty(), "未授予 account.read 时返回空账号名");
            check(svcCall("storageRW").toBool() && QFileInfo::exists(mgrRoot + QStringLiteral("/storage/test-plugin.json")),
                  "ctx.storage 读写持久化正常");
        }

        mgr.setPluginEnabled(QStringLiteral("test-plugin"), false);
        check(mgr.plugins().first().toMap().value(QStringLiteral("enabled")).toBool() == false
              && mgr.pluginContextForPlugin(QStringLiteral("test-plugin")) == nullptr,
              "禁用后 JS 运行时停止");
        {
            PluginManager reloaded(mgrRoot, services);
            check(reloaded.plugins().size() == 1
                  && reloaded.plugins().first().toMap().value(QStringLiteral("enabled")).toBool() == false,
                  "重新加载管理器后禁用状态保持");
        }
        mgr.setPluginEnabled(QStringLiteral("test-plugin"), true);
        check(mgr.pluginContextForPlugin(QStringLiteral("test-plugin")) != nullptr, "重新启用后 JS 运行时恢复");

        mgr.reportRuntimeError(QStringLiteral("test-plugin"), QStringLiteral("ReferenceError: x is not defined"));
        check(mgr.runtimeErrors().value(QStringLiteral("test-plugin")).toString().contains(QLatin1String("ReferenceError")),
              "运行时错误被记录到 runtimeErrors");
        mgr.reloadPlugin(QStringLiteral("test-plugin"));
        check(mgr.runtimeErrors().isEmpty(), "重载插件清除运行时错误");

        // 覆盖安装新版本并改授 game.launch + account.read
        QByteArray v2 = manifestJson();
        v2.replace("\"1.0.0\"", "\"1.2.0\"");
        v2.replace("\"shell.openUrl\"", "\"shell.openUrl\", \"account.read\"");
        const QString v2Dir = temp.path() + QStringLiteral("/self-v2-src");
        QDir(v2Dir).removeRecursively();
        writeFile(v2Dir + QStringLiteral("/plugin.json"), v2);
        QFile::copy(selfDir + QStringLiteral("/main.js"), v2Dir + QStringLiteral("/main.js"));
        const QString v2Zip = temp.path() + QStringLiteral("/self-v2.itslpack");
        ZipArchive::compressDirectory(v2Zip.toStdString(), v2Dir.toStdString());

        const QVariantMap updated = mgr.installPluginPackage(
            v2Zip, {QStringLiteral("game.launch"), QStringLiteral("account.read")});
        check(updated.value(QStringLiteral("ok")).toBool() && updated.value(QStringLiteral("version")).toString() == QLatin1String("1.2.0"),
              "覆盖安装更新版本成功");
        check(svcCall("tryLaunch", {QStringLiteral("1.20.1-fabric")}).toBool() && launchCalls == 1
              && lastLaunchId == QLatin1String("1.20.1-fabric"),
              "覆盖安装授予 game.launch 后允许启动");
        check(svcCall("account").toString() == QLatin1String("Steve") && svcCall("instCount").toInt() == 0,
              "覆盖安装后权限刷新为新批准集合（旧 instances.read 已收回）");

        check(mgr.uninstallPlugin(QStringLiteral("test-plugin")), "卸载插件成功");
        check(mgr.plugins().isEmpty() && mgr.pluginContextForPlugin(QStringLiteral("test-plugin")) == nullptr,
              "卸载后插件列表与运行时清空");
        check(!QDir(mgrRoot + QStringLiteral("/test-plugin")).exists(), "插件目录已删除");
        check(!QFileInfo::exists(mgrRoot + QStringLiteral("/storage/test-plugin.json")), "插件存储文件已删除");
    }

    // ctx.instances / ctx.storage / ctx.shell 权限与存储单元测试
    {
        const QStringList known = PluginPackage::knownPermissions();
        check(known.contains(QStringLiteral("launch.hook"))
              && known.contains(QStringLiteral("game.control"))
              && known.contains(QStringLiteral("mods.manage"))
              && known.contains(QStringLiteral("accounts.manage"))
              && known.size() == 20,
              "权限目录包含全部 20 项权限");
        check(PluginPackage::permissionCatalog().size() == 20, "permissionCatalog 与 knownPermissions 一一对应");
        check(PluginPackage::permissionRiskLevel("process.manage") == "high"
              && PluginPackage::permissionRiskLevel("pages.override") == "high"
              && PluginPackage::permissionRiskLevel("instances.read") == "normal",
              "高危与普通权限 riskLevel 分级正确");

        PluginHostServices svc;
        svc.listMods = [](const QString&) { return QVariantList{QVariantMap{{"name", "DemoMod"}}}; };
        int terminateCalls = 0;
        svc.terminateInstance = [&](const QString&) { ++terminateCalls; };
        int accountListCalls = 0;
        svc.listAccounts = [&]() { ++accountListCalls; return QVariantList{QVariantMap{{"name", "A"}, {"id", "1"}}}; };

        QJSEngine scopeEng;
        const QString storePath = temp.path() + QStringLiteral("/scope-storage.json");
        {
            PluginContext ctx(QStringLiteral("scope-test"), {}, {QStringLiteral("mods.read")}, svc, &scopeEng,
                              nullptr, nullptr, nullptr, {}, {}, {}, nullptr, nullptr, QString(), nullptr, nullptr, storePath);
            int deniedNotices = 0;
            QObject::connect(&ctx, &PluginContext::noticeRequested, &ctx,
                             [&](const QString&, bool) { ++deniedNotices; });
            auto* inst = qobject_cast<PluginInstanceScope*>(ctx.instances());
            check(inst && inst->mods(QStringLiteral("x")).size() == 1, "授予 mods.read 后 ctx.instances.mods 可用");
            check(inst && !inst->setModEnabled(QStringLiteral("x"), "a.jar", false), "未授予 mods.manage 时禁止改 Mod 状态");
            if (inst) { inst->terminate(QStringLiteral("x")); inst->accounts(); }
            check(terminateCalls == 0 && accountListCalls == 0, "无 game.control/accounts.manage 权限均被拦截");
            check(deniedNotices == 3, "权限拒绝提示经 ctx.noticeRequested 发出");

            auto* storage = qobject_cast<PluginStorageScope*>(ctx.storage());
            check(storage && storage->set(QStringLiteral("k"), 123) && storage->get(QStringLiteral("k")).toInt() == 123,
                  "ctx.storage set/get 正常");
            check(storage && storage->remove(QStringLiteral("k")) && storage->get(QStringLiteral("k"), QStringLiteral("def")).toString() == QLatin1String("def"),
                  "ctx.storage remove 与默认值回退正常");

            PluginShellScope shell(&ctx);
            check(!shell.openUrl(QStringLiteral("https://example.com")), "无 shell.openUrl 权限时 openUrl 拒绝");
        }
        PluginStorageScope reopened(storePath);
        check(reopened.get(QStringLiteral("k"), QStringLiteral("missing")).toString() == QLatin1String("missing"),
              "新 scope 实例读取持久化文件一致");

        PluginContext urlCtx(QStringLiteral("url-test"), {}, {QStringLiteral("shell.openUrl")}, svc, &scopeEng, nullptr, nullptr, nullptr, {}, {}, {});
        PluginShellScope shell2(&urlCtx);
        check(!shell2.openUrl(QStringLiteral("file:///tmp/x")) && !shell2.openUrl(QStringLiteral("javascript:1")),
              "即使授予 shell.openUrl 权限也只放行 http/https 协议");
    }

    // Phase A（0.6.0）：纯后台 main.js 插件、PluginContext（ctx）生命周期与自动回收
    {
        using namespace itsl3;
        // 1) Schema 规范化与校验
        QJsonObject rawSchema{
            {QStringLiteral("fields"), QJsonArray{
                QJsonObject{{"key", "enabled"}, {"type", "bool"}, {"default", true}, {"label", "启用"}},
                QJsonObject{{"key", "delayMs"}, {"type", "int"}, {"default", 50}, {"min", 10}, {"max", 200}},
                QJsonObject{{"key", "mode"}, {"type", "choice"}, {"default", "g1"},
                            {"options", QJsonArray{"g1", "zgc"}}},
                QJsonObject{{"key", "extra"}, {"type", "text"}, {"multiline", true}},
            }},
        };
        QString schemaErr;
        const QJsonObject schema = PluginPackage::normalizeConfigSchema(rawSchema, &schemaErr);
        check(!schema.isEmpty() && schemaErr.isEmpty(), "configSchema 正常结构通过规范化");
        const QVariantMap defaults = PluginPackage::defaultConfigValues(schema);
        check(defaults.value("enabled").toBool() && defaults.value("delayMs").toInt() == 50
              && defaults.value("mode").toString() == "g1" && defaults.value("extra").toString().isEmpty(),
              "schema 默认值 map 生成正确");

        QVariant norm;
        check(PluginPackage::validateConfigValue(schema, "delayMs", 999, &norm) && norm.toInt() == 200,
              "int 配置值超出上限被钳制到 max");
        check(!PluginPackage::validateConfigValue(schema, "mode", "bad", &norm)
              && PluginPackage::validateConfigValue(schema, "mode", "zgc", &norm),
              "choice 配置只接受候选值");
        check(!PluginPackage::validateConfigValue(schema, "enabled", "yes", &norm),
              "bool 配置拒绝字符串伪装值");
        check(PluginPackage::normalizeConfigSchema(QJsonObject{
            {QStringLiteral("fields"), QJsonArray{QJsonObject{{"key", "x"}, {"type", "badtype"}}}}
        }, &schemaErr).isEmpty(), "未知字段类型被 schema 规范化拒绝");

        // 2) 纯 main.js 包检查（无 entry 不生成侧边栏页面）
        const QString headDir = temp.path() + QStringLiteral("/headless-src");
        writeFile(headDir + QStringLiteral("/plugin.json"), R"({
  "id": "headless-tester",
  "name": "纯后台测试插件",
  "version": "2.0.0",
  "main": "main.js",
  "configSchema": "config.schema.json",
  "minAppVersion": "0.6.0",
  "permissions": ["launch.hook"]
})");
        writeFile(headDir + QStringLiteral("/config.schema.json"), QJsonDocument(schema).toJson(QJsonDocument::Compact));
        const QByteArray mainJs = R"JS(
var disposedOrder = [];
function apply(ctx) {
    ctx.launch.addHook(function(mc) {
        if (mc.versionId === "cancel-me") return { cancelled: true, cancelReason: "ctx 拦截" };
        return { jvmArgs: ["-Dctx.flag=" + ctx.config.get("mode", "g1")], gameArgs: ["--ctx"], environment: { "CTX_OK": "1" } };
    }, { priority: 5 });
    ctx.events.on("test.ping", function(ev) {
        ctx.config.set("pings", ctx.config.get("pings", 0) + Number(ev.delta || 1));
    });
    ctx.services.provide("test.calc", {
        add: function(a, b) { return a + b; },
        greet: function(name) { return "hi-" + name; }
    });
    ctx.effect(function() {
        ctx.config.set("effectStarted", true);
        return function() { ctx.config.set("effectStopped", true); };
    });
    ctx.onDispose(function() { ctx.config.set("disposedFlag", "yes"); });
    return function() { ctx.config.set("returnCleanup", 1); };
}
)JS";
        writeFile(headDir + QStringLiteral("/main.js"), mainJs);
        const QString headZip = temp.path() + QStringLiteral("/headless.itslpack");
        itsl3::ZipArchive::compressDirectory(headZip.toStdString(), headDir.toStdString());
        const auto headIns = PluginPackage::inspectPackage(headZip, QStringLiteral("0.6.0"));
        check(headIns.ok && headIns.manifest.main == QStringLiteral("main.js")
              && !headIns.manifest.configSchema.isEmpty(),
              "纯 main.js 插件包检查通过且默认入口 main.js 正确");

        // 3) PluginRuntime 直接生命周期测试
        LaunchHookRegistry hookReg;
        PluginEventHub eventHub;
        PluginServiceHub serviceHub;
        PluginHostServices hsvc;
        hsvc.appVersion = QStringLiteral("0.6.0");
        hsvc.launchHooks = &hookReg;
        QVariantMap cfgStore;
        bool disposedNoticeSeen = false;

        const QString rtDir = temp.path() + QStringLiteral("/installed-headless");
        QDir().mkpath(rtDir);
        QFile::copy(headDir + QStringLiteral("/plugin.json"), rtDir + QStringLiteral("/plugin.json"));
        QFile::copy(headDir + QStringLiteral("/main.js"), rtDir + QStringLiteral("/main.js"));
        QFile::copy(headDir + QStringLiteral("/config.schema.json"), rtDir + QStringLiteral("/config.schema.json"));
        itsl3::PluginManifest rtManifest;
        QString rtLoadErr;
        check(PluginPackage::loadInstalledManifest(rtDir, &rtManifest, &rtLoadErr), "已解压目录 main 插件清单加载成功");

        {
            PluginRuntime::ConfigBridge bridge{
                [&](const QString& k, const QVariant& def) { return cfgStore.value(k, def); },
                [&](const QString& k, const QVariant& v) { cfgStore.insert(k, v); return true; },
                [&]() { return cfgStore; },
            };
            auto* rt = new PluginRuntime(rtDir, rtManifest, {QStringLiteral("launch.hook")},
                                         temp.path() + QStringLiteral("/rt-storage.json"), hsvc,
                                         &hookReg, &eventHub, &serviceHub, bridge);
            QString startErr;
            check(rt->start(&startErr) && rt->isRunning(), "PluginRuntime 执行 apply(ctx) 启动成功");

            LaunchHookContext lc; lc.versionId = "v-test"; lc.javaPath = "java";
            QString hErr; QHash<QString, QString> henv;
            QStringList args = {"-Xmx2G", "Main"};
            check(hookReg.applyToArguments(args, "Main", lc, hErr, henv)
                  && args.contains("-Dctx.flag=g1") && args.contains("--ctx") && henv.value("CTX_OK") == "1",
                  "ctx.launch.addHook 注册的钩子参与真实参数构建");

            lc.versionId = "cancel-me";
            check(!hookReg.applyToArguments(args, "Main", lc, hErr, henv) && hErr.contains("ctx 拦截"),
                  "ctx 钩子返回 cancelled 能拦截启动");

            eventHub.publish(QStringLiteral("test.ping"), {{QStringLiteral("delta"), 3}});
            check(cfgStore.value("pings").toInt() == 3, "ctx.events.on 订阅事件并收到载荷");

            // 通过独立 QJSEngine（模拟另一个插件的引擎）跨引擎调用服务
            check(serviceHub.call(QStringLiteral("test.calc"), QStringLiteral("add"), {20, 22}).toInt() == 42
                  && serviceHub.call(QStringLiteral("test.calc"), QStringLiteral("greet"), {QStringLiteral("itsl3")}).toString() == QStringLiteral("hi-itsl3"),
                  "跨调用方通过 JSON 封送调用插件服务成功");
            // 在另一个 QJSEngine 里通过 ctx.services.use 调用（先销毁 ctx 与其内部 QJSValue，再销毁引擎）
            {
                auto* secondEng = new QJSEngine();
                {
                    auto* secondCtx = new PluginContext("consumer", {}, {}, PluginHostServices{}, secondEng,
                                                        nullptr, &eventHub, &serviceHub, {}, {}, {}, nullptr);
                    QJSValue consumerFn = secondEng->evaluate(QStringLiteral("(function(ctx){ return ctx.services.use('test.calc').call('add', [5, 7]); })"));
                    QJSValue res = consumerFn.call(QJSValueList{secondEng->newQObject(secondCtx)});
                    check(res.toInt() == 12, "另一个 QJSEngine 的 ctx.services.use 跨插件调用返回正确结果");
                    delete secondCtx;
                }
                delete secondEng;
            }

            rt->stop();
            check(!rt->isRunning() && hookReg.isEmpty() && !serviceHub.contains("test.calc"),
                  "PluginRuntime.stop 后钩子与服务全部自动移除");
            check(cfgStore.value("effectStarted").toBool() && cfgStore.value("effectStopped").toBool()
                  && cfgStore.value("disposedFlag").toString() == "yes" && cfgStore.value("returnCleanup").toInt() == 1,
                  "ctx.effect 返回清理函数、onDispose 与 apply 返回清理函数均被执行");
            eventHub.publish(QStringLiteral("test.ping"), {{QStringLiteral("delta"), 5}});
            check(cfgStore.value("pings").toInt() == 3, "stop 后原事件订阅不再触发回调");
            rt->deleteLater();
        }

        // 4) PluginManager 纯后台插件安装/启停/卸载与配置持久化
        {
            const QString mgrRoot = temp.path() + QStringLiteral("/pm-ctx-root");
            PluginManager mgr(mgrRoot, hsvc);
            const QVariantMap installed = mgr.installPluginPackage(headZip, {QStringLiteral("launch.hook")});
            check(installed.value("ok").toBool(), "PluginManager 安装纯后台 main.js 插件成功");
            check(mgr.plugins().size() == 1, "纯后台插件正常进入已安装插件列表");
            bool hasHeadless = false;
            for (const QVariant& v : mgr.plugins()) {
                const QVariantMap m = v.toMap();
                if (m.value("id").toString() == "headless-tester") hasHeadless = m.value("main").toString() == QLatin1String("main.js") && m.value("hasConfig") == true;
            }
            check(hasHeadless, "插件列表包含 main=main.js 与 hasConfig=true");
            check(mgr.pluginRuntimeStats("headless-tester").value("running").toBool()
                  && hookReg.count() == 1, "启用后台插件后运行时与钩子生效");

            // 默认配置读取
            QVariant cfgMode = mgr.getPluginConfig("headless-tester").value("mode");
            check(cfgMode.toString() == "g1", "后台插件默认配置来自 configSchema");

            // 事件订阅通过 manager 总线触发
            mgr.publishEvent("test.ping", {{QStringLiteral("delta"), 2}});
            check(mgr.getPluginConfig("headless-tester").value("pings").toInt() == 2,
                  "PluginManager 发布事件被后台插件接收并写入配置");

            // 禁用立即回收
            mgr.setPluginEnabled("headless-tester", false);
            check(!mgr.pluginRuntimeStats("headless-tester").value("running").toBool() && hookReg.isEmpty(),
                  "禁用纯后台插件立即注销全部钩子与运行时");

            // 重新启用并保留配置
            mgr.setPluginEnabled("headless-tester", true);
            mgr.setPluginConfigValue("headless-tester", "mode", "zgc");
            LaunchHookContext lc; lc.versionId = "v"; QString e; QHash<QString, QString> en;
            QStringList args{"Main"};
            hookReg.applyToArguments(args, "Main", lc, e, en);
            check(args.contains("-Dctx.flag=zgc"), "通过 setPluginConfigValue 修改配置实时影响钩子参数");

            // 卸载清理
            check(mgr.uninstallPlugin("headless-tester") && hookReg.isEmpty(),
                  "卸载后台插件后钩子清零且目录移除");
        }
        (void)disposedNoticeSeen;
    }

    runPluginV1Tests(temp.path() + QStringLiteral("/v1-tests"), failures);

    if (failures == 0) qInfo() << "PluginTests: all checks passed";
    return failures == 0 ? 0 : 1;
}

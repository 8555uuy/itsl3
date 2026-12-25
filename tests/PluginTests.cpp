#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include "launch/LaunchHookRegistry.h"
#include "plugins/PluginManager.h"
#include "plugins/PluginPackage.h"
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QTemporaryDir>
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
        writeFile(root + QStringLiteral("/Main.qml"), QByteArray("import QtQuick\nItem {}\n"));
    const QString zipPath = dir + QLatin1Char('/') + zipName;
    itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), srcDir.toStdString());
    return zipPath;
}
} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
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
    check(rootRes.manifest.id == QLatin1String("test-plugin") && rootRes.manifest.entry == QLatin1String("Main.qml"),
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
        check(!r2.ok, "入口 Main.qml 不存在应拒绝");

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

        QByteArray badEntry = manifestJson();
        badEntry.replace("\"Main.qml\"", "\"../Main.qml\"");
        QByteArray entryObj = badEntry;
        entryObj.replace("\"version\": \"1.0.0\"", "\"version\": \"1.0.0\", \"entry\": \"../Main.qml\"");
        const auto r5 = PluginPackage::inspectPackage(
            makePluginZip(temp.path(), QStringLiteral("entry.itslpack"), entryObj), QStringLiteral("0.4.0"));
        check(!r5.ok, "entry 目录穿越路径应拒绝");
    }

    // 5. 安装、权限交集、HostApi 鉴权、启停与卸载
    {
        const QString mgrRoot = temp.path() + QStringLiteral("/mgr");
        PluginHostServices services;
        services.appVersion = QStringLiteral("0.4.0");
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

        PluginManager mgr(mgrRoot, services);
        check(mgr.pagePlugins().isEmpty(), "初始无插件时页面列表为空");

        QVariantMap preview = mgr.inspectPluginPackage(rootZip);
        check(preview.value(QStringLiteral("ok")).toBool() && !preview.value(QStringLiteral("officialSigned")).toBool(),
              "本地插件预览标记为未签名");
        check(preview.value(QStringLiteral("permissionDetails")).toList().size() == 3, "权限详情应包含 3 项");

        const QVariantMap installed = mgr.installPluginPackage(rootZip, {QStringLiteral("instances.read")});
        check(installed.value(QStringLiteral("ok")).toBool(), "安装插件成功");
        check(mgr.pagePlugins().size() == 1 && mgr.plugins().size() == 1, "安装后生成侧边栏页面项");

        auto* host = qobject_cast<PluginHostApi*>(mgr.hostApiForPlugin(QStringLiteral("test-plugin")));
        check(host != nullptr, "能获取插件的 hostApi");
        if (host) {
            check(host->hasPermission(QStringLiteral("instances.read"))
                  && !host->hasPermission(QStringLiteral("game.launch")),
                  "hostApi 权限只包含用户批准的子集");
            check(host->getInstances().size() == 1, "有 instances.read 权限时返回实例列表");
            bool noticeForwarded = false;
            QObject::connect(&mgr, &PluginManager::noticeRequested, &mgr,
                             [&](const QString& text, bool isErr) { noticeForwarded = (text == QStringLiteral("ping") && !isErr); });
            host->notify(QStringLiteral("ping"));
            check(noticeForwarded, "host.notify 应通过 PluginManager 转发 noticeRequested");
            check(!host->launchInstance(QStringLiteral("1.20.1-fabric")) && launchCalls == 0,
                  "未授予 game.launch 权限时禁止启动游戏");
            check(!host->openUrl(QStringLiteral("https://example.com")), "未授予 shell.openUrl 时禁止打开链接");
            check(!host->openUrl(QStringLiteral("javascript:alert(1)")), "非 http(s) 链接一律拒绝");
            check(host->currentAccountName().isEmpty(), "未授予 account.read 时返回空账号名");
            check(host->setStorage(QStringLiteral("counter"), 42)
                  && host->getStorage(QStringLiteral("counter"), 0).toInt() == 42,
                  "插件本地存储读写一致");
        }

        // 禁用/启用持久化
        mgr.setPluginEnabled(QStringLiteral("test-plugin"), false);
        check(mgr.pagePlugins().isEmpty() && mgr.plugins().first().toMap().value(QStringLiteral("enabled")).toBool() == false,
              "禁用后从页面列表移除");
        {
            PluginManager reloaded(mgrRoot, services);
            check(reloaded.plugins().size() == 1 && reloaded.pagePlugins().isEmpty(),
                  "重新加载管理器后禁用状态保持");
        }
        mgr.setPluginEnabled(QStringLiteral("test-plugin"), true);
        check(mgr.pagePlugins().size() == 1, "重新启用后恢复页面");

        // 运行时错误只更新 runtimeErrors，不重置 pagePlugins 列表
        mgr.reportRuntimeError(QStringLiteral("test-plugin"), QStringLiteral("ReferenceError: x is not defined"));
        check(mgr.runtimeErrors().value(QStringLiteral("test-plugin")).toString().contains(QLatin1String("ReferenceError")),
              "运行时错误被记录到 runtimeErrors");
        mgr.retryPluginPage(QStringLiteral("test-plugin"));
        check(mgr.runtimeErrors().isEmpty(), "重试页面清除运行时错误");

        // 覆盖安装新版本并授予 game.launch 权限
        QByteArray v2 = manifestJson();
        v2.replace("\"1.0.0\"", "\"1.2.0\"");
        v2.replace("\"shell.openUrl\"", "\"shell.openUrl\", \"account.read\"");
        const QString v2Zip = makePluginZip(temp.path(), QStringLiteral("v2.itslpack"), v2);
        const QVariantMap updated = mgr.installPluginPackage(
            v2Zip, {QStringLiteral("game.launch"), QStringLiteral("account.read")});
        check(updated.value(QStringLiteral("ok")).toBool() && updated.value(QStringLiteral("version")).toString() == QLatin1String("1.2.0"),
              "覆盖安装更新版本成功");
        host = qobject_cast<PluginHostApi*>(mgr.hostApiForPlugin(QStringLiteral("test-plugin")));
        check(host && !host->hasPermission(QStringLiteral("instances.read"))
              && host->hasPermission(QStringLiteral("game.launch")),
              "更新后 hostApi 权限刷新为新批准集合");
        if (host) {
            check(host->launchInstance(QStringLiteral("1.20.1-fabric")) && launchCalls == 1
                  && lastLaunchId == QLatin1String("1.20.1-fabric"),
                  "授予 game.launch 后允许启动");
            check(host->currentAccountName() == QLatin1String("Steve"), "授予 account.read 后返回当前账号名");
        }

        check(mgr.uninstallPlugin(QStringLiteral("test-plugin")), "卸载插件成功");
        check(mgr.plugins().isEmpty() && mgr.pagePlugins().isEmpty(), "卸载后列表清空");
        check(!QDir(mgrRoot + QStringLiteral("/test-plugin")).exists(), "插件目录已删除");
        check(!QFileInfo::exists(mgrRoot + QStringLiteral("/storage/test-plugin.json")), "插件存储文件已删除");
    }


    // Phase 3：权限目录扩容、新 host 权限拦截、启动钩子注册/注销/生命周期
    {
        const QStringList known = PluginPackage::knownPermissions();
        check(known.contains(QStringLiteral("launch.hook"))
              && known.contains(QStringLiteral("game.control"))
              && known.contains(QStringLiteral("mods.manage"))
              && known.contains(QStringLiteral("accounts.manage"))
              && known.size() == 10,
              "权限目录包含全部 10 项权限");
        check(PluginPackage::permissionCatalog().size() == 10, "permissionCatalog 与 knownPermissions 一一对应");

        LaunchHookRegistry registry;
        PluginHostServices svc;
        svc.launchHooks = &registry;
        svc.listMods = [](const QString&) { return QVariantList{QVariantMap{{"name", "DemoMod"}}}; };
        int terminateCalls = 0;
        svc.terminateInstance = [&](const QString&) { ++terminateCalls; };
        int accountListCalls = 0;
        svc.listAccounts = [&]() { ++accountListCalls; return QVariantList{QVariantMap{{"name", "A"}, {"id", "1"}}}; };

        {
            PluginHostApi noPerm("p3-a", "无权限插件", "1.0.0", {}, temp.path() + "/s1.json", svc);
            int deniedNotices = 0;
            QObject::connect(&noPerm, &PluginHostApi::noticeRequested, &noPerm,
                             [&](const QString& m, bool) { if (m.contains("未获授权")) ++deniedNotices; });
            check(!noPerm.registerLaunchHook(QJSValue::UndefinedValue), "无 launch.hook 权限时注册钩子被拒绝");
            check(noPerm.getMods("x").isEmpty() && deniedNotices == 2, "无 mods.read 权限时 getMods 返回空并发通知");
            noPerm.terminateInstance("x");
            check(terminateCalls == 0 && deniedNotices == 3, "terminateInstance 权限拦截计数正确");
            check(noPerm.getAccounts().isEmpty() && accountListCalls == 0, "无 accounts.manage 权限时 getAccounts 被拒绝");
        }

        {
            PluginHostApi api("p3-b", "钩子插件", "1.0.0",
                              {QStringLiteral("launch.hook"), QStringLiteral("mods.read")}, temp.path() + "/s2.json", svc);
            QJSEngine engine;
            api.setQmlEngine(&engine);
            QJSValue fn = engine.evaluate("(function(ctx){ return { jvmArgs: ['-Dp3.test=1'], gameArgs: ['--p3flag'], environment: { 'P3_ENV': 'ok' } }; })");
            check(api.registerLaunchHook(fn) && api.hasLaunchHook() && registry.count() == 1,
                  "注册 JS 启动钩子成功");
            LaunchHookContext ctx; ctx.versionId = "v1"; ctx.javaPath = "java";
            QString err; QHash<QString, QString> env;
            QStringList args = {"-Xmx1G", "Main"};
            check(registry.applyToArguments(args, "Main", ctx, err, env)
                  && args.indexOf("-Dp3.test=1") < args.indexOf("Main") && args.last() == "--p3flag"
                  && env.value("P3_ENV") == "ok",
                  "JS 钩子注入 JVM 参数到 mainClass 前、游戏参数到末尾并注入环境变量");

            // 重新注册覆盖同插件旧钩子，不叠加
            QJSValue fn2 = engine.evaluate("(function(ctx){ return { jvmArgs: ['-Dp3.second=1'] }; })");
            check(api.registerLaunchHook(fn2) && registry.count() == 1, "同插件重复注册覆盖旧钩子");
            args = {"Main"};
            registry.applyToArguments(args, "Main", ctx, err, env);
            check(!args.contains("-Dp3.test=1") && args.contains("-Dp3.second=1"), "覆盖后旧钩子参数不再出现");

            // 非函数参数拒绝
            check(!api.registerLaunchHook(QJSValue(42)), "非函数参数不能注册为启动钩子");
        }
        // host 析构自动清理钩子
        check(registry.isEmpty() && !registry.hasHook(QStringLiteral("plugin-launch-hook:p3-b")),
              "PluginHostApi 销毁后自动从注册表移除钩子");
    }

    if (failures == 0) qInfo() << "PluginTests: all checks passed";
    return failures == 0 ? 0 : 1;
}

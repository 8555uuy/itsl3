#include "Backend.h"
#include "plugins/PluginManager.h"
#include "plugins/PluginInstanceScopes.h"
#include "itsl3/ZipArchive.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QProcess>
#include <iostream>

namespace {
int failures = 0;
void expect(bool cond, const char* msg) {
    if (!cond) {
        ++failures;
        std::cerr << "FAIL: " << msg << std::endl;
    } else {
        std::cout << "ok: " << msg << std::endl;
    }
}

bool writeText(const QString& path, const QString& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(content.toUtf8());
    return true;
}

QString makeFakeJar(const QString& dir, const QString& name, const QString& entry, const QString& content) {
    QTemporaryDir stage;
    writeText(stage.path() + "/" + entry, content);
    const QString jarPath = dir + "/" + name;
    QFile::remove(jarPath);
    std::string err;
    itsl3::ZipArchive::compressDirectory(jarPath.toStdString(), stage.path().toStdString(), &err);
    return jarPath;
}

void pump(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QTemporaryDir homeDir;
    Q_ASSERT(homeDir.isValid());
    qputenv("HOME", homeDir.path().toUtf8());
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationVersion("0.6.0");

    Backend backend;
    backend.setSetting("launch/autoCheckFiles", true);
    // 避免后台插件页或首次自动更新检查干扰
    const QString root = AppPaths::dataRoot();
    const QString id = "smoke-instance";
    const QString verDir = AppPaths::versionsDir() + "/" + id;
    QDir().mkpath(verDir);
    writeText(verDir + "/" + id + ".jar", "PK dummy");
    writeText(verDir + "/" + id + ".json", QJsonDocument(QJsonObject{
        {"id", id},
        {"type", "release"},
        {"mainClass", "net.minecraft.client.main.Main"},
        {"releaseTime", "2023-06-01T00:00:00+00:00"},
        {"javaVersion", QJsonObject{{"component", "java-runtime-gamma"}, {"majorVersion", 17}}},
        {"minecraftArguments", "--username ${auth_player_name} --gameDir ${game_directory} --version ${version_name}"},
        {"libraries", QJsonArray{}}
    }).toJson());
    QDir().mkpath(AppPaths::instanceDir(id));
    {
        QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
        ini.setValue("pack/gameVersion", "1.20.1");
    }
    backend.addOfflineAccount("SmokeTester");
    if (!backend.accounts().isEmpty()) backend.selectAccount(backend.accounts().first().toMap().value("id").toString());
    backend.repository()->refreshInstalled();
    expect(backend.saveInstanceConfig(id, "测试实例", "", 2048, 1024, 768), "saveInstanceConfig on fake instance");

    // 1. 实例扩展配置与版本隔离开关
    expect(backend.saveInstanceExtras(id, {
        {"jvmArgs", "-Ditsl3.smoke=1"}, {"gcMode", "g1"}, {"serverAddress", "mc.example.com"},
        {"isolated", true}, {"autoCheckFiles", false}, {"offlineSkinSlim", true}
    }), "saveInstanceExtras writes advanced keys");
    const auto cfg = backend.instanceConfig(id);
    expect(cfg.value("jvmArgs").toString() == "-Ditsl3.smoke=1" && cfg.value("gcMode").toString() == "g1"
           && cfg.value("serverAddress").toString() == "mc.example.com", "instanceConfig returns saved extras");
    expect(cfg.value("isolated").toBool() && !cfg.value("autoCheckFiles").toBool(), "isolated/autoCheckFiles booleans preserved");

    // 2. 本地 Mod 导入、元数据解析、批量启停删除与异步缓存
    const QString tmpJars = homeDir.path() + "/jars-src";
    QDir().mkpath(tmpJars);
    const QString fabricJar = makeFakeJar(tmpJars, "fabric-a.jar", "fabric.mod.json",
        R"({"id":"fa","name":"Fabric Alpha","version":"1.0","description":"测试 Fabric","icon":"pack.png"})");
    const QString neoJar = makeFakeJar(tmpJars, "neo-b.jar", "META-INF/neoforge.mods.toml",
        "modLoader=\"javafml\"\n[[mods]]\nmodId=\"nb\"\ndisplayName=\"Neo Beta\"\nversion=\"2.0\"\ndescription=\"Neo Desc\"\n");
    const QString quiltJar = makeFakeJar(tmpJars, "quilt-c.jar", "quilt.mod.json",
        R"({"quilt_loader":{"id":"qc","version":"3.0","metadata":{"name":"Quilt Gamma","icon":"icon.png"}}})");
    const int installedCount = backend.installLocalModFiles(id, {fabricJar, neoJar, quiltJar, homeDir.path() + "/not-exist.jar"});
    expect(installedCount == 3, "installLocalModFiles copies valid jar files only");
    const QVariantList syncMods = backend.instanceMods(id);
    expect(syncMods.size() == 3, "instanceMods lists 3 installed mods");
    QStringList loadersSeen;
    for (const auto& v : syncMods) loadersSeen << v.toMap().value("loader").toString();
    expect(loadersSeen.contains("fabric") && loadersSeen.contains("neoforge") && loadersSeen.contains("quilt"),
           "instanceMods detects fabric/neoforge/quilt metadata");

    int asyncSignals = 0;
    QObject::connect(&backend, &Backend::instanceModsChanged, &app, [&](const QString& changedId) {
        if (changedId == id) ++asyncSignals;
    });
    backend.scanInstanceMods(id);
    pump(500);
    expect(asyncSignals >= 1 && backend.cachedInstanceMods(id).size() == 3, "async scanInstanceMods updates cache and emits signal");

    QStringList allFiles;
    for (const auto& v : syncMods) allFiles << v.toMap().value("file").toString();
    expect(backend.setModsEnabledBatch(id, allFiles, false), "setModsEnabledBatch disables all");
    pump(300);
    bool anyEnabled = false;
    for (const auto& v : backend.instanceMods(id)) if (v.toMap().value("enabled").toBool()) anyEnabled = true;
    expect(!anyEnabled, "all mods disabled after batch disable");
    expect(backend.setModsEnabledBatch(id, allFiles, true), "re-enable all mods by original names");

    // 3. level.dat 世界名（隔离目录）与非隔离开关切换目录
    const QString hexStr = "1f8b0800000000000203e36260e0626071492c49e460e0f4492d4bcdf14bcc4d65107ad631f1f9ac96273ba63d9fdaf37ccafca76b67b030f0f92416978464e6a606e42456a6a63030304efec6cf06d4cf1e965a549c999fc7c1c002d6cd66a86764a067c8ccc0e40954c5dbc9c0c1c09e999e975f04d4c49c9894ccc000006d5a7ddb77000000";
    QByteArray gz;
    for (int i = 0; i + 1 < hexStr.size(); i += 2) gz.append(static_cast<char>(hexStr.mid(i, 2).toUInt(nullptr, 16)));
    const QString savesDir = AppPaths::instanceDir(id) + "/saves/WorldFolderName";
    QDir().mkpath(savesDir);
    QFile lf(savesDir + "/level.dat");
    lf.open(QIODevice::WriteOnly); lf.write(gz); lf.close();
    const QVariantList worlds = backend.instanceWorlds(id);
    expect(worlds.size() == 1 && worlds.first().toMap().value("title").toString() == QString::fromUtf8("我的世界生存"),
           "instanceWorlds returns real NBT level name");

    backend.saveInstanceExtras(id, {{"isolated", false}});
    expect(backend.installLocalModFiles(id, {fabricJar}) == 1, "installLocalModFiles works in non-isolated mode");
    expect(QFileInfo::exists(verDir + "/mods/" + QFileInfo(fabricJar).fileName()), "non-isolated mode uses versions/<id>/mods");
    backend.saveInstanceExtras(id, {{"isolated", true}});

    // 4. 命令预览与启动脚本导出（fake Java）
    const QString binDir = homeDir.path() + "/fake-bin";
    QDir().mkpath(binDir);
    auto writeJavaScript = [&](const QString& name, const QString& body) {
        const QString p = binDir + "/" + name;
        writeText(p, QString::fromLatin1(R"(#!/bin/sh
if [ "$1" = "-XshowSettings:properties" ] || [ "$1" = "-version" ]; then
  echo 'java version "17.0.12"' >&2
  echo 'os.arch = amd64' >&2
  exit 0
fi
)") + body);
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
        return p;
    };
    const QString javaCrash = writeJavaScript("java-crash.sh",
        "echo 'FAKE_MC_LAUNCH_MARKER'\nmkdir -p crash-reports\necho 'crash body' > crash-reports/crash-fake.txt\necho 'Crash report saved to ./crash-reports/crash-fake.txt'\nsleep 0.2\nexit 1\n");
    const QString javaOk = writeJavaScript("java-ok.sh", "echo 'FAKE_MC_OK_MARKER'\nexit 0\n");

    backend.saveInstanceConfig(id, "测试实例", javaCrash, 2048, 1280, 720);
    const QVariantMap preview = backend.previewLaunchCommand(id);
    std::cerr << "PREVIEW error=" << preview.value("error").toString().toStdString() << " ok=" << preview.value("ok").toBool() << std::endl;
    const QStringList args = preview.value("arguments").toStringList();
    expect(preview.value("ok").toBool() && args.contains("-Dlog4j2.formatMsgNoLookups=true"), "previewLaunchCommand builds JVM args with log4j guard");
    expect(args.contains("-Xmx2048m"), "previewLaunchCommand uses instance memory");
    expect(backend.exportLaunchScript(id, homeDir.path() + "/scripts"), "exportLaunchScript returns true");
    QDir scriptsDir(homeDir.path() + "/scripts");
    const auto scriptFiles = scriptsDir.entryList({"*.sh"}, QDir::Files);
    bool exportedScriptOk = !scriptFiles.isEmpty() && QFileInfo(scriptsDir.filePath(scriptFiles.first())).permissions().testFlag(QFileDevice::ExeOwner);
    expect(exportedScriptOk, "exported .sh script exists and is executable");


    // 4.5 插件集成：真实 Backend 权限、ctx.instances 鉴权与 ctx.launch 启动钩子注入 previewLaunchCommand
    {
        const QString pkgDir = homeDir.path() + "/p3-src";
        QDir(pkgDir).removeRecursively();
        writeText(pkgDir + "/plugin.json", R"JSON({
  "id": "p3-integration",
  "name": "插件集成测试",
  "version": "2.0.0",
  "main": "main.js",
  "minAppVersion": "0.6.0",
  "permissions": ["instances.read", "mods.read", "mods.manage", "game.control", "accounts.manage", "launch.hook"]
})JSON");
        writeText(pkgDir + "/main.js", QByteArrayLiteral(R"JS(
function apply(ctx) {
    var mode = "normal";
    var state = { accJson: "", ver: "" };
    ctx.launch.addHook(function(hc) {
        state.accJson = JSON.stringify(hc.account || {});
        state.ver = String(hc.versionId || "");
        if (mode === "cancel") return { cancelled: true, cancelReason: "插件主动拦截启动" };
        if (mode === "throw") throw new Error("hook boom");
        return { jvmArgs: ["-Dp3.plugin.flag=on"], gameArgs: ["--p3extra", "hello"], environment: { P3_HOOK_OK: "1" } };
    });
    ctx.services.provide("p3.ctrl", {
        setMode: function(m) { mode = String(m); return true; },
        getState: function() { return state; },
        listMods: function(instId) { return ctx.instances.mods(instId); },
        tryModToggle: function(instId) { return ctx.instances.setModEnabled(instId, "fabric-a.jar", false); },
        listAccounts: function() { return ctx.instances.accounts(); }
    });
}
)JS"));
        const QString pkgPath = homeDir.path() + "/p3-integration.itslpack";
        expect(itsl3::ZipArchive::compressDirectory(pkgPath.toStdString(), pkgDir.toStdString()) > 0,
               "Phase3 plugin package zipped");

        const QVariantMap inst = backend.pluginManager()->installPluginPackage(
            pkgPath, {QStringLiteral("mods.read"), QStringLiteral("launch.hook")});
        expect(inst.value("ok").toBool(), "install plugin package ok");
        auto pctx = backend.pluginManager()->pluginContextForPlugin(QStringLiteral("p3-integration"));
        expect(pctx != nullptr, "pluginContextForPlugin returned running context");
        if (pctx) {
            auto callSvc = [&](const QString& m, const QVariantList& a = QVariantList()) -> QVariant {
                return pctx->serviceHub()->call(QStringLiteral("p3.ctrl"), m, a);
            };
            expect(callSvc(QStringLiteral("listMods"), {id}).toList().size() == 3,
                   "granted mods.read allows listing 3 installed mods");
            expect(!callSvc(QStringLiteral("tryModToggle"), {id}).toBool(), "setModEnabled denied without mods.manage");
            expect(callSvc(QStringLiteral("listAccounts")).toList().isEmpty(), "accounts denied without accounts.manage");

            const QVariantMap pv = backend.previewLaunchCommand(id);
            const QStringList pvArgs = pv.value("arguments").toStringList();
            const QString mainCls = pv.value("mainClass").toString();
            expect(pv.value("ok").toBool() && pvArgs.contains("-Dp3.plugin.flag=on")
                   && pvArgs.indexOf("-Dp3.plugin.flag=on") < pvArgs.indexOf(mainCls)
                   && pvArgs.mid(pvArgs.size() - 2) == (QStringList{"--p3extra", "hello"}),
                   "plugin launch hook injects JVM/game args into real previewLaunchCommand");
            const QVariantMap st = callSvc(QStringLiteral("getState")).toMap();
            const QString seenAcc = st.value(QStringLiteral("accJson")).toString();
            const QString seenVer = st.value(QStringLiteral("ver")).toString();
            expect(seenVer == id && !seenAcc.contains("token") && seenAcc.contains("SmokeTester"),
                   "hook receives versionId and sanitized account without token fields");

            callSvc(QStringLiteral("setMode"), {QStringLiteral("cancel")});
            const QVariantMap pvCancel = backend.previewLaunchCommand(id);
            expect(!pvCancel.value("ok").toBool() && pvCancel.value("error").toString().contains("插件主动拦截启动"),
                   "plugin hook can cancel launch with reason");

            callSvc(QStringLiteral("setMode"), {QStringLiteral("throw")});
            const QVariantMap pvErr = backend.previewLaunchCommand(id);
            expect(pvErr.value("ok").toBool() && !pvErr.value("arguments").toStringList().contains("-Dp3.plugin.flag=on"),
                   "throwing JS hook is skipped without breaking launch");

            callSvc(QStringLiteral("setMode"), {QStringLiteral("normal")});
            backend.pluginManager()->setPluginEnabled("p3-integration", false);
            const QVariantMap pvDisabled = backend.previewLaunchCommand(id);
            expect(!pvDisabled.value("arguments").toStringList().contains("-Dp3.plugin.flag=on"),
                   "disabling plugin removes its launch hook immediately");

            backend.pluginManager()->setPluginEnabled("p3-integration", true);
            auto pctx2 = backend.pluginManager()->pluginContextForPlugin(QStringLiteral("p3-integration"));
            QVariant modToggleAfter;
            if (pctx2)
                modToggleAfter = pctx2->serviceHub()->call(QStringLiteral("p3.ctrl"), QStringLiteral("tryModToggle"), {id});
            expect(pctx2 && !modToggleAfter.toBool(), "ungranted mods.manage still denied after re-enable");
            expect(backend.pluginManager()->uninstallPlugin("p3-integration"), "cleanup: uninstall plugin");
        }
    }


    // 4.6 纯后台 main.js 插件集成（0.6.0 Phase A）：无侧边栏页、apply(ctx)、配置与事件联动
    {
        const QString pkgDir = homeDir.path() + "/ctx-backend-src";
        QDir(pkgDir).removeRecursively();
        writeText(pkgDir + "/plugin.json", R"JSON({
  "id": "ctx-backend",
  "name": "后台脚本集成测试",
  "version": "1.0.0",
  "main": "main.js",
  "minAppVersion": "0.6.0",
  "permissions": ["launch.hook"],
  "configSchema": {
    "fields": [
      {"key": "enabled", "type": "bool", "default": true, "label": "启用"},
      {"key": "tag", "type": "text", "default": "-Dctx.backend.tag=on", "label": "参数"}
    ]
  }
})JSON");
        writeText(pkgDir + "/main.js", R"JS(
function apply(ctx) {
    ctx.launch.addHook(function(mc) {
        if (!ctx.config.get("enabled", true)) return {};
        return { jvmArgs: [ctx.config.get("tag", "-Dctx.backend.tag=on")] };
    });
    ctx.events.on("instance.launched", function(ev) {
        ctx.config.set("lastLaunched", ev.instanceId || "");
    });
}
)JS");
        const QString pkgPath = homeDir.path() + "/ctx-backend.itslpack";
        expect(itsl3::ZipArchive::compressDirectory(pkgPath.toStdString(), pkgDir.toStdString()) > 0,
               "ctx backend plugin package zipped");
        const QVariantMap inst = backend.pluginManager()->installPluginPackage(pkgPath, {QStringLiteral("launch.hook")});
        expect(inst.value("ok").toBool(), "install headless main.js plugin ok");

        expect(backend.pluginManager()->pluginContextForPlugin(QStringLiteral("ctx-backend")) != nullptr,
               "headless plugin JS runtime started and tracked");

        QVariantMap pv1 = backend.previewLaunchCommand(id);
        expect(pv1.value("ok").toBool() && pv1.value("arguments").toStringList().contains("-Dctx.backend.tag=on"),
               "ctx hook injects jvmArg into real Backend previewLaunchCommand");

        // 配置热更新无需重载插件
        expect(backend.pluginManager()->setPluginConfigValue("ctx-backend", "tag", "-Dctx.backend.tag=changed"),
               "setPluginConfigValue accepts schema string");
        QVariantMap pv2 = backend.previewLaunchCommand(id);
        expect(pv2.value("arguments").toStringList().contains("-Dctx.backend.tag=changed")
               && !pv2.value("arguments").toStringList().contains("-Dctx.backend.tag=on"),
               "config update takes effect immediately in hook");

        // 事件总线联动
        backend.pluginManager()->publishEvent(QStringLiteral("instance.launched"),
                                              {{QStringLiteral("instanceId"), id}});
        expect(backend.pluginManager()->getPluginConfig("ctx-backend").value("lastLaunched").toString() == id,
               "plugin ctx.events.on receives published event payload");

        // 禁用立即清理
        backend.pluginManager()->setPluginEnabled("ctx-backend", false);
        expect(!backend.previewLaunchCommand(id).value("arguments").toStringList().contains("-Dctx.backend.tag=changed"),
               "disabling headless plugin immediately removes ctx hook");

        // 卸载彻底清理
        expect(backend.pluginManager()->uninstallPlugin("ctx-backend")
               && backend.pluginManager()->pluginRuntimeStats("ctx-backend").value("running").toBool() == false,
               "uninstall headless plugin stops runtime cleanly");
    }

    // 5. 真实进程监控：异常退出 + 日志捕获 + 崩溃诊断信号
    QVariantMap crashReport;
    int normalExitCount = 0;
    QObject::connect(&backend, &Backend::gameCrashReported, &app, [&](const QVariantMap& r) { crashReport = r; });
    QObject::connect(&backend, &Backend::notice, &app, [&](const QString& msg, bool err) {
        std::cerr << "NOTICE(" << err << "): " << msg.toStdString() << std::endl;
        if (msg.contains("游戏已正常退出")) ++normalExitCount;
    });
    backend.launch(id);
    for (int i = 0; i < 100 && crashReport.isEmpty(); ++i) pump(50);
    expect(!crashReport.isEmpty() && crashReport.value("exitCode").toInt() == 1, "crashed game triggers gameCrashReported with exitCode=1");
    expect(!backend.isInstanceRunning(id) && !backend.runningInstanceIds().contains(id), "running state cleared after crash");
    const QString crashLogPath = crashReport.value("logPath").toString();
    expect(QFileInfo::exists(crashLogPath) && backend.readTextFile(crashLogPath).contains("FAKE_MC_LAUNCH_MARKER"),
           "game stdout captured to managed log file");
    expect(!crashReport.value("crashFile").toString().isEmpty() && !crashReport.value("findings").toList().isEmpty() || !crashReport.value("summary").toString().isEmpty(),
           "crash report metadata collected");

    // 正常退出
    backend.saveInstanceConfig(id, "测试实例", javaOk, 2048, 1280, 720);
    backend.saveInstanceExtras(id, {{"autoCheckFiles", false}});
    backend.launch(id);
    for (int i = 0; i < 100 && normalExitCount == 0; ++i) pump(50);
    expect(normalExitCount == 1, "clean exit emits normal-exit notice");

    // 6. 终止运行中的游戏
    const QString javaSleep = writeJavaScript("java-sleep.sh", "sleep 30\n");
    backend.saveInstanceConfig(id, "测试实例", javaSleep, 2048, 1280, 720);
    backend.launch(id);
    pump(400);
    expect(backend.isInstanceRunning(id), "sleeping game reports running");
    backend.terminateInstance(id);
    for (int i = 0; i < 40 && backend.isInstanceRunning(id); ++i) pump(50);
    expect(!backend.isInstanceRunning(id), "terminateInstance kills running game");

    // 7. 关闭启动器不杀死游戏（detachAll）
    const QString marker = homeDir.path() + "/survived.txt";
    const QString javaDetach = writeJavaScript("java-detach.sh", QString("sleep 1.5\necho survived > \"%1\"\nsleep 30\n").arg(marker));
    auto* backend2 = new Backend();
    backend2->setSetting("launch/autoCheckFiles", true);
    backend2->saveInstanceConfig(id, "测试实例", javaDetach, 2048, 1280, 720);
    backend2->saveInstanceExtras(id, {{"autoCheckFiles", false}});
    backend2->launch(id);
    pump(500);
    expect(backend2->isInstanceRunning(id), "second backend launches detached-candidate game");
    delete backend2; // 触发 ~Backend -> detachAll
    pump(2200);
    expect(QFileInfo::exists(marker), "game keeps running after launcher exits (detached cleanly)");
    // 清理遗留 sleep 进程
    QProcess::execute("pkill", {"-f", "java-detach.sh"});

    // 8. 标准 Modrinth .mrpack 导出：本地测试 jar 不在 Modrinth 上 -> 必须自动落入 overrides/mods 保底
    const QString exportDir = homeDir.path() + "/pack-out";
    backend.saveInstanceExtras(id, {{"isolated", true}});
    const int enabledBefore = [&]() { int n = 0; for (const auto& v : backend.instanceMods(id)) if (v.toMap().value("enabled").toBool()) ++n; return n; }();
    expect(backend.exportModpack(id, exportDir, "SmokePack", "1.2.0", {{"mods", true}, {"format", "mrpack"}}), "exportModpack starts .mrpack export");
    for (int i = 0; i < 600 && backend.exportRunning(); ++i) pump(50);
    expect(!backend.exportRunning(), "exportModpack finished within timeout");
    const QDir outDir(exportDir);
    const QStringList packs = outDir.entryList({QStringLiteral("*.mrpack")}, QDir::Files, QDir::Time);
    expect(!packs.isEmpty(), ".mrpack file created");
    if (!packs.isEmpty()) {
        QTemporaryDir unpackDir;
        std::string zerr;
        const QString srcPack = outDir.filePath(packs.first());
        itsl3::ZipArchive::extractAll(srcPack.toStdString(), unpackDir.path().toStdString(), &zerr);
        QFile idxF(unpackDir.path() + "/modrinth.index.json");
        QJsonObject idxObj;
        if (idxF.open(QIODevice::ReadOnly)) idxObj = QJsonDocument::fromJson(idxF.readAll()).object();
        expect(idxObj.value("formatVersion").toInt() == 1 && idxObj.value("game").toString() == "minecraft"
               && idxObj.value("dependencies").toObject().value("minecraft").toString() == "1.20.1",
               "modrinth.index.json has valid formatVersion/game/dependencies");
        int overrideJarCount = QDir(unpackDir.path() + "/overrides/mods").entryList({QStringLiteral("*.jar")}, QDir::Files).size();
        expect(idxObj.value("files").toArray().size() + overrideJarCount >= enabledBefore && enabledBefore > 0,
               "every enabled local mod is either in index files or overrides/mods fallback");
    }

    std::cout << (failures == 0 ? "All backend smoke tests passed.\n" : "Backend smoke tests failed!\n");
    return failures == 0 ? 0 : 1;
}

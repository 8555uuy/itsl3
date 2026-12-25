#include "launch/LaunchCommandBuilder.h"
#include "launch/NativesExtractor.h"
#include "mods/ModMetadata.h"
#include "JavaManager.h"
#include "itsl3/ZipArchive.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>

namespace {
int failures = 0;
void check(bool ok, const char* message) {
    if (!ok) {
        ++failures;
        std::cerr << "FAIL: " << message << "\n";
    }
}

void writeText(const QString& path, const QString& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(content.toUtf8());
    f.close();
}

QString makeZipFromDir(const QString& dir, const QString& zipPath) {
    std::string err;
    itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), dir.toStdString(), &err);
    return zipPath;
}

bool hasAdjacent(const QStringList& args, const QString& a, const QString& b) {
    for (int i = 0; i + 1 < args.size(); ++i) {
        if (args[i] == a && args[i + 1] == b) return true;
    }
    return false;
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // 1. LaunchCommandBuilder
    {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        writeText(root + "/versions/1.20.1/1.20.1.jar", "jar");
        writeText(root + "/libraries/com/example/lib/1.0/lib-1.0.jar", "lib");

        QJsonObject json;
        json[QStringLiteral("id")] = QStringLiteral("1.20.1");
        json[QStringLiteral("mainClass")] = QStringLiteral("net.minecraft.client.main.Main");
        json[QStringLiteral("assetIndex")] = QJsonObject{{QStringLiteral("id"), QStringLiteral("legacy")}};
        QJsonObject argsObj;
        argsObj[QStringLiteral("jvm")] = QJsonArray{QStringLiteral("-XX:+UseSerialGC"), QStringLiteral("-Djava.library.path=${natives_directory}"), QStringLiteral("-cp"), QStringLiteral("${classpath}")};
        argsObj[QStringLiteral("game")] = QJsonArray{QStringLiteral("--username"), QStringLiteral("${auth_player_name}"), QStringLiteral("--gameDir"), QStringLiteral("${game_directory}")};
        json[QStringLiteral("arguments")] = argsObj;
        QJsonObject lib1;
        lib1[QStringLiteral("name")] = QStringLiteral("com.example:lib:1.0");
        lib1[QStringLiteral("downloads")] = QJsonObject{{QStringLiteral("artifact"), QJsonObject{{QStringLiteral("path"), QStringLiteral("com/example/lib/1.0/lib-1.0.jar")}}}};
        QJsonObject ruleObj;
        ruleObj[QStringLiteral("action")] = QStringLiteral("allow");
        ruleObj[QStringLiteral("os")] = QJsonObject{{QStringLiteral("name"), QStringLiteral("osx")}};
        QJsonObject lib2;
        lib2[QStringLiteral("name")] = QStringLiteral("osx:only:1.0");
        lib2[QStringLiteral("rules")] = QJsonArray{ruleObj};
        json[QStringLiteral("libraries")] = QJsonArray{lib1, lib2};

        LaunchBuildSpec spec;
        spec.resolvedJson = json;
        spec.versionId = QStringLiteral("inst1");
        spec.gameVersion = QStringLiteral("1.20.1");
        spec.jarId = QStringLiteral("1.20.1");
        spec.instanceDir = root + QStringLiteral("/instances/inst1");
        spec.nativesDir = spec.instanceDir + QStringLiteral("/natives");
        spec.versionsDir = root + QStringLiteral("/versions");
        spec.librariesDir = root + QStringLiteral("/libraries");
        spec.assetsDir = root + QStringLiteral("/assets");
        spec.appVersion = QStringLiteral("0.5.0");
        spec.javaMajor = 17;
        spec.javaPath = QStringLiteral("/fake/java");
        spec.memoryMb = 4096;
        spec.customJvmArgs = QStringLiteral("-Xmx8G -Dmy.prop=\"hello world\"");
        spec.customGameArgs = QStringLiteral("--custom \"a b\"");
        spec.serverAddress = QStringLiteral("mc.example.com:25566");
        spec.account = QJsonObject{{QStringLiteral("name"), QStringLiteral("Steve")}, {QStringLiteral("uuid"), QStringLiteral("123")}};

        auto r = LaunchCommandBuilder::build(spec);
        check(r.ok, "LaunchCommandBuilder basic build ok");
        int xmxCount = 0;
        for (const auto& a : r.arguments) if (a.startsWith(QStringLiteral("-Xmx"))) ++xmxCount;
        check(xmxCount == 1 && r.arguments.contains(QStringLiteral("-Xmx8G")), "custom -Xmx overrides default and deduplicates");
        check(!r.arguments.contains(QStringLiteral("-XX:+UseSerialGC")) && r.arguments.contains(QStringLiteral("-XX:+UseG1GC")), "GC flags replaced with G1GC");
        check(r.arguments.indexOf(QStringLiteral("-XX:+UnlockExperimentalVMOptions")) >= 0
                  && r.arguments.indexOf(QStringLiteral("-XX:+UnlockExperimentalVMOptions")) < r.arguments.indexOf(QStringLiteral("-XX:G1NewSizePercent=20")),
              "UnlockExperimentalVMOptions precedes experimental G1NewSizePercent");
        check(r.arguments.contains(QStringLiteral("-Dlog4j2.formatMsgNoLookups=true")), "log4j lookup defense arg present");
        check(r.arguments.contains(QStringLiteral("-Dmy.prop=hello world")), "custom JVM arg quotes split cleanly");
        check(hasAdjacent(r.arguments, QStringLiteral("--custom"), QStringLiteral("a b")), "custom game args preserve quoted value");
        check(hasAdjacent(r.arguments, QStringLiteral("--gameDir"), spec.instanceDir), "gameDir path with spaces stays one argument");
        check(hasAdjacent(r.arguments, QStringLiteral("--server"), QStringLiteral("mc.example.com")) && hasAdjacent(r.arguments, QStringLiteral("--port"), QStringLiteral("25566")),
              "legacy auto server join args added");
        int mainIdx = r.arguments.indexOf(QStringLiteral("net.minecraft.client.main.Main"));
        check(mainIdx > 0 && r.arguments.indexOf(QStringLiteral("-Dmy.prop=hello world")) < mainIdx, "JVM args placed before mainClass");
        check(r.classPath.size() == 2 && r.classPath.last().endsWith(QStringLiteral("1.20.1.jar")), "classpath filters rules and includes main jar");

        // 1.20.2+ 走 QuickPlay
        spec.gameVersion = QStringLiteral("1.20.4");
        const auto qp = LaunchCommandBuilder::build(spec);
        check(hasAdjacent(qp.arguments, QStringLiteral("--quickPlayMultiplayer"), QStringLiteral("mc.example.com:25566")), "QuickPlay arg for 1.20.2+");

        // ZGC
        spec.javaMajor = 21;
        spec.gcMode = QStringLiteral("zgc");
        const auto zgc = LaunchCommandBuilder::build(spec);
        check(zgc.arguments.contains(QStringLiteral("-XX:+UseZGC")) && zgc.arguments.contains(QStringLiteral("-XX:+ZGenerational")) && !zgc.arguments.contains(QStringLiteral("-XX:+UseG1GC")), "ZGC args selected for Java 21");

        // 路径非法字符
        spec.instanceDir = root + QStringLiteral("/bad!dir");
        const auto badPath = LaunchCommandBuilder::build(spec);
        check(!badPath.ok && badPath.error.contains(QStringLiteral("!")), "reject ! in instance path");

        // 离线皮肤包
        QString skinPng = root + QStringLiteral("/skin.png");
        QImage img(64, 64, QImage::Format_ARGB32);
        img.fill(Qt::red);
        img.save(skinPng, "PNG");
        spec.offlineSkinPng = skinPng;
        spec.offlineSkinSlim = false;
        QString skinErr;
        check(LaunchCommandBuilder::applyOfflineSkinPack(spec.instanceDir, skinPng, false, 15, &skinErr), "offline skin pack created");
        QFile opt(spec.instanceDir + QStringLiteral("/options.txt"));
        opt.open(QIODevice::ReadOnly);
        const QString optText = QString::fromUtf8(opt.readAll());
        check(optText.count(QStringLiteral("file/itsl3-skin.zip")) == 1, "options.txt enables skin resource pack once");
        std::string zipErr;
        const auto entries = itsl3::ZipArchive::entries((spec.instanceDir + QStringLiteral("/resourcepacks/itsl3-skin.zip")).toStdString(), &zipErr);
        bool hasSteve = false;
        for (const auto& e : entries) if (QString::fromStdString(e).contains(QStringLiteral("steve.png"))) hasSteve = true;
        check(hasSteve, "skin zip contains steve texture entry");

        // legacy virtual assets
        writeText(spec.assetsDir + QStringLiteral("/indexes/legacy.json"),
                  QStringLiteral("{\"virtual\":true,\"objects\":{\"sounds/test.ogg\":{\"hash\":\"abcdef0123456789\",\"size\":4}}}"));
        writeText(spec.assetsDir + QStringLiteral("/objects/ab/abcdef0123456789"), QStringLiteral("ogg!"));
        const QString vroot = LaunchCommandBuilder::ensureVirtualAssets(spec.assetsDir, json, spec.instanceDir);
        QFile vf(vroot + QStringLiteral("/sounds/test.ogg"));
        vf.open(QIODevice::ReadOnly);
        check(QString::fromUtf8(vf.readAll()) == QStringLiteral("ogg!"), "legacy virtual assets mapped into virtual dir");
    }

    // 2. NativesExtractor
    {
        QTemporaryDir tmp;
        const QString root = tmp.path();
        const QString stagingDir = root + QStringLiteral("/jar-src");
        writeText(stagingDir + QStringLiteral("/lwjgl.dll"), QStringLiteral("native-binary-v1"));
        writeText(stagingDir + QStringLiteral("/META-INF/MANIFEST.MF"), QStringLiteral("Manifest-Version: 1.0"));
        writeText(stagingDir + QStringLiteral("/META-INF/OLD.SF"), QStringLiteral("signature"));
        const QString jarPath = root + QStringLiteral("/natives.jar");
        makeZipFromDir(stagingDir, jarPath);

        QJsonObject json{
            {QStringLiteral("libraries"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("name"), QStringLiteral("org.lwjgl:lwjgl:3.3.1")},
                    {QStringLiteral("natives"), QJsonObject{{QStringLiteral("windows"), QStringLiteral("natives-windows")}}},
                    {QStringLiteral("downloads"), QJsonObject{{QStringLiteral("classifiers"), QJsonObject{
                        {QStringLiteral("natives-windows"), QJsonObject{{QStringLiteral("path"), QStringLiteral("dummy/natives.jar")}}}
                    }}}}
                }
            }}
        };
        // Windows classifier 在 Linux 不会被 nativeDownload 选中，改用对应平台键
        const QString osKey = QSysInfo::kernelType() == QLatin1String("winnt") ? QStringLiteral("windows") : QStringLiteral("linux");
        json[QStringLiteral("libraries")] = QJsonArray{QJsonObject{
            {QStringLiteral("name"), QStringLiteral("org.lwjgl:lwjgl:3.3.1")},
            {QStringLiteral("natives"), QJsonObject{{osKey, QStringLiteral("natives-linux")}}},
            {QStringLiteral("downloads"), QJsonObject{{QStringLiteral("classifiers"), QJsonObject{
                {QStringLiteral("natives-linux"), QJsonObject{{QStringLiteral("path"), QStringLiteral("dummy/natives.jar")}}}
            }}}}
        }};
        const QString libsDir = root + QStringLiteral("/libraries");
        // 直接把压缩包放到期望路径
        QDir().mkpath(libsDir + QStringLiteral("/dummy"));
        QFile::remove(libsDir + QStringLiteral("/dummy/natives.jar"));
        check(QFile::copy(jarPath, libsDir + QStringLiteral("/dummy/natives.jar")), "test native jar placed into libraries dir");

        const QString nativesDir = root + QStringLiteral("/inst-natives");
        writeText(nativesDir + QStringLiteral("/stale-old.dll"), QStringLiteral("stale"));
        QString err;
        check(NativesExtractor::extract(json, libsDir, nativesDir, &err), "NativesExtractor extracts without error");
        check(QFileInfo::exists(nativesDir + QStringLiteral("/lwjgl.dll")), "native dll extracted");
        check(!QFileInfo::exists(nativesDir + QStringLiteral("/META-INF/MANIFEST.MF")), "META-INF not extracted into natives dir");
        check(!QFileInfo::exists(nativesDir + QStringLiteral("/stale-old.dll")), "stale native file cleaned");

        // 更新已变化的 native 文件
        writeText(nativesDir + QStringLiteral("/lwjgl.dll"), QStringLiteral("x"));
        check(NativesExtractor::extract(json, libsDir, nativesDir, &err), "NativesExtractor re-sync ok");
        QFile nf(nativesDir + QStringLiteral("/lwjgl.dll"));
        nf.open(QIODevice::ReadOnly);
        check(QString::fromUtf8(nf.readAll()) == QStringLiteral("native-binary-v1"), "outdated native overwritten");
    }

    // 3. ModMetadata
    {
        QTemporaryDir tmp;
        const QString root = tmp.path();

        const QString neoDir = root + QStringLiteral("/neo-src");
        writeText(neoDir + QStringLiteral("/META-INF/neoforge.mods.toml"), QStringLiteral(
            "modLoader=\"javafml\"\nloaderVersion=\"[50,)\"\n\n[[mods]]\nmodId=\"neotest\"\n"
            "displayName = \"Neo \\\"Test\\\" Mod\"\nversion = \"${file.jarVersion}\"\n"
            "description = \"first line # inside string\"\nlogoFile = \"/textures/logo.png\"\n\n"
            "[[dependencies.neotest]]\nmodId=\"minecraft\"\nversionRange=\"[1.20.1]\"\n"));
        writeText(neoDir + QStringLiteral("/META-INF/MANIFEST.MF"), QStringLiteral("Manifest-Version: 1.0\r\nImplementation-Version: 2.3.4\r\n"));
        writeText(neoDir + QStringLiteral("/textures/logo.png"), QStringLiteral("fakepng"));
        const QString neoJar = root + QStringLiteral("/neotest.jar");
        makeZipFromDir(neoDir, neoJar);
        const auto neoMeta = modmeta::parseJar(neoJar);
        check(neoMeta.id == QStringLiteral("neotest") && neoMeta.name == QStringLiteral("Neo \"Test\" Mod"), "NeoForge toml modId and escaped displayName parsed");
        check(neoMeta.version == QStringLiteral("2.3.4"), "NeoForge ${file.jarVersion} resolved from MANIFEST");
        check(neoMeta.description == QStringLiteral("first line # inside string"), "TOML # inside quotes not treated as comment");
        check(neoMeta.iconEntry == QStringLiteral("textures/logo.png"), "NeoForge logoFile leading slash normalized");

        const QString qDir = root + QStringLiteral("/q-src");
        writeText(qDir + QStringLiteral("/quilt.mod.json"), QStringLiteral(
            "{\"schema_version\":1,\"quilt_loader\":{\"id\":\"qtest\",\"version\":\"1.2.0\",\"metadata\":"
            "{\"name\":\"Quilt Mod\",\"description\":\"qd\",\"icon\":{\"32x32\":\"assets/icon.png\"}}}}"));
        const QString qJar = root + QStringLiteral("/quilt.jar");
        makeZipFromDir(qDir, qJar);
        const auto qMeta = modmeta::parseJar(qJar);
        check(qMeta.loader == QStringLiteral("quilt") && qMeta.name == QStringLiteral("Quilt Mod") && qMeta.iconEntry == QStringLiteral("assets/icon.png"),
              "quilt.mod.json metadata object icon and name parsed");

        const QString fDir = root + QStringLiteral("/f-src");
        writeText(fDir + QStringLiteral("/fabric.mod.json"), QStringLiteral(
            "{\"id\":\"fmod\",\"version\":\"0.9\",\"name\":\"FabricMod\",\"description\":{\"zh_cn\":\"中文描述\",\"en_us\":\"desc\"}}"));
        const QString fJar = root + QStringLiteral("/fabric.jar");
        makeZipFromDir(fDir, fJar);
        const auto fMeta = modmeta::parseJar(fJar);
        check(fMeta.description == QStringLiteral("中文描述"), "fabric localized description object handled");

        const QString modsRoot = root + QStringLiteral("/instance");
        QDir().mkpath(modsRoot + QStringLiteral("/mods"));
        QFile::copy(neoJar, modsRoot + QStringLiteral("/mods/neotest.jar"));
        QFile::copy(fJar, modsRoot + QStringLiteral("/mods/fabric.jar"));
        const auto list = modmeta::instanceModsList(modsRoot, {{QStringLiteral("fabric.jar"), QVariantMap{{QStringLiteral("versionNumber"), QStringLiteral("1.0")}}}}, tmp.path() + QStringLiteral("/icons"));
        check(list.size() == 2 && list.first().toMap().value(QStringLiteral("hasUpdate")).toBool(), "instanceModsList sorts updatable mods first and exposes flags");
        check(list.first().toMap().value(QStringLiteral("file")).toString() == QStringLiteral("fabric.jar"), "updatable fabric.jar sorted first");
    }

    // 4. JavaManager 位数与版本探测（用假 java 脚本验证）
#ifndef Q_OS_WIN
    {
        QTemporaryDir tmp;
        const QString script32 = tmp.path() + QStringLiteral("/fake-java32");
        writeText(script32, QStringLiteral("#!/bin/sh\necho 'openjdk version \"1.8.0_392\"' >&2\necho '    os.arch = x86' >&2\necho 'Java(TM) SE Runtime Environment' >&2\n"));
        QFile::setPermissions(script32, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
        JavaManager jm;
        bool is64 = true;
        const int major = jm.probeMajorSync(script32, nullptr, nullptr, &is64);
        check(major == 8 && !is64, "JavaManager probe detects Java 8 32-bit");

        const QString script21 = tmp.path() + QStringLiteral("/fake-java21");
        writeText(script21, QStringLiteral("#!/bin/sh\necho 'openjdk version \"21.0.2\" 2024-01-16' >&2\necho '    os.arch = amd64' >&2\n"));
        QFile::setPermissions(script21, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::ExeOther);
        const int major21 = jm.probeMajorSync(script21, nullptr, nullptr, &is64);
        check(major21 == 21 && is64, "JavaManager probe detects Java 21 64-bit");
    }
#endif

    if (failures == 0) std::cout << "All launch/mod tests passed.\n";
    return failures == 0 ? 0 : 1;
}

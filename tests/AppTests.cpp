#include "InstanceFiles.h"
#include "UpdateFeed.h"
#include "itsl3/NeoForgeCatalog.h"
#include "JavaCatalog.h"
#include "LaunchRules.h"
#include <QJsonValue>
#include <QSettings>
#include "VersionJson.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

QJsonObject library(const QString& name) {
    return QJsonObject{{"name", name}, {"downloads", QJsonObject{{"artifact", QJsonObject{{"path", name + ".jar"}}}}}};
}

void writeJson(const QString& path, const QJsonObject& object) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) throw std::runtime_error("cannot write fixture");
    file.write(QJsonDocument(object).toJson());
}

void testLaunchRules() {
    const QString host = LaunchRules::osName();
    const QString other = host == "windows" ? "linux" : "windows";

    // 无 rules 放行；平台不匹配的规则拒绝
    expect(LaunchRules::allow({}), "empty rules allow");
    expect(LaunchRules::allow(QJsonArray{QJsonObject{{"action", "allow"}, {"os", QJsonObject{{"name", host}}}}})
           , "host os rule allow");
    expect(!LaunchRules::allow(QJsonArray{QJsonObject{{"action", "allow"}, {"os", QJsonObject{{"name", other}}}}})
           , "other os rule deny");
    expect(!LaunchRules::allow(QJsonArray{QJsonObject{{"action", "deny"}}}), "explicit non-allow action denies");

    // 规则按顺序覆盖：先 allow 后针对其他平台的 disallow 不影响当前平台
    expect(LaunchRules::allow(QJsonArray{
               QJsonObject{{"action", "allow"}},
               QJsonObject{{"action", "disallow"}, {"os", QJsonObject{{"name", "osx"}, {"version", "^10\\.5\\.\\d$"}}}}})
           , "ordered rules allow host");

    // 架构规则：清单用 x86 表示 32 位
    if (LaunchRules::osArch() != "x86") {
        expect(!LaunchRules::allow(QJsonArray{QJsonObject{{"action", "allow"}, {"os", QJsonObject{{"arch", "x86"}}}}})
               , "arch x86 rule rejects 64-bit host");
    }
    expect(LaunchRules::allow(QJsonArray{QJsonObject{{"action", "allow"}, {"os", QJsonObject{{"arch", LaunchRules::osArch()}}}}})
           , "arch rule matches host");

    // features 未提供的键视为 false；has_custom_resolution 由启动器显式打开
    const QJsonArray resolutionRule{QJsonObject{
        {"action", "allow"}, {"features", QJsonObject{{"has_custom_resolution", true}}},
        {"value", QJsonArray{"--width", "854"}}}};
    expect(!LaunchRules::allow(resolutionRule), "feature rule off by default");
    expect(LaunchRules::allow(resolutionRule, {{"has_custom_resolution", true}}), "custom resolution feature enabled");

    // natives 分类器按平台 + 位数选择
    const bool is64 = LaunchRules::osArch() != "x86";
    const QString pickedKey = host == "windows" ? QString("natives-windows-") + (is64 ? "64" : "32")
                             : host == "osx" ? "natives-osx" : "natives-linux";
    QJsonObject classifiers;
    for (const auto& key : {"natives-windows-32", "natives-windows-64", "natives-osx", "natives-linux"}) {
        classifiers.insert(key, QJsonObject{{"path", QString(key) + ".jar"}});
    }
    QJsonObject legacyLib{
        {"name", "org.lwjgl.lwjgl:lwjgl-platform:2.9.4"},
        {"natives", QJsonObject{{"windows", "natives-windows-${arch}"}, {"osx", "natives-osx"}, {"linux", "natives-linux"}}},
        {"downloads", QJsonObject{{"classifiers", classifiers}}}};
    const auto native = LaunchRules::nativeDownload(legacyLib);
    expect(native.value("path").toString() == pickedKey + ".jar", "natives classifier follows host platform");
}

void testMerge() {
    QJsonObject parent{
        {"id", "1.20.1"},
        {"mainClass", "net.minecraft.client.main.Main"},
        {"type", "release"},
        {"assets", "5"},
        {"assetIndex", QJsonObject{{"id", "5"}, {"url", "https://example.invalid/index.json"}}},
        {"downloads", QJsonObject{{"client", QJsonObject{{"sha1", "abc"}}}}},
        {"arguments", QJsonObject{
            {"game", QJsonArray{"--username", "${auth_player_name}"}},
            {"jvm", QJsonArray{"-cp", "${classpath}"}}}},
        {"libraries", QJsonArray{library("lib:a:1"), library("lib:b:1")}}
    };
    QJsonObject child{
        {"id", "fabric-loader-0.15.11-1.20.1"},
        {"inheritsFrom", "1.20.1"},
        {"mainClass", "net.fabricmc.loader.impl.launch.knot.KnotClient"},
        {"arguments", QJsonObject{
            {"game", QJsonArray{"--fabric.game"}},
            {"jvm", QJsonArray{"-DFabricMcEmu= net.minecraft.client.main.Main "}}}},
        {"libraries", QJsonArray{
            QJsonObject{{"name", "lib:a:1"}, {"downloads", QJsonObject{{"artifact", QJsonObject{{"path", "override/a.jar"}}}}}},
            library("lib:c:3")}}
    };

    const auto merged = VersionJson::merge(parent, child);
    expect(merged.value("mainClass").toString() == "net.fabricmc.loader.impl.launch.knot.KnotClient", "child mainClass wins");
    expect(merged.value("id").toString() == "fabric-loader-0.15.11-1.20.1", "child id kept");
    expect(!merged.contains("inheritsFrom"), "inheritsFrom removed");
    expect(merged.value("assetIndex").toObject().value("id").toString() == "5", "parent assetIndex inherited");
    const auto libs = merged.value("libraries").toArray();
    expect(libs.size() == 3, "libraries merged and deduplicated");
    expect(libs[0].toObject().value("downloads").toObject().value("artifact").toObject().value("path").toString() == "override/a.jar",
           "child library overrides same name");
    expect(libs[1].toObject().value("name").toString() == "lib:c:3", "child-only library kept");
    expect(libs[2].toObject().value("name").toString() == "lib:b:1", "parent-only library kept");
    const auto args = merged.value("arguments").toObject();
    expect(args.value("game").toArray().size() == 3, "game arguments appended");
    expect(args.value("game").toArray().last().toString() == "--fabric.game", "child game arg last");
    expect(args.value("jvm").toArray().size() == 3, "jvm arguments appended");
}

void testResolve() {
    QTemporaryDir temp;
    expect(temp.isValid(), "temp dir");
    const QString root = temp.path() + "/versions";
    writeJson(root + "/1.20.1/1.20.1.json", QJsonObject{
        {"id", "1.20.1"}, {"type", "release"}, {"mainClass", "net.minecraft.client.main.Main"},
        {"assets", "5"},
        {"libraries", QJsonArray{library("lib:parent:1")}}});
    writeJson(root + "/fabric-loader-0.15.11-1.20.1/fabric-loader-0.15.11-1.20.1.json", QJsonObject{
        {"id", "fabric-loader-0.15.11-1.20.1"}, {"inheritsFrom", "1.20.1"}, {"type", "release"},
        {"mainClass", "net.fabricmc.loader.impl.launch.knot.KnotClient"},
        {"libraries", QJsonArray{library("net.fabricmc:fabric-loader:0.15.11")}}});

    QString error;
    const auto resolved = VersionJson::resolve(root, "fabric-loader-0.15.11-1.20.1", &error);
    expect(!resolved.isEmpty() && error.isEmpty(), "resolve loader version");
    expect(resolved.value("mainClass").toString().contains("fabricmc"), "resolved mainClass");
    expect(resolved.value("id").toString() == "fabric-loader-0.15.11-1.20.1", "resolved id");
    expect(resolved.value("libraries").toArray().size() == 2, "resolved libraries");
    expect(VersionJson::clientJarId(resolved, "fabric-loader-0.15.11-1.20.1") == "1.20.1", "client jar falls back to parent");

    // Forge 1.17+（BootstrapLauncher）不回退父版本客户端 jar，避免与 FML 的 minecraft 模块冲突
    writeJson(root + "/1.20.1-forge-47.4.32/1.20.1-forge-47.4.32.json", QJsonObject{
        {"id", "1.20.1-forge-47.4.32"}, {"inheritsFrom", "1.20.1"}, {"type", "release"},
        {"mainClass", "cpw.mods.bootstraplauncher.BootstrapLauncher"}});
    const auto forge = VersionJson::resolve(root, "1.20.1-forge-47.4.32", &error);
    expect(!forge.isEmpty() && forge.value("jar").toString().isEmpty(), "bootstrap loader keeps no parent jar");
    expect(VersionJson::clientJarId(forge, "1.20.1-forge-47.4.32") == "1.20.1-forge-47.4.32",
           "bootstrap loader main jar is instance itself");

    expect(VersionJson::resolve(root, "missing", &error).isEmpty() && !error.isEmpty(), "missing version reports error");

    // 循环继承应被拒绝而不是无限递归
    writeJson(root + "/loop-a/loop-a.json", QJsonObject{{"id", "loop-a"}, {"inheritsFrom", "loop-b"}});
    writeJson(root + "/loop-b/loop-b.json", QJsonObject{{"id", "loop-b"}, {"inheritsFrom", "loop-a"}});
    expect(VersionJson::resolve(root, "loop-a", &error).isEmpty() && error.contains("循环"), "cycle rejected");
}

void testJavaCatalog() {
    const QString url = JavaCatalog::adoptiumUrl(17, "windows", "x64");
    expect(url.startsWith("https://api.adoptium.net/v3/assets/latest/17/hotspot?"), "adoptium endpoint");
    expect(url.contains("architecture=x64") && url.contains("image_type=jre") && url.contains("os=windows")
               && url.contains("vendor=eclipse"), "adoptium query parameters");

    const QByteArray json = R"([
      {"binary":{"package":{"checksum":"ABCDEF","link":"https://example.invalid/jre-17.zip","name":"OpenJDK17U-jre_x64_windows_hotspot.zip","size":43765432}}
      ,"version":{"semver":"17.0.21+2"},"release_name":"jdk-17.0.21.1+2"}
    ])";
    JavaCatalogAsset asset;
    QString error;
    expect(JavaCatalog::parseAdoptium(json, &asset, &error), "parse adoptium response");
    expect(asset.url == "https://example.invalid/jre-17.zip", "adoptium link");
    expect(asset.sha256 == "abcdef", "checksum lowercased");
    expect(asset.name == "OpenJDK17U-jre_x64_windows_hotspot.zip", "package name");
    expect(asset.version == "17.0.21+2", "semver preferred");
    expect(asset.size == 43765432, "package size");

    expect(!JavaCatalog::parseAdoptium("not json", &asset, &error) && !error.isEmpty(), "invalid json rejected");
    expect(!JavaCatalog::parseAdoptium("[]", &asset, &error) && error.contains("没有找到"), "empty list rejected");
    expect(!JavaCatalog::parseAdoptium(R"([{"binary":{"package":{}}}])", &asset, &error)
               && error.contains("下载地址"), "missing link rejected");

    const QByteArray fallbackName = R"([{"binary":{"package":{"link":"https://example.invalid/OpenJDK21U-jre_x64_linux_hotspot_21.0.5_11.tar.gz"}},"release_name":"jdk-21.0.5+11"}])";
    expect(JavaCatalog::parseAdoptium(fallbackName, &asset, &error), "parse minimal response");
    expect(asset.name == "OpenJDK21U-jre_x64_linux_hotspot_21.0.5_11.tar.gz", "name derived from link");
    expect(asset.version == "jdk-21.0.5+11", "release name fallback");
    expect(asset.sha256.isEmpty(), "checksum optional");
}

void testInstanceFiles() {
    QTemporaryDir temp;
    expect(temp.isValid(), "temp dir for instance files");
    const QString root = temp.path();
    const QString oldId = "1.20.1";
    const auto writeText = [](const QString& path, const QByteArray& data) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        expect(file.open(QIODevice::WriteOnly), "write fixture file");
        file.write(data);
    };
    writeJson(root + "/versions/" + oldId + "/" + oldId + ".json",
              QJsonObject{{"id", oldId}, {"type", "release"}, {"mainClass", "net.minecraft.client.main.Main"}});
    writeText(root + "/versions/" + oldId + "/" + oldId + ".jar", "jar-bytes");
    writeText(root + "/versions/" + oldId + "/natives/lwjgl.dll", "native");
    writeText(root + "/instances/" + oldId + "/saves/world/level.dat", "save-data");
    writeText(root + "/instances/" + oldId + "/mods/example.jar", "mod-bytes");
    {
        QSettings ini(root + "/instances/" + oldId + "/instance.ini", QSettings::IniFormat);
        ini.setValue("instance/name", "MyWorld");
        ini.setValue("instance/favorite", true);
        ini.setValue("launch/memoryMb", 3072);
        ini.sync();
    }
    const QString childId = "1.20.1-forge-47.4.32";
    writeJson(root + "/versions/" + childId + "/" + childId + ".json",
              QJsonObject{{"id", childId}, {"inheritsFrom", oldId}, {"jar", oldId}});

    QString error;
    expect(!InstanceFiles::validateId("", &error) && !error.isEmpty(), "empty id rejected");
    expect(!InstanceFiles::validateId("..", &error), "dotdot id rejected");
    expect(!InstanceFiles::validateId("a/b", &error), "slash id rejected");
    expect(!InstanceFiles::validateId("bad:name", &error), "colon id rejected");
    expect(!InstanceFiles::validateId("con", &error), "reserved device name rejected");
    expect(!InstanceFiles::validateId(QString(65, 'a'), &error), "too long id rejected");
    expect(!InstanceFiles::validateId("trailing.", &error), "trailing dot rejected");
    expect(InstanceFiles::validateId(QString::fromUtf8("My Forge 1.20.1-测试"), &error), "unicode and spaces allowed");

    expect(!InstanceFiles::renameInstance(root, oldId, "", &error), "rename to empty rejected");
    expect(!InstanceFiles::renameInstance(root, oldId, "a|b", &error), "rename invalid char rejected");
    expect(!InstanceFiles::renameInstance(root, oldId, childId, &error), "rename to existing rejected");
    expect(!InstanceFiles::renameInstance(root, oldId, oldId, &error), "rename to same rejected");
    const QString renamed = QString::fromUtf8("1.21 测试版");
    expect(InstanceFiles::renameInstance(root, oldId, renamed, &error), "rename succeeds");
    expect(!QDir(root + "/versions/" + oldId).exists(), "old version dir gone");
    expect(QFile::exists(root + "/versions/" + renamed + "/" + renamed + ".json"), "version json renamed");
    expect(QFile::exists(root + "/versions/" + renamed + "/" + renamed + ".jar"), "version jar renamed");
    expect(!QFile::exists(root + "/versions/" + renamed + "/" + oldId + ".json"), "old json filename gone");
    expect(QFile::exists(root + "/versions/" + renamed + "/natives/lwjgl.dll"), "natives preserved");
    {
        QFile file(root + "/versions/" + renamed + "/" + renamed + ".json");
        expect(file.open(QIODevice::ReadOnly), "read renamed json");
        expect(QJsonDocument::fromJson(file.readAll()).object().value("id").toString() == renamed, "json id updated");
    }
    {
        QFile file(root + "/versions/" + childId + "/" + childId + ".json");
        expect(file.open(QIODevice::ReadOnly), "read child json");
        const auto child = QJsonDocument::fromJson(file.readAll()).object();
        expect(child.value("inheritsFrom").toString() == renamed, "child inheritsFrom updated");
        expect(child.value("jar").toString() == renamed, "child jar reference updated");
    }
    expect(QFile::exists(root + "/instances/" + renamed + "/saves/world/level.dat"), "instance saves preserved");
    expect(QFile::exists(root + "/instances/" + renamed + "/mods/example.jar"), "instance mods preserved");
    expect(!QDir(root + "/instances/" + oldId).exists(), "old instance dir gone");

    QString copyId;
    expect(InstanceFiles::copyInstance(root, renamed, &copyId, &error), "copy succeeds");
    expect(copyId == renamed + "-copy", "copy id generated");
    expect(QFile::exists(root + "/versions/" + copyId + "/" + copyId + ".jar"), "copied jar renamed");
    expect(!QFile::exists(root + "/versions/" + copyId + "/" + renamed + ".jar"), "copied old jar name gone");
    expect(QFile::exists(root + "/instances/" + copyId + "/saves/world/level.dat"), "copied instance saves");
    expect(QFile::exists(root + "/instances/" + copyId + "/mods/example.jar"), "copied instance mods");
    {
        QFile file(root + "/versions/" + copyId + "/" + copyId + ".json");
        expect(file.open(QIODevice::ReadOnly), "read copy json");
        expect(QJsonDocument::fromJson(file.readAll()).object().value("id").toString() == copyId, "copy id in json");
        QSettings ini(root + "/instances/" + copyId + "/instance.ini", QSettings::IniFormat);
        expect(ini.value("instance/name").toString().isEmpty(), "copy clears custom name");
        expect(!ini.value("instance/favorite", false).toBool(), "copy clears favorite");
        expect(ini.value("launch/memoryMb").toInt() == 3072, "copy keeps launch settings");
    }
    QString secondCopy;
    expect(InstanceFiles::copyInstance(root, renamed, &secondCopy, &error) && secondCopy == renamed + "-copy2",
           "copy increments suffix");
    expect(QFile::exists(root + "/instances/" + renamed + "/saves/world/level.dat"), "original intact after copy");

    expect(!InstanceFiles::removeInstance(root, "missing-instance", &error), "remove missing rejected");
    expect(!InstanceFiles::removeInstance(root, "../outside", &error), "remove traversal rejected");
    expect(InstanceFiles::removeInstance(root, copyId, &error), "remove copy succeeds");
    expect(!QDir(root + "/versions/" + copyId).exists() && !QDir(root + "/instances/" + copyId).exists(),
           "copy version and instance dirs removed");
    expect(QDir(root + "/versions/" + renamed).exists() && QDir(root + "/instances/" + renamed).exists(),
           "original survives copy removal");
    expect(InstanceFiles::removeInstance(root, childId, &error), "remove child succeeds");
    expect(QDir(root + "/versions/" + renamed).exists(), "base survives child removal");
}

void testNeoForgeCatalog() {
    using itsl3::NeoForgeCatalog;
    expect(NeoForgeCatalog::isLegacy("1.20.1") && !NeoForgeCatalog::isLegacy("1.20.4"), "legacy game detection");
    expect(NeoForgeCatalog::metadataUrl("1.20.1")
               == "https://maven.neoforged.net/releases/net/neoforged/forge/maven-metadata.xml", "legacy metadata url");
    expect(NeoForgeCatalog::metadataUrl("1.21.1")
               == "https://maven.neoforged.net/releases/net/neoforged/neoforge/maven-metadata.xml", "modern metadata url");

    const std::string xml = "<metadata><versioning><versions>"
                            "<version>21.1.100</version><version>21.10.2</version>"
                            "<version>21.1.268-beta</version><version>20.4.253</version>"
                            "<version>21.1.267</version></versions></versioning></metadata>";
    const auto versions = NeoForgeCatalog::parseMetadata(xml);
    expect(versions.size() == 5, "parse maven metadata versions");
    expect(NeoForgeCatalog::selectVersion("1.21.1", versions) == "21.1.267", "select latest stable matching prefix");
    const std::vector<std::string> noPatch{"21.0.10", "21.1.5"};
    expect(NeoForgeCatalog::selectVersion("1.21", noPatch) == "21.0.10", "1.21 maps to 21.0 prefix");
    expect(NeoForgeCatalog::selectVersion("1.20.4", versions) == "20.4.253", "select 20.4 build");
    expect(NeoForgeCatalog::selectVersion("1.21.1", versions, "21.1.100") == "21.1.100", "explicit version honored");
    expect(NeoForgeCatalog::selectVersion("1.21.1", versions, "21.4.1").empty(), "mismatched explicit version rejected");
    expect(NeoForgeCatalog::selectVersion("1.20", versions).empty(), "unsupported game version rejected");

    const std::vector<std::string> legacy{"1.20.1-47.1.99", "1.20.1-47.1.106", "1.20.1-47.2.1"};
    expect(NeoForgeCatalog::selectVersion("1.20.1", legacy) == "1.20.1-47.2.1", "legacy latest");
    expect(NeoForgeCatalog::selectVersion("1.20.1", legacy, "47.1.99") == "1.20.1-47.1.99",
           "legacy short version accepted");
    expect(NeoForgeCatalog::installerFileVersion("1.20.1", "47.1.106") == "1.20.1-47.1.106",
           "legacy installer file version prefixed");
    expect(NeoForgeCatalog::installerUrl("1.20.1", "47.1.106")
               == "https://maven.neoforged.net/releases/net/neoforged/forge/1.20.1-47.1.106/forge-1.20.1-47.1.106-installer.jar",
           "legacy installer url");
    expect(NeoForgeCatalog::installerUrl("1.21.1", "21.1.267")
               == "https://maven.neoforged.net/releases/net/neoforged/neoforge/21.1.267/neoforge-21.1.267-installer.jar",
           "modern installer url");
    expect(NeoForgeCatalog::requiredJavaMajor("1.20.1") == 17
               && NeoForgeCatalog::requiredJavaMajor("1.20.4") == 17
               && NeoForgeCatalog::requiredJavaMajor("1.20.6") == 21
               && NeoForgeCatalog::requiredJavaMajor("1.21.1") == 21,
           "required java major");
}

void testUpdateFeed() {
    const QString sha(64, QChar('a'));
    const QJsonObject manifest{
        {"version", "0.2.1"},
        {"tag", "v0.2.1"},
        {"notes", "修复若干问题"},
        {"publishedAt", "2026-12-20"},
        {"downloadUrl", "https://github.com/8555uuy/itsl3/releases/download/v0.2.1/itsl3-0.2.1-win64.zip"},
        {"pageUrl", "https://github.com/8555uuy/itsl3/releases/tag/v0.2.1"},
        {"sha256", sha},
        {"size", 43347368},
        {"mandatory", false},
    };
    QVariantMap info;
    QString error;
    expect(UpdateFeed::parseUpdateManifest(QJsonDocument(manifest).toJson(), false, &info, &error),
           "parse valid update manifest");
    expect(info.value("version").toString() == "0.2.1" && info.value("size").toLongLong() == 43347368,
           "manifest fields");
    expect(info.value("hasChecksum").toBool() && !info.value("manualOnly").toBool(), "checksum allows auto update");
    expect(info.value("downloadUrl").toString().endsWith("itsl3-0.2.1-win64.zip"), "https download url kept");

    // 便携单 EXE 更新包选择：EXE 模式优先 exeDownloadUrl，缺失或非法时回退 zip
    const QString exeSha(64, QChar('b'));
    QJsonObject exeManifest = manifest;
    exeManifest["exeDownloadUrl"] = "https://github.com/8555uuy/itsl3/releases/download/v0.2.1/itsl3-0.2.1-win64.exe";
    exeManifest["exeSha256"] = exeSha;
    exeManifest["exeSize"] = 30917705;
    exeManifest["exeSignature"] = "sig-exe";
    expect(UpdateFeed::parseUpdateManifest(QJsonDocument(exeManifest).toJson(), false, &info, &error),
           "parse exe update manifest");
    expect(info.value("hasExePackage").toBool(), "exe package fields recognized");
    const QVariantMap exePkg = UpdateFeed::selectPackage(info, true, false);
    expect(exePkg.value("ok").toBool() && exePkg.value("kind").toString() == "exe"
               && exePkg.value("url").toString().endsWith(".exe")
               && exePkg.value("sha256").toString() == exeSha
               && exePkg.value("size").toLongLong() == 30917705
               && exePkg.value("signature").toString() == "sig-exe",
           "portable exe prefers exe package");
    const QVariantMap zipPkg = UpdateFeed::selectPackage(info, false, false);
    expect(zipPkg.value("kind").toString() == "zip" && zipPkg.value("url").toString().endsWith(".zip"),
           "zip mode selects zip package");

    QVariantMap badExe = info;
    badExe.insert("exeSha256", "not-a-hash");
    const QVariantMap fallbackZip = UpdateFeed::selectPackage(badExe, true, false);
    expect(fallbackZip.value("ok").toBool() && fallbackZip.value("kind").toString() == "zip",
           "invalid exe sha falls back to zip package");
    badExe.insert("exeDownloadUrl", "http://example.com/a.exe");
    expect(UpdateFeed::selectPackage(badExe, true, false).value("kind").toString() == "zip",
           "insecure exe url falls back to zip package");

    // 多源择优：任一镜像缓存停在旧版时仍选中最高版本
    QVariantMap oldFeed = info;
    oldFeed.insert("version", "1.1.0");
    QVariantMap midFeed = info;
    midFeed.insert("version", "1.2.0");
    QVariantMap highFeed = info;
    highFeed.insert("version", "1.2.1");
    const QVariantMap best = UpdateFeed::pickBestManifest({midFeed, oldFeed, highFeed});
    expect(best.value("version").toString() == "1.2.1", "pickBestManifest selects highest version");
    expect(UpdateFeed::pickBestManifest({oldFeed}).value("version").toString() == "1.1.0", "pickBestManifest single stale source");
    expect(UpdateFeed::pickBestManifest({}).isEmpty(), "pickBestManifest empty list");

    QJsonObject httpManifest = manifest;
    httpManifest["downloadUrl"] = "http://example.com/itsl3.zip";
    expect(UpdateFeed::parseUpdateManifest(QJsonDocument(httpManifest).toJson(), false, &info, &error),
           "parse http manifest");
    expect(info.value("downloadUrl").toString().isEmpty() && info.value("manualOnly").toBool(),
           "insecure url rejected by default");
    expect(UpdateFeed::parseUpdateManifest(QJsonDocument(httpManifest).toJson(), true, &info, &error)
               && info.value("downloadUrl").toString() == "http://example.com/itsl3.zip",
           "http allowed for local test feed");

    QJsonObject noHash = manifest;
    noHash.remove("sha256");
    expect(UpdateFeed::parseUpdateManifest(QJsonDocument(noHash).toJson(), false, &info, &error)
               && info.value("manualOnly").toBool() && !info.value("hasChecksum").toBool(),
           "missing checksum requires manual install");
    expect(!UpdateFeed::parseUpdateManifest(R"({"version":"bad..version"})", false, &info, &error)
               && !error.isEmpty(),
           "invalid version rejected");
    expect(!UpdateFeed::parseUpdateManifest("not-json", false, &info, &error), "invalid json rejected");

    const QJsonArray announcements{
        QJsonObject{{"id", "old"}, {"title", "旧公告"}, {"date", "2026-12-01"}, {"content", "old"}},
        QJsonObject{{"id", "pinned"}, {"title", "置顶公告"}, {"date", "2026-12-10"}, {"pinned", true},
                    {"level", "important"}, {"link", "https://github.com/8555uuy/itsl3/releases"},
                    {"linkText", "查看发布页"}},
        QJsonObject{{"id", "future"}, {"title", "未来版本公告"}, {"minVersion", "0.3.0"}},
        QJsonObject{{"id", "disabled"}, {"title", "停用公告"}, {"enabled", false}},
        QJsonObject{{"id", "badlink"}, {"title", "外链校验"}, {"link", "javascript:alert(1)"}},
        QJsonObject{{"id", "pinned"}, {"title", "重复 ID"}},
    };
    const QVariantList items = UpdateFeed::parseAnnouncements(
        QJsonDocument(QJsonObject{{"announcements", announcements}}).toJson(), "0.2.1", &error);
    expect(error.isEmpty() && items.size() == 3, "filter invalid, future, disabled and duplicate announcements");
    expect(items[0].toMap().value("id").toString() == "pinned"
               && items[0].toMap().value("level").toString() == "important",
           "pinned announcement sorted first");
    expect(items[1].toMap().value("id").toString() == "old", "date sorted descending");
    expect(items[2].toMap().value("id").toString() == "badlink"
               && items[2].toMap().value("link").toString().isEmpty(),
           "non-http announcement link cleared");
    expect(UpdateFeed::parseAnnouncements("[]", "0.2.1", &error).isEmpty() && error.isEmpty(),
           "empty announcement array accepted");
    expect(UpdateFeed::parseAnnouncements("bad", "0.2.1", &error).isEmpty() && !error.isEmpty(),
           "invalid announcement json rejected");
}

} // namespace

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    expect(VersionJson::mavenPath("net.fabricmc:fabric-loader:0.20.1")
               == "net/fabricmc/fabric-loader/0.20.1/fabric-loader-0.20.1.jar", "maven path");
    expect(VersionJson::mavenPath("net.minecraftforge:mergetool:1.1.5:api")
               == "net/minecraftforge/mergetool/1.1.5/mergetool-1.1.5-api.jar", "maven path classifier");
    expect(VersionJson::mavenPath("").isEmpty() && VersionJson::mavenPath("bad").isEmpty(), "invalid maven name");
    testMerge();
    testLaunchRules();
    testResolve();
    testJavaCatalog();
    testInstanceFiles();
    testNeoForgeCatalog();
    testUpdateFeed();
    std::cout << "All itsl3 app tests passed.\n";
    return 0;
}

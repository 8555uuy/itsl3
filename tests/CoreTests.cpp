#include "itsl3/AppVersion.h"
#include "itsl3/CrashDoctor.h"
#include "itsl3/DownloadScheduler.h"
#include "itsl3/DownloadSource.h"
#include "itsl3/JavaRecommendation.h"
#include "itsl3/JavaRequirement.h"
#include "itsl3/LevelDat.h"
#include "itsl3/JavaRuntime.h"
#include "itsl3/LaunchPlan.h"
#include "itsl3/OfflineProfile.h"
#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include "itsl3/TarGzArchive.h"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#ifndef _WIN32
#include <sys/stat.h>
#endif

using namespace itsl3;

namespace {

std::vector<unsigned char> decodeBase64(const std::string& input) {
    const std::string table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<unsigned char> out;
    int buffer = 0, bits = 0;
    for (const char c : input) {
        if (c == '=') break;
        const auto pos = table.find(c);
        if (pos == std::string::npos) continue;
        buffer = (buffer << 6) | static_cast<int>(pos);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<unsigned char>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

// Python zipfile 生成：a.txt（stored）、dir/b.txt（deflate）、dir/（目录）、../evil.txt（越界条目）
const std::string kFixtureZipBase64 =
    "UEsDBBQAAAAAAAAAIQCjUqLMDAAAAAwAAAAFAAAAYS50eHRoZWxsbyBpdHNsMwpQSwMEFAAAAAgAAAAhAIJLk6wvAAAAUAoAAAkAAABkaXIvYi50eHTLLCnOMdZNSU3LSSxJ1S1IrMzJT0zRzRwVHRUdFR0VHRUdFR0VHRUdFR0VJUoUAFBLAwQUAAAAAAAAACEA+zkrggMAAAADAAAACwAAAC4uL2V2aWwudHh0YmFkUEsDBBQAAAAAAAAAIQAAAAAAAAAAAAAAAAAEAAAAZGlyL1BLAQIUAxQAAAAAAAAAIQCjUqLMDAAAAAwAAAAFAAAAAAAAAAAAAACAAQAAAABhLnR4dFBLAQIUAxQAAAAIAAAAIQCCS5OsLwAAAFAKAAAJAAAAAAAAAAAAAACAAS8AAABkaXIvYi50eHRQSwECFAMUAAAAAAAAACEA+zkrggMAAAADAAAACwAAAAAAAAAAAAAAgAGFAAAALi4vZXZpbC50eHRQSwECFAMUAAAAAAAAACEAAAAAAAAAAAAAAAAABAAAAAAAAAAAAAAAgAGxAAAAZGlyL1BLBQYAAAAABAAEANUAAADTAAAAAAA=";

} // namespace

void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    expect(OfflineProfile::isValidName("Steve_2026"), "valid offline name");
    expect(!OfflineProfile::isValidName("bad name"), "space is rejected");
    expect(!OfflineProfile::isValidName("ab"), "short name is rejected");
    expect(OfflineProfile::uuidFromMd5Hex("00112233445566778899aabbccddeeff") == "00112233-4455-3677-8899-aabbccddeeff", "UUID v3 bits");

    expect(JavaRecommendation::featureForGameVersion("1.16.5") == 8, "Java 8");
    expect(JavaRecommendation::featureForGameVersion("1.18.2") == 17, "Java 17");
    expect(JavaRecommendation::featureForGameVersion("1.20.1") == 17, "1.20.1 uses Java 17");
    expect(JavaRecommendation::featureForGameVersion("1.20.2") == 21, "1.20.2 uses Java 21");
    expect(JavaRecommendation::featureForGameVersion("1.21.4") == 21, "Java 21");

    // Java 版本识别与匹配
    const auto legacy = JavaRuntime::parseVersionOutput(
        "java version \"1.8.0_392\"\nJava(TM) SE Runtime Environment (build 1.8.0_392-b08)\nJava HotSpot(TM) 64-Bit Server VM");
    expect(legacy.valid() && legacy.major == 8 && legacy.version == "1.8.0_392", "parse Java 8 output");
    expect(legacy.vendor == "Oracle", "detect Oracle vendor");
    const auto temurin = JavaRuntime::parseVersionOutput(
        "openjdk version \"17.0.9\" 2023-10-17\nOpenJDK Runtime Environment Temurin-17.0.9+9 (build 17.0.9+9)\nOpenJDK 64-Bit Server VM Temurin-17.0.9+9");
    expect(temurin.major == 17 && temurin.version == "17.0.9" && temurin.vendor == "Eclipse Adoptium", "parse Temurin 17 output");
    const auto modern = JavaRuntime::parseVersionOutput("openjdk version \"21\" 2023-09-19\nOpenJDK Runtime Environment Microsoft-1234");
    expect(modern.major == 21 && modern.vendor == "Microsoft OpenJDK", "parse Java 21 output");
    expect(!JavaRuntime::parseVersionOutput("not a java version").valid(), "invalid output rejected");
    expect(JavaRuntime::parseMajorFromVersion("1.8.0_392") == 8, "major from legacy version");
    expect(JavaRuntime::parseMajorFromVersion("21.0.2+13") == 21, "major from modern version");
    expect(JavaRuntime::selectBestIndex({8, 17, 21}, 17) == 1, "prefer exact major");
    expect(JavaRuntime::selectBestIndex({8, 21}, 17) == 1, "prefer closest higher major");
    expect(JavaRuntime::selectBestIndex({8, 11, 21}, 17) == 2, "smallest higher major among several");
    expect(JavaRuntime::selectBestIndex({8, 11}, 17) == 1, "fall back to largest lower major");
    expect(JavaRuntime::selectBestIndex({}, 17) == -1, "no candidate yields -1");
    expect(JavaRuntime::selectBestIndex({8, 17}, 8) == 0 && JavaRuntime::selectBestIndex({21, 17}, 17) == 1, "exact match regardless of order");

    const auto mirror = DownloadSource::mirrorUrl("https://libraries.minecraft.net/com/example/a.jar");
    expect(mirror == "https://bmclapi2.bangbang93.com/maven/com/example/a.jar", "library mirror");
    expect(DownloadSource::candidates("https://piston-data.mojang.com/a", SourceMode::Auto).size() == 2, "auto source fallback");
    expect(DownloadSource::mirrorUrl("https://maven.minecraftforge.net/net/minecraftforge/forge/x.jar")
               == "https://bmclapi2.bangbang93.com/maven/net/minecraftforge/forge/x.jar",
           "forge maven mirror");
    expect(DownloadSource::mirrorUrl("https://api.modrinth.com/v2/search?query=x")
               == "https://mod.mcimirror.top/modrinth/v2/search?query=x",
           "modrinth api mirror keeps path and query");
    expect(DownloadSource::mirrorUrl("https://cdn.modrinth.com/data/AANobbMI/versions/a/sodium.jar")
               == "https://mod.mcimirror.top/data/AANobbMI/versions/a/sodium.jar",
           "modrinth cdn mirror keeps path");
    expect(DownloadSource::candidates("https://cdn.modrinth.com/data/a/b.jar", SourceMode::Auto).size() == 2,
           "modrinth cdn auto fallback pair");
    expect(DownloadSource::candidates("https://cdn.modrinth.com/data/a/b.jar", SourceMode::OfficialOnly).size() == 1,
           "modrinth cdn official only");
    expect(DownloadSource::mirrorUrl("https://meta.fabricmc.net/v2/versions/loader")
               == "https://bmclapi2.bangbang93.com/fabric-meta/v2/versions/loader",
           "fabric meta mirror");
    expect(DownloadSource::mirrorUrl("https://maven.fabricmc.net/net/fabricmc/fabric-loader/x.jar")
               == "https://bmclapi2.bangbang93.com/maven/net/fabricmc/fabric-loader/x.jar",
           "fabric maven mirror");

    // CurseForge CDN 直链构造：files/{id/1000}/{id%1000}/{filename}
    const auto cfUrls = DownloadSource::curseforgeFileCandidates(4573208, "appleskin-fabric-mc1.20-2.5.0.jar");
    expect(cfUrls.size() == 3, "curseforge file candidates count");
    expect(cfUrls[0] == "https://edge.forgecdn.net/files/4573/208/appleskin-fabric-mc1.20-2.5.0.jar",
           "curseforge edge url");
    expect(cfUrls[1] == "https://mediafilez.forgecdn.net/files/4573/208/appleskin-fabric-mc1.20-2.5.0.jar",
           "curseforge mediafilez fallback");
    expect(cfUrls[2] == "https://mod.mcimirror.top/files/4573/208/appleskin-fabric-mc1.20-2.5.0.jar",
           "curseforge mcim mirror fallback");
    expect(DownloadSource::curseforgeFileCandidates(1000, "a.jar")[0].find("/files/1/0/") != std::string::npos,
           "curseforge boundary id 1000");
    expect(DownloadSource::curseforgeFileCandidates(0, "a.jar").empty()
               && DownloadSource::curseforgeFileCandidates(5, "").empty(),
           "curseforge invalid input rejected");

    const auto small = DownloadScheduler::splitRanges(100, 100, 4);
    expect(small.size() == 1 && small[0].start == 0 && small[0].end == 99, "small file stays single stream");
    const auto big = DownloadScheduler::splitRanges(1000, 100, 4);
    expect(big.size() == 4 && big.front().start == 0 && big.back().end == 999, "big file splits into 4 ranges");
    expect(big[1].start == big[0].end + 1, "ranges are contiguous");
    expect(DownloadScheduler::splitRanges(0, 100, 4).empty(), "unknown size yields no ranges");
    expect(DownloadScheduler::allowMultiThread(0) && !DownloadScheduler::allowMultiThread(1), "degrade to single thread after first failure");
    expect(DownloadScheduler::retryDelayMs(0) == 500 && DownloadScheduler::retryDelayMs(99) == 4000, "retry delay caps at 4s");
    const auto ranked = DownloadScheduler::rankSources({-1, 120, 40});
    expect(ranked.size() == 3 && ranked[0] == 2 && ranked[1] == 1 && ranked[2] == 0, "rank fastest source first, failed last");
    expect(DownloadScheduler::formatSpeed(0) == "0 B/s", "zero speed text");
    expect(DownloadScheduler::formatSpeed(5LL * 1024 * 1024) == "5.00 MB/s", "megabyte speed text");

    LaunchRequest request;
    request.mainClass = "net.minecraft.client.main.Main";
    request.classPath = {"client.jar", "library.jar"};
    request.playerName = "Steve";
    request.playerUuid = "uuid";
    const auto args = LaunchPlan::build(request);
    expect(std::find(args.begin(), args.end(), "-Xmx4096m") != args.end(), "memory argument");
    expect(std::find(args.begin(), args.end(), "client.jar;library.jar") != args.end(), "class path");

    const auto diagnoses = CrashDoctor::analyze("Exception in thread main java.lang.OutOfMemoryError: Java heap space");
    expect(diagnoses.size() == 1 && diagnoses[0].ruleId == "MEM-001", "crash rule");
    expect(diagnoses[0].evidence.find("Java heap space") != std::string::npos, "OOM evidence prefers heap space line");
    const auto multi = CrashDoctor::analyze(
        "java.lang.UnsupportedClassVersionError: net/minecraft/client/Main has been compiled by a more recent version (65.0)\n"
        "Caused by: java.io.FileNotFoundException: options.txt (Access is denied)\n"
        "java.net.UnknownHostException: sessionserver.mojang.com");
    expect(multi.size() >= 3, "multiple crash rules match");
    expect(multi[0].ruleId == "JAVA-001", "class version rule");
    bool hasNet = false;
    for (const auto& d : multi) if (d.ruleId == "NET-002") hasNet = true;
    expect(hasNet, "network rule matches by alias keyword");
    expect(CrashDoctor::analyze("everything is fine").empty(), "clean log has no diagnosis");

    expect(DownloadScheduler::clampParallelFiles(0) == 1 && DownloadScheduler::clampParallelFiles(99) == 16, "parallel clamp");
    expect(DownloadScheduler::clampShardCount(0) == 1 && DownloadScheduler::clampShardCount(99) == 8, "shard clamp");
    expect(DownloadScheduler::splitRanges(10LL * 1024 * 1024, 2LL * 1024 * 1024, 1).size() == 1, "shard off yields one part");

    expect(AppVersion::isValid("0.2.1") && AppVersion::isValid("v1.0.0-beta.2+build7"), "valid app versions");
    expect(!AppVersion::isValid("") && !AppVersion::isValid("1..2") && !AppVersion::isValid("1.2.x"), "invalid app versions");
    expect(AppVersion::compare("0.2.0", "0.2.0") == 0 && AppVersion::compare("0.2", "0.2.0") == 0, "equal versions");
    expect(AppVersion::compare("0.2.1", "0.2.0") > 0 && AppVersion::compare("v0.10.0", "0.9.9") > 0, "numeric segments");
    expect(AppVersion::compare("0.2.0-beta.1", "0.2.0") < 0 && AppVersion::compare("0.2.0-rc.1", "0.2.0-beta.2") > 0,
           "prerelease ordering");
    expect(AppVersion::isNewer("0.2.1", "0.2.0"), "newer patch");
    expect(!AppVersion::isNewer("0.2.0", "0.2.0") && !AppVersion::isNewer("0.2.0-beta.1", "0.2.0"),
           "same or older is not newer");
    expect(AppVersion::isNewer("0.2.0", "0.2.0-beta.1"), "release newer than prerelease");
    expect(!AppVersion::isNewer("0.2.0+build9", "0.2.0"), "build metadata ignored");
    // 忽略预发布后缀的比较：beta 用户不应收到同版本号 feed 的更新提示（v0.2.3 死循环回归）
    expect(AppVersion::compareCore("0.2.3", "0.2.3-beta") == 0, "core compare ignores prerelease");
    expect(!AppVersion::isNewerIgnoringPre("0.2.3", "0.2.3-beta"), "beta not prompted for same-version feed");
    expect(!AppVersion::isNewerIgnoringPre("0.2.3", "0.2.3"), "identical versions not prompted");
    expect(AppVersion::isNewerIgnoringPre("0.2.4", "0.2.3-beta"), "real newer version still prompted");
    expect(AppVersion::isNewerIgnoringPre("0.3.0", "0.2.9-beta"), "minor bump prompted");

    // 内置 zip 解压
    expect(ZipArchive::isSafeEntryName("natives/lib.dll"), "nested path allowed");
    expect(!ZipArchive::isSafeEntryName("../evil.txt") && !ZipArchive::isSafeEntryName("a/../../b"), "traversal rejected");
    expect(!ZipArchive::isSafeEntryName("/abs.txt") && !ZipArchive::isSafeEntryName("C:/x.txt") && !ZipArchive::isSafeEntryName("C:\\x.txt"), "absolute and drive rejected");
    const auto tempRoot = std::filesystem::temp_directory_path() / "itsl3_zip_test";
    std::filesystem::remove_all(tempRoot);
    std::filesystem::create_directories(tempRoot);
    const auto zipPath = tempRoot / "fixture.zip";
    const auto bytes = decodeBase64(kFixtureZipBase64);
    {
        std::ofstream stream(zipPath, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const auto entries = ZipArchive::entries(zipPath.string());
    expect(entries.size() == 4, "zip entries listed");
    const auto outDir = (tempRoot / "out").string();
    std::string zipError;
    const int extracted = ZipArchive::extractAll(zipPath.string(), outDir, &zipError);
    expect(extracted == 2, "two safe files extracted");
    expect(!std::filesystem::exists(tempRoot / "evil.txt"), "traversal entry not written outside dest");
    {
        std::ifstream stored(outDir + "/a.txt", std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(stored)), std::istreambuf_iterator<char>());
        expect(text == "hello itsl3\n", "stored entry content");
        std::ifstream deflated(outDir + "/dir/b.txt", std::ios::binary);
        std::string payload((std::istreambuf_iterator<char>(deflated)), std::istreambuf_iterator<char>());
        expect(payload == std::string("itsl3-deflate-payload-").substr(0, 0) + [&] {
            std::string expected;
            for (int i = 0; i < 120; ++i) expected += "itsl3-deflate-payload-";
            return expected;
        }(), "deflated entry content");
    }
    expect(ZipArchive::extractEntry(zipPath.string(), "a.txt", (tempRoot / "single").string()), "single entry extract");
    expect(!ZipArchive::extractEntry(zipPath.string(), "missing.txt", (tempRoot / "single").string()), "missing entry reports failure");
    // 压缩目录（导出整合包使用）：相对路径条目 + 往返解压一致
    {
        const auto srcDir = tempRoot / "packsrc";
        std::filesystem::create_directories(srcDir / "overrides/mods");
        {
            std::ofstream meta(srcDir / "mcbbs.packmeta", std::ios::binary);
            meta << "{\"formatVersion\":1}";
            std::ofstream mod(srcDir / "overrides/mods/demo.jar", std::ios::binary);
            mod << "jar-bytes";
        }
        const auto packed = tempRoot / "pack.zip";
        std::string compressError;
        expect(ZipArchive::compressDirectory(packed.string(), srcDir.string(), &compressError), "compress directory");
        const auto packedEntries = ZipArchive::entries(packed.string());
        expect(packedEntries.size() == 2, "compressed entries listed");
        const auto roundtrip = (tempRoot / "packout").string();
        expect(ZipArchive::extractAll(packed.string(), roundtrip) == 2, "roundtrip extract");
        expect(std::filesystem::exists(std::filesystem::path(roundtrip) / "mcbbs.packmeta"), "packmeta present");
        expect(std::filesystem::exists(std::filesystem::path(roundtrip) / "overrides/mods/demo.jar"), "nested file present");
    }
    std::filesystem::remove_all(tempRoot);

    // Ed25519 更新包签名验证（TweetNaCl）：有效签名通过，篡改内容拒绝
    {
        const std::string message = "itsl3 update package test vector 2026";
        const auto unhex = [](const std::string& hex) {
            std::vector<std::uint8_t> out;
            for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
                out.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
            }
            return out;
        };
        const auto pub = unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        const auto sig = unhex("efbfbd8492d4a07e81d8dde8d1a4f4a5325dfdbd62a5fcb49fc4a94f02336fe440f2194683520ad3304b8e99cae4428df91cbc3e3fe81a1a61157c1f9ee5510b");
        std::vector<std::uint8_t> msg(message.begin(), message.end());
        expect(verifyEd25519(msg.data(), msg.size(), sig.data(), pub.data()), "ed25519 valid signature");
        msg[0] ^= 0x01;
        expect(!verifyEd25519(msg.data(), msg.size(), sig.data(), pub.data()), "ed25519 rejects tampered content");
        msg[0] ^= 0x01;
        auto badSig = sig;
        badSig[10] ^= 0x01;
        expect(!verifyEd25519(msg.data(), msg.size(), badSig.data(), pub.data()), "ed25519 rejects tampered signature");
    }

    // TarGzArchive：解压 tar.gz（含目录、可执行位），拒绝越界条目
    {
        const std::string good = "H4sIAAAAAAACA+3VwQqDIByAcc97isbuqWH9n6coKIgGabDHn+uy0U47JAy/30XxIoiftmV4BHUuEzXO7WN0HI2x1Xu+rzdiRRVGJbD50K5xS5WncZjnexGP4KKQoX5adXfyG7D3/939R/Ny6F+cVPSfwjL4MPTEn6tuWvS6LaUfz+1f6vqH/1+a2tJ/Crerfl0BP/IEAAAAAAAAAAAAAMBfewIG6fR5ACgAAA==";
        const std::string bad = "H4sIAAAAAAACA+3NMQ6CQBQE0F97Ck+wErPgeSBakFjJQjy+K5Wxl4T4XjOTaSal020Z76k8S/xKU3U5r1l9Z5U/+nu/dO05jk1sYJ5K/6iX8Z+G/noIAAAAAAAAAAAAducF9Qlf0AAoAAA=";
        const std::string tmp = (std::filesystem::temp_directory_path() / "itsl3-targz-test").string();
        std::filesystem::remove_all(tmp);
        std::filesystem::create_directories(tmp);
        const std::string goodPath = tmp + "/good.tar.gz";
        const std::string badPath = tmp + "/bad.tar.gz";
        {
            const auto bytes = decodeBase64(good);
            std::ofstream out(goodPath, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        {
            const auto bytes = decodeBase64(bad);
            std::ofstream out(badPath, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        std::string error;
        const int count = TarGzArchive::extractAll(goodPath, tmp + "/out", &error);
        expect(count == 3, "tar.gz extracts three files");
        expect(std::filesystem::exists(tmp + "/out/dir/b.txt"), "tar.gz nested file extracted");
        {
            std::ifstream in(tmp + "/out/dir/b.txt");
            std::string content;
            std::getline(in, content);
            expect(content == "nested", "tar.gz nested file content");
        }
#ifndef _WIN32
        struct stat st {};
        expect(::stat((tmp + "/out/bin/run.sh").c_str(), &st) == 0 && (st.st_mode & 0111) != 0, "tar.gz preserves executable bit");
#endif
        error.clear();
        const int badCount = TarGzArchive::extractAll(badPath, tmp + "/evil", &error);
        expect(badCount == -1, "tar.gz rejects traversal entry");
        expect(!std::filesystem::exists(tmp + "/evil.txt") && !std::filesystem::exists(tmp + "/evil/../evil.txt"), "traversal file not written");
        expect(TarGzArchive::isSafeEntryName("dir/file.txt"), "safe entry name");
        expect(!TarGzArchive::isSafeEntryName("../x"), "unsafe parent entry name");
        expect(!TarGzArchive::isSafeEntryName("/abs"), "unsafe absolute entry name");
        expect(!TarGzArchive::isSafeEntryName("C:/x"), "unsafe drive entry name");
        std::filesystem::remove_all(tmp);
    }

    {
        using itsl3::JavaRequirement;
        using itsl3::JavaRequirementInput;
        auto reqFor = [](const std::string& gv, const std::string& loader = "vanilla", const std::string& lv = "") {
            JavaRequirementInput in;
            in.gameVersion = gv; in.loader = loader; in.loaderVersion = lv;
            return JavaRequirement::compute(in);
        };
        expect(reqFor("1.12.2", "forge", "14.23.5.2860").maxMajor == 8, "Java range: Forge 1.12.2 capped at Java 8");
        expect(!reqFor("1.12.2", "forge", "14.23.5.2860").contains(21), "Java range: Java 21 not allowed for Forge 1.12.2");
        expect(reqFor("1.16.5", "forge", "36.2.20").maxMajor == 8, "Java range: old Forge 36.2.20 max Java 8");
        expect(reqFor("1.16.5", "forge", "36.2.40").maxMajor == 23, "Java range: Forge 36.2.40 allows up to Java 23");
        expect(reqFor("1.17.1", "forge", "37.0.50").minMajor == 16 && reqFor("1.17.1", "forge", "37.0.50").maxMajor == 16, "Java range: Forge 37.0.50 requires Java 16");
        expect(reqFor("1.20.1", "forge", "47.2.0").maxMajor == 21, "Java range: Forge 1.20.1 capped at Java 21");
        expect(reqFor("1.20.1", "neoforge", "47.1.0").maxMajor == 21, "Java range: NeoForge 1.20.1 capped at Java 21");
        expect(reqFor("1.20.1", "fabric", "0.16.5").maxMajor == 24, "Java range: Fabric 0.16 capped below Java 25");
        {
            JavaRequirementInput in; in.gameVersion = "1.20.1"; in.jsonJavaMajor = 17; in.loader = "vanilla";
            auto r = JavaRequirement::compute(in);
            expect(r.minMajor == 17, "Java range: json javaVersion.min 17 respected");
        }
        expect(reqFor("23w13a").minMajor == 17, "Java range: 2023 snapshot requires Java 17");
        expect(reqFor("20w45a").minMajor == 8, "Java range: 20w45a defaults Java 8 when releaseTime absent");
        {
            JavaRequirementInput in; in.gameVersion = "22w42a"; in.releaseTime = "2022-10-19T10:00:00Z";
            auto r = JavaRequirement::compute(in);
            expect(r.minMajor == 17, "Java range: releaseTime 2022-10 snapshot requires Java 17");
        }
        const auto split = JavaRequirement::splitCommandLine(" -Dfoo=\"hello world\" \"C:\\game dir\" '' --flag  ");
        expect(split.size() == 4 && split[0] == "-Dfoo=hello world" && split[1] == "C:\\game dir" && split[2].empty() && split[3] == "--flag",
               "splitCommandLine handles quotes and spaces");
        const auto dedupGame = JavaRequirement::deduplicateArgs({"--width", "800", "--width", "1280", "--tweakClass", "a", "--tweakClass", "b", "-50", "x"}, false);
        expect(dedupGame.size() == 8 && dedupGame[1] == "1280", "deduplicateArgs game width overridden");
        const auto dedupJvm = JavaRequirement::deduplicateArgs({"-Xmx4G", "-Dfile.encoding=GBK", "-Dfile.encoding=UTF-8", "-Xmx4G"}, true);
        expect(dedupJvm.size() == 2 && dedupJvm[1] == "-Dfile.encoding=UTF-8", "deduplicateArgs -D property deduped");
    }
    {
        auto hexToBytes = [](const std::string& hex) {
            std::string out;
            for (size_t i = 0; i + 1 < hex.size(); i += 2) out.push_back(static_cast<char>(std::stoul(hex.substr(i, 2), nullptr, 16)));
            return out;
        };
        const std::string gz = hexToBytes("1f8b0800000000000203e36260e0626071492c49e460e0f4492d4bcdf14bcc4d65107ad631f1f9ac96273ba63d9fdaf37ccafca76b67b030f0f92416978464e6a606e42456a6a63030304efec6cf06d4cf1e965a549c999fc7c1c002d6cd66a86764a067c8ccc0e40954c5dbc9c0c1c09e999e975f04d4c49c9894ccc000006d5a7ddb77000000");
        const std::string tmp = (std::filesystem::temp_directory_path() / "itsl3-test-level.dat").string();
        {
            std::ofstream f(tmp, std::ios::binary);
            f.write(gz.data(), static_cast<std::streamsize>(gz.size()));
        }
        const auto info = itsl3::LevelDat::parseFile(tmp);
        expect(info.valid && info.levelName == "我的世界生存" && info.versionName == "1.20.1" && info.lastTimePlayed == 1735000000000LL,
               "level.dat gzip NBT parsed with Chinese level name");
        std::filesystem::remove(tmp);
        expect(!itsl3::LevelDat::parseBytes("garbage").valid, "level.dat rejects corrupt NBT safely");
    }

    std::cout << "All itsl3 core tests passed.\n";
    return 0;
}

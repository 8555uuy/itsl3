#include "itsl3/DownloadSource.h"
#include <algorithm>

namespace itsl3 {
namespace {
const std::string kManifest = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
const std::string kMirrorManifest = "https://bmclapi2.bangbang93.com/mc/game/version_manifest_v2.json";

std::string replaceHost(std::string url, const std::string& host, const std::string& replacement) {
    const auto scheme = url.find("://");
    if (scheme == std::string::npos) return url;
    const auto hostBegin = scheme + 3;
    const auto hostEnd = url.find('/', hostBegin);
    if (url.substr(hostBegin, hostEnd - hostBegin) != host) return url;
    return url.substr(0, hostBegin) + replacement + (hostEnd == std::string::npos ? "" : url.substr(hostEnd));
}
}

std::string DownloadSource::mirrorUrl(const std::string& officialUrl) {
    std::string url = officialUrl;
    // Modrinth API / CDN：MCIM 镜像（mcimirror.top），官方失败时回退
    if (url.find("://api.modrinth.com/") != std::string::npos) {
        return replaceHost(url, "api.modrinth.com", "mod.mcimirror.top/modrinth");
    }
    if (url.find("://cdn.modrinth.com/") != std::string::npos) {
        return replaceHost(url, "cdn.modrinth.com", "mod.mcimirror.top");
    }
    for (const auto& host : {"launchermeta.mojang.com", "launcher.mojang.com", "piston-meta.mojang.com", "piston-data.mojang.com"}) {
        auto next = replaceHost(url, host, "bmclapi2.bangbang93.com");
        if (next != url) return next;
    }
    auto     next = replaceHost(url, "libraries.minecraft.net", "bmclapi2.bangbang93.com/maven");
    if (next != url) return next;
    next = replaceHost(url, "maven.minecraftforge.net", "bmclapi2.bangbang93.com/maven");
    if (next != url) return next;
    next = replaceHost(url, "meta.fabricmc.net", "bmclapi2.bangbang93.com/fabric-meta");
    if (next != url) return next;
    next = replaceHost(url, "maven.fabricmc.net", "bmclapi2.bangbang93.com/maven");
    if (next != url) return next;
    if (url.find("://maven.neoforged.net/releases/") != std::string::npos) {
        const auto scheme = url.find("://");
        const auto path = url.find("/releases/", scheme + 3);
        if (path != std::string::npos) {
            return url.substr(0, scheme + 3) + "bmclapi2.bangbang93.com/maven/" + url.substr(path + 10);
        }
    }
    next = replaceHost(url, "resources.download.minecraft.net", "bmclapi2.bangbang93.com/assets");
    return next;
}

std::vector<std::string> DownloadSource::candidates(const std::string& officialUrl, SourceMode mode) {
    const auto mirror = mirrorUrl(officialUrl);
    if (mode == SourceMode::OfficialOnly || mirror == officialUrl) return {officialUrl};
    if (mode == SourceMode::MirrorOnly) return {mirror};
    // NeoForge 官方 Maven 在国内直连较慢，自动模式下优先 BMCLAPI 镜像，失败再回退官方
    if (officialUrl.find("://maven.neoforged.net/") != std::string::npos) return {mirror, officialUrl};
    return {officialUrl, mirror};
}

std::vector<std::string> DownloadSource::manifestCandidates(SourceMode mode) {
    if (mode == SourceMode::OfficialOnly) return {kManifest};
    if (mode == SourceMode::MirrorOnly) return {kMirrorManifest};
    return {kManifest, kMirrorManifest};
}

std::vector<std::string> DownloadSource::curseforgeFileCandidates(int fileId, const std::string& filename) {
    if (fileId <= 0 || filename.empty()) return {};
    // CurseForge CDN 路径规则：files/{fileId/1000}/{fileId%1000}/{filename}
    const std::string path = "files/" + std::to_string(fileId / 1000) + "/" + std::to_string(fileId % 1000)
                             + "/" + filename;
    // edge 主机会 302 到 mediafilez；另附 MCIM 文件镜像兜底（与 PCL2 forgecdn 镜像替换规则一致）
    return {"https://edge.forgecdn.net/" + path, "https://mediafilez.forgecdn.net/" + path,
            "https://mod.mcimirror.top/" + path};
}
} // namespace itsl3

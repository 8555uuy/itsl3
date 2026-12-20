#pragma once
#include <string>
#include <vector>

namespace itsl3 {
enum class SourceMode { Auto, OfficialOnly, MirrorOnly };

class DownloadSource {
public:
    static std::string mirrorUrl(const std::string& officialUrl);
    static std::vector<std::string> candidates(const std::string& officialUrl, SourceMode mode);
    static std::vector<std::string> manifestCandidates(SourceMode mode);
    // CurseForge CDN 文件直链（无镜像，返回两个 CDN 主机候选）
    static std::vector<std::string> curseforgeFileCandidates(int fileId, const std::string& filename);
};
} // namespace itsl3

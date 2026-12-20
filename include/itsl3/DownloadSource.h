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
};
} // namespace itsl3

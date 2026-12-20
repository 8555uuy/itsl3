#pragma once
#include <string>
#include <vector>

namespace itsl3 {

/// NeoForge 版本元数据解析与选择：
/// - Minecraft 1.20.1 使用旧坐标 net/neoforged/forge（版本形如 1.20.1-47.1.106）
/// - 1.20.2 及以上使用 net/neoforged/neoforge（版本前缀对应游戏版本，如 1.21.1 -> 21.1.x）
class NeoForgeCatalog {
public:
    static bool isLegacy(const std::string& gameVersion);
    static std::string metadataUrl(const std::string& gameVersion);
    static std::vector<std::string> parseMetadata(const std::string& xml);
    static std::string selectVersion(const std::string& gameVersion,
                                     const std::vector<std::string>& versions,
                                     const std::string& requested = {});
    static std::string installerFileVersion(const std::string& gameVersion, const std::string& selected);
    static std::string installerUrl(const std::string& gameVersion, const std::string& selected);
    static int requiredJavaMajor(const std::string& gameVersion);
};

} // namespace itsl3

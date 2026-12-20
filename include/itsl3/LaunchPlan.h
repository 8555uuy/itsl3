#pragma once
#include <string>
#include <vector>

namespace itsl3 {
struct LaunchRequest {
    std::string mainClass;
    std::vector<std::string> classPath;
    std::string classPathSeparator = ";";
    std::string nativesDirectory;
    std::string assetsRoot;
    std::string assetIndex;
    std::string gameDirectory;
    std::string versionName;
    std::string versionType = "release";
    std::string playerName;
    std::string playerUuid;
    std::string accessToken = "0";
    std::string userType = "offline";
    int memoryMb = 4096;
    int width = 854;
    int height = 480;
    std::vector<std::string> extraJvmArguments;
    std::vector<std::string> extraGameArguments;
};

class LaunchPlan {
public:
    static std::vector<std::string> build(const LaunchRequest& request);
};
} // namespace itsl3

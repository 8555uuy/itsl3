#include "itsl3/LaunchPlan.h"
#include <algorithm>

namespace itsl3 {
std::vector<std::string> LaunchPlan::build(const LaunchRequest& r) {
    const int memory = std::max(512, r.memoryMb);
    const int initial = std::max(256, std::min(1024, memory / 4));
    std::vector<std::string> args = {
        "-Xms" + std::to_string(initial) + "m",
        "-Xmx" + std::to_string(memory) + "m",
        "-Djava.library.path=" + r.nativesDirectory,
        "-Dminecraft.launcher.brand=itsl3",
        "-Dminecraft.launcher.version=0.1.0",
        "-cp"
    };
    std::string cp;
    for (const auto& item : r.classPath) {
        if (!cp.empty()) cp += r.classPathSeparator;
        cp += item;
    }
    args.push_back(cp);
    args.insert(args.end(), r.extraJvmArguments.begin(), r.extraJvmArguments.end());
    args.push_back(r.mainClass);
    args.insert(args.end(), {
        "--username", r.playerName,
        "--version", r.versionName,
        "--gameDir", r.gameDirectory,
        "--assetsDir", r.assetsRoot,
        "--assetIndex", r.assetIndex,
        "--uuid", r.playerUuid,
        "--accessToken", r.accessToken,
        "--userType", r.userType,
        "--versionType", r.versionType,
        "--width", std::to_string(r.width),
        "--height", std::to_string(r.height)
    });
    args.insert(args.end(), r.extraGameArguments.begin(), r.extraGameArguments.end());
    return args;
}
} // namespace itsl3

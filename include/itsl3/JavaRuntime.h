#pragma once
#include <string>
#include <vector>

namespace itsl3 {
struct JavaVersionInfo {
    int major = 0;
    std::string version;
    std::string vendor;
    bool valid() const { return major > 0; }
};

/// 解析 `java -version` 输出（stderr/stdout 均可）并识别厂商信息。
class JavaRuntime {
public:
    /// 从版本号文本解析主版本，例如 "1.8.0_392" -> 8，"17.0.9" -> 17。
    static int parseMajorFromVersion(const std::string& version);
    /// 解析完整的 `java -version` 输出；无法识别时 major 为 0。
    static JavaVersionInfo parseVersionOutput(const std::string& output);
    /// 按推荐主版本从已安装版本中选出最合适的一个（返回下标，无可用返回 -1）：
    /// 优先完全匹配；否则取略高于需求的最小版本；再否则取低于需求的最大版本。
    static int selectBestIndex(const std::vector<int>& majors, int requiredMajor);
};
} // namespace itsl3

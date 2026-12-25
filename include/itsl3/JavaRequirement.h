#pragma once
#include <string>
#include <vector>

namespace itsl3 {

/// Java 主版本区间（闭区间，major 如 8/17/21），PCL2 GetJavaRequirement 的对齐实现。
struct JavaRange {
    int minMajor = 8;
    int maxMajor = 999;
    int preferredMajor = 8; // 需要自动下载或优先匹配时的推荐主版本

    bool contains(int major) const { return major >= minMajor && major <= maxMajor; }
    bool isSingleMajor() const { return minMajor == maxMajor; }
    std::string description() const;
};

struct JavaRequirementInput {
    std::string gameVersion;     // 原版游戏版本，如 1.20.1（快照可为 23w13a）
    std::string releaseTime;     // JSON releaseTime（可选，ISO 日期）
    int jsonJavaMajor = 0;       // JSON javaVersion.majorVersion（0 表示未声明）
    std::string loader;          // vanilla / forge / neoforge / fabric / quilt / liteloader
    std::string loaderVersion;   // 加载器版本（如 Forge 36.2.34、Fabric 0.16.5）
    bool optiFine = false;       // 实例是否包含 OptiFine
    bool strictOfflineAuth = false; // 特定外置登录对 Java 小版本的下限要求
};

class JavaRequirement {
public:
    static JavaRange compute(const JavaRequirementInput& in);
    static int compareVersion(const std::string& a, const std::string& b); // <0 / 0 / >0

    /// 支持引号与转义的命令行参数拆分（单/双引号分组，反斜杠转义引号）。
    static std::vector<std::string> splitCommandLine(const std::string& text);

    /// 去重 JVM / 游戏参数：处理键值对覆盖（--width 等）、-Dkey=value 覆盖与重复单参数。
    static std::vector<std::string> deduplicateArgs(const std::vector<std::string>& args, bool isJvm);

private:
    static void intersect(JavaRange& range, int minMajor, int maxMajor);
};

} // namespace itsl3

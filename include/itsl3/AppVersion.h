#pragma once
#include <string>

namespace itsl3 {

/// 轻量版本号比较：支持 0.2.1、v0.2.1、0.2.1-beta.1 与 +build 元数据。
/// 主版本段按数字逐段比较；正式版高于同版本号预发布版。
class AppVersion {
public:
    static bool isValid(const std::string& version);
    /// a 大于 b 返回 1，相等返回 0，小于返回 -1；任一方非法时返回 0。
    static int compare(const std::string& a, const std::string& b);
    /// 忽略预发布后缀（如 -beta），只比较数字主版本段。
    /// 用于更新检查：同主版本号的 beta 视为已是该版本，避免 0.2.3-beta 收到 0.2.3 的更新提示。
    static int compareCore(const std::string& a, const std::string& b);
    static bool isNewer(const std::string& candidate, const std::string& current);
    /// 同 compareCore 语义的 isNewer：候选版本主版本段更大时返回 true。
    static bool isNewerIgnoringPre(const std::string& candidate, const std::string& current);
};

} // namespace itsl3

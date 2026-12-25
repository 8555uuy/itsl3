#include "itsl3/JavaRequirement.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <regex>
#include <sstream>

namespace itsl3 {
namespace {

std::vector<int> numericParts(const std::string& version) {
    std::vector<int> parts;
    int value = 0;
    bool inNumber = false;
    for (char c : version) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            value = value * 10 + (c - '0');
            inNumber = true;
        } else if (inNumber) {
            parts.push_back(value);
            value = 0;
            inNumber = false;
            if (parts.size() >= 4) break;
        }
    }
    if (inNumber && parts.size() < 4) parts.push_back(value);
    while (parts.size() < 4) parts.push_back(0);
    return parts;
}

// 解析 1.20.1 这类原版版本号，返回 {major, minor, patch}；快照或非标准版本 minor 返回 -1
std::vector<int> vanillaNumbers(const std::string& gameVersion) {
    std::smatch match;
    static const std::regex re(R"(^1\.(\d+)(?:\.(\d+))?$)");
    if (std::regex_match(gameVersion, match, re)) {
        return {1, std::stoi(match[1].str()), match[2].matched ? std::stoi(match[2].str()) : 0};
    }
    return {0, -1, -1};
}

} // namespace

int JavaRequirement::compareVersion(const std::string& a, const std::string& b) {
    const auto pa = numericParts(a);
    const auto pb = numericParts(b);
    for (size_t i = 0; i < pa.size(); ++i) {
        if (pa[i] != pb[i]) return pa[i] < pb[i] ? -1 : 1;
    }
    // 数字相同的情况下：含 beta/snapshot 等后缀的视为预发布版，排在纯数字版之前
    auto hasSuffix = [](const std::string& s) {
        for (char c : s) {
            if (std::isalpha(static_cast<unsigned char>(c)) && std::tolower(static_cast<unsigned char>(c)) != 'v') return true;
        }
        return false;
    };
    if (hasSuffix(a) != hasSuffix(b)) return hasSuffix(a) ? -1 : 1;
    return 0;
}

void JavaRequirement::intersect(JavaRange& range, int minMajor, int maxMajor) {
    const int newMin = std::max(range.minMajor, minMajor);
    const int newMax = std::min(range.maxMajor, maxMajor);
    if (newMin <= newMax) {
        range.minMajor = newMin;
        range.maxMajor = newMax;
    } else {
        // 与 PCL2 一致：区间交集为空时采用更具体的后一条约束
        range.minMajor = minMajor;
        range.maxMajor = maxMajor;
    }
}

JavaRange JavaRequirement::compute(const JavaRequirementInput& in) {
    JavaRange r;
    const auto vn = vanillaNumbers(in.gameVersion);
    const int minor = vn[1];
    const int patch = vn[2];

    if (minor < 0) {
        // 快照：优先按 releaseTime 判定（对应 Mojang 官方运行时切换日期），缺失时按年份估算
        static const std::regex snapRe(R"(^(\d{2})w\d{2}[a-z]$)", std::regex::icase);
        std::smatch m;
        int snapYear = 0;
        if (std::regex_match(in.gameVersion, m, snapRe)) snapYear = 2000 + std::stoi(m[1].str());
        if ((!in.releaseTime.empty() && in.releaseTime >= "2024-04-01") || (in.releaseTime.empty() && snapYear >= 2024)) {
            r.minMajor = 21; r.preferredMajor = 21;
        } else if ((!in.releaseTime.empty() && in.releaseTime >= "2021-11-16") || (in.releaseTime.empty() && snapYear >= 2023)) {
            r.minMajor = 17; r.preferredMajor = 17;
        } else if ((!in.releaseTime.empty() && in.releaseTime >= "2021-05-11") || (in.releaseTime.empty() && (snapYear == 2021 || snapYear == 2022))) {
            r.minMajor = 16; r.preferredMajor = 16;
        } else {
            r.minMajor = 8; r.maxMajor = 8; r.preferredMajor = 8;
        }
    } else if (minor > 20 || (minor == 20 && patch >= 5)) {
        r.minMajor = 21; r.preferredMajor = 21;
    } else if (minor >= 18) {
        r.minMajor = 17; r.preferredMajor = 17;
    } else if (minor == 17) {
        r.minMajor = 16; r.preferredMajor = 16;
    } else if (!in.releaseTime.empty() && in.releaseTime <= "2013-05-01" && in.releaseTime >= "2001-01-01") {
        r.minMajor = 8; r.maxMajor = 8; r.preferredMajor = 8;
    } else {
        r.minMajor = 8; r.maxMajor = 999; r.preferredMajor = 8;
    }

    if (in.jsonJavaMajor >= 8) {
        intersect(r, in.jsonJavaMajor, 999);
        if (r.contains(in.jsonJavaMajor)) r.preferredMajor = in.jsonJavaMajor;
    }

    // OptiFine 兼容性约束
    if (in.optiFine && minor >= 0) {
        if (minor < 7) intersect(r, r.minMajor, 8);
        else if (minor >= 8 && minor <= 12) intersect(r, 8, 8);
        else if (minor == 18) intersect(r, r.minMajor, 18);
    }

    std::string loader = in.loader;
    std::transform(loader.begin(), loader.end(), loader.begin(), [](unsigned char c) { return std::tolower(c); });

    if (loader == "forge") {
        const std::string& lv = in.loaderVersion;
        if ((minor == 6 && patch >= 1) || (minor == 7 && patch <= 2)) {
            intersect(r, 7, 7);
        } else if (minor <= 12) {
            intersect(r, 8, 8);
        } else if (minor == 13 || minor == 14) {
            intersect(r, 8, 10);
        } else if (minor == 15) {
            intersect(r, 8, 15);
        }
        if (!lv.empty() && compareVersion(lv, "34.0.0") >= 0 && compareVersion(lv, "36.2.25") <= 0) {
            intersect(r, r.minMajor, 8); // PCL2 为最高 8u320，主版本层面限制为 Java 8
        } else if (!lv.empty() && compareVersion(lv, "36.2.26") >= 0 && compareVersion(lv, "37.0.0") < 0) {
            intersect(r, r.minMajor, 23);
        } else if (!lv.empty() && compareVersion(lv, "37.0.0") >= 0 && compareVersion(lv, "37.0.79") <= 0) {
            intersect(r, 16, 16);
        } else if (!lv.empty() && compareVersion(lv, "45.0.21") >= 0 && compareVersion(lv, "45.0.65") <= 0) {
            intersect(r, r.minMajor, 19);
        } else if (!lv.empty() && compareVersion(lv, "45.0.66") >= 0 && compareVersion(lv, "47.4.8") <= 0) {
            intersect(r, r.minMajor, 21);
        }
    } else if (loader == "neoforge") {
        if ((minor == 20 && patch == 1) || (!in.loaderVersion.empty() && compareVersion(in.loaderVersion, "20.2.62-beta") < 0)) {
            intersect(r, r.minMajor, 21);
        }
    } else if (loader == "fabric") {
        if (minor == 15 || minor == 16) intersect(r, 8, r.maxMajor);
        else if (minor >= 18) intersect(r, 17, r.maxMajor);
        if (!in.loaderVersion.empty() && compareVersion(in.loaderVersion, "0.17.0") < 0) {
            intersect(r, r.minMajor, 24);
        }
    } else if (loader == "liteloader") {
        intersect(r, r.minMajor, 8);
    }

    if (in.strictOfflineAuth) intersect(r, std::max(r.minMajor, 8), r.maxMajor);

    if (!r.contains(r.preferredMajor)) r.preferredMajor = r.minMajor;
    return r;
}

std::string JavaRange::description() const {
    if (minMajor == maxMajor) return "Java " + std::to_string(minMajor);
    if (maxMajor >= 999) return "Java " + std::to_string(minMajor) + " 及以上";
    return "Java " + std::to_string(minMajor) + "–" + std::to_string(maxMajor);
}

std::vector<std::string> JavaRequirement::splitCommandLine(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    bool hasToken = false;
    char quote = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < text.size() && (text[i + 1] == quote || text[i + 1] == '\\')) {
                current += text[i + 1];
                ++i;
            } else if (c == quote) {
                quote = 0;
            } else {
                current += c;
            }
        } else {
            if (c == '"' || c == '\'') {
                quote = c;
                hasToken = true;
            } else if (std::isspace(static_cast<unsigned char>(c))) {
                if (hasToken || !current.empty()) out.push_back(current);
                current.clear();
                hasToken = false;
            } else {
                current += c;
                hasToken = true;
            }
        }
    }
    if (hasToken || !current.empty()) out.push_back(current);
    return out;
}

std::vector<std::string> JavaRequirement::deduplicateArgs(const std::vector<std::string>& args, bool isJvm) {
    std::vector<std::string> result;
    std::map<std::string, size_t> definedIndex; // 参数键 -> 在 result 中的下标
    std::map<std::string, size_t> propertyIndex; // -Dkey -> 在 result 中的下标

    auto looksLikeFlag = [](const std::string& token) {
        if (token.size() < 2 || token[0] != '-') return false;
        if (std::isdigit(static_cast<unsigned char>(token[1]))) return false; // -50 是数值而非新参数
        return true;
    };

    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& key = args[i];
        if (isJvm && key.rfind("-D", 0) == 0) {
            const size_t eq = key.find('=');
            const std::string propKey = eq == std::string::npos ? key : key.substr(0, eq);
            if (propertyIndex.count(propKey)) result[propertyIndex[propKey]] = key;
            else {
                propertyIndex[propKey] = result.size();
                result.push_back(key);
            }
            continue;
        }

        if (!looksLikeFlag(key) || i + 1 >= args.size() || looksLikeFlag(args[i + 1])) {
            // 无独立值的形式（单个 flag 或 -XX:+Xxx）
            if (std::find(result.begin(), result.end(), key) == result.end()) result.push_back(key);
            continue;
        }

        // 键值对形式（--width 854 / --uuid xxx）
        const std::string value = args[i + 1];
        ++i;
        if (!isJvm && definedIndex.count(key) && key != "--tweakClass") {
            result[definedIndex[key] + 1] = value; // 游戏参数后出现的覆盖先前的
            continue;
        }
        if (!isJvm && definedIndex.count(key) && key == "--tweakClass") {
            bool duplicatePair = false;
            for (size_t j = 0; j + 1 < result.size(); ++j) {
                if (result[j] == key && result[j + 1] == value) duplicatePair = true;
            }
            if (duplicatePair) continue;
        }
        if (definedIndex.count(key) && result[definedIndex[key] + 1] == value) continue;
        if (!definedIndex.count(key)) definedIndex[key] = result.size();
        result.push_back(key);
        result.push_back(value);
    }
    return result;
}

} // namespace itsl3

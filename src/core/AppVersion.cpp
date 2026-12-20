#include "itsl3/AppVersion.h"
#include <cctype>
#include <vector>

namespace itsl3 {
namespace {

std::string trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

bool allDigits(const std::string& value) {
    if (value.empty()) return false;
    for (const char ch : value) {
        if (ch < '0' || ch > '9') return false;
    }
    return true;
}

struct ParsedVersion {
    std::vector<std::string> core;
    std::vector<std::string> prerelease;
    bool valid = false;
};

ParsedVersion parse(const std::string& raw) {
    ParsedVersion parsed;
    std::string value = trim(raw);
    if (!value.empty() && (value.front() == 'v' || value.front() == 'V')) value.erase(0, 1);
    if (const size_t plus = value.find('+'); plus != std::string::npos) value = value.substr(0, plus);
    std::string pre;
    if (const size_t dash = value.find('-'); dash != std::string::npos) {
        pre = value.substr(dash + 1);
        value = value.substr(0, dash);
    }
    if (value.empty() || value.size() > 64) return parsed;

    size_t start = 0;
    while (true) {
        const size_t dot = value.find('.', start);
        const std::string part = value.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        // 限制位数为 9 位，避免异常长数字溢出；同时保留前导零的归一化
        if (!allDigits(part) || part.size() > 9) return parsed;
        size_t firstNonZero = part.find_first_not_of('0');
        parsed.core.push_back(firstNonZero == std::string::npos ? std::string("0") : part.substr(firstNonZero));
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (parsed.core.empty()) return parsed;

    if (!pre.empty()) {
        size_t pos = 0;
        while (pos < pre.size()) {
            size_t sep = pre.find_first_of(".-", pos);
            const std::string part = pre.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
            if (part.empty() || part.size() > 64) return parsed;
            parsed.prerelease.push_back(part);
            if (sep == std::string::npos) break;
            pos = sep + 1;
        }
    }
    parsed.valid = true;
    return parsed;
}

int compareNumeric(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    if (a == b) return 0;
    return a < b ? -1 : 1;
}

int comparePrereleaseId(const std::string& a, const std::string& b) {
    const bool numA = allDigits(a);
    const bool numB = allDigits(b);
    if (numA && numB) {
        // 去掉前导零再按数值比较
        const auto norm = [](const std::string& v) {
            const size_t first = v.find_first_not_of('0');
            return first == std::string::npos ? std::string("0") : v.substr(first);
        };
        return compareNumeric(norm(a), norm(b));
    }
    if (numA != numB) return numA ? -1 : 1; // 数字标识符优先级低于字母标识符
    if (a == b) return 0;
    return a < b ? -1 : 1;
}

} // namespace

bool AppVersion::isValid(const std::string& version) {
    return parse(version).valid;
}

int AppVersion::compare(const std::string& a, const std::string& b) {
    const ParsedVersion left = parse(a);
    const ParsedVersion right = parse(b);
    if (!left.valid || !right.valid) return 0;
    const size_t count = left.core.size() > right.core.size() ? left.core.size() : right.core.size();
    for (size_t i = 0; i < count; ++i) {
        const std::string& l = i < left.core.size() ? left.core[i] : std::string("0");
        const std::string& r = i < right.core.size() ? right.core[i] : std::string("0");
        if (const int c = compareNumeric(l, r); c != 0) return c;
    }
    if (left.prerelease.empty() && right.prerelease.empty()) return 0;
    if (left.prerelease.empty()) return 1;
    if (right.prerelease.empty()) return -1;
    const size_t preCount = left.prerelease.size() > right.prerelease.size()
                                ? left.prerelease.size()
                                : right.prerelease.size();
    for (size_t i = 0; i < preCount; ++i) {
        if (i >= left.prerelease.size()) return -1;
        if (i >= right.prerelease.size()) return 1;
        if (const int c = comparePrereleaseId(left.prerelease[i], right.prerelease[i]); c != 0) return c;
    }
    return 0;
}

int AppVersion::compareCore(const std::string& a, const std::string& b) {
    const ParsedVersion left = parse(a);
    const ParsedVersion right = parse(b);
    if (!left.valid || !right.valid) return 0;
    const size_t count = left.core.size() > right.core.size() ? left.core.size() : right.core.size();
    for (size_t i = 0; i < count; ++i) {
        const std::string& l = i < left.core.size() ? left.core[i] : std::string("0");
        const std::string& r = i < right.core.size() ? right.core[i] : std::string("0");
        if (const int c = compareNumeric(l, r); c != 0) return c;
    }
    return 0;
}

bool AppVersion::isNewer(const std::string& candidate, const std::string& current) {
    if (!parse(candidate).valid || !parse(current).valid) return false;
    return compare(candidate, current) > 0;
}

bool AppVersion::isNewerIgnoringPre(const std::string& candidate, const std::string& current) {
    if (!parse(candidate).valid || !parse(current).valid) return false;
    return compareCore(candidate, current) > 0;
}

} // namespace itsl3

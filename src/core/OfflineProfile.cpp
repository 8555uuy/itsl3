#include "itsl3/OfflineProfile.h"
#include <algorithm>
#include <cctype>

namespace itsl3 {
bool OfflineProfile::isValidName(const std::string& name) {
    if (name.size() < 3 || name.size() > 16) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

std::string OfflineProfile::uuidFromMd5Hex(std::string hex) {
    if (hex.size() != 32) return {};
    std::transform(hex.begin(), hex.end(), hex.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    hex[12] = '3';
    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    const int high = nibble(hex[16]);
    if (high < 0) return {};
    const int variant = 8 + (high % 4);
    hex[16] = "0123456789abcdef"[variant];
    return hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" + hex.substr(12, 4)
        + "-" + hex.substr(16, 4) + "-" + hex.substr(20, 12);
}
} // namespace itsl3

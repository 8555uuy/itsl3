#pragma once
#include <string>

namespace itsl3 {
struct OfflineProfile {
    static bool isValidName(const std::string& name);
    // Minecraft offline UUID is UUID v3 of "OfflinePlayer:<name>".
    // The Qt layer computes MD5; this function only formats the UUID bits.
    static std::string uuidFromMd5Hex(std::string md5Hex);
};
} // namespace itsl3

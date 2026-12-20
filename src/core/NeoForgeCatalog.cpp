#include "itsl3/NeoForgeCatalog.h"
#include <algorithm>
#include <cctype>

namespace itsl3 {
namespace {

const char* kMavenBase = "https://maven.neoforged.net/releases/";

std::string trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

bool startsWith(const std::string& value, const std::string& prefix) {
    return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

bool isStable(const std::string& version) {
    return version.find('-') == std::string::npos && version.find('+') == std::string::npos;
}

std::vector<long long> numericParts(const std::string& version) {
    std::vector<long long> parts;
    long long current = 0;
    bool hasDigit = false;
    for (const char ch : version) {
        if (ch >= '0' && ch <= '9') {
            current = current * 10 + (ch - '0');
            hasDigit = true;
        } else if (ch == '.' || ch == '-' || ch == '+') {
            if (!hasDigit) return {};
            parts.push_back(current);
            current = 0;
            hasDigit = false;
        } else {
            break;
        }
    }
    if (hasDigit) parts.push_back(current);
    return parts;
}

bool versionLess(const std::string& a, const std::string& b) {
    const auto left = numericParts(a);
    const auto right = numericParts(b);
    if (left.empty() || right.empty()) return a < b;
    const size_t count = std::max(left.size(), right.size());
    for (size_t i = 0; i < count; ++i) {
        const long long l = i < left.size() ? left[i] : 0;
        const long long r = i < right.size() ? right[i] : 0;
        if (l != r) return l < r;
    }
    return false;
}

// 1.21.1 -> "21.1"；1.21 -> "21.0"；无法识别返回空串
std::string modernPrefix(const std::string& game) {
    if (!startsWith(game, "1.")) return {};
    const std::string rest = game.substr(2);
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= rest.size()) {
        const size_t dot = rest.find('.', start);
        const std::string part = rest.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        if (part.empty()) return {};
        for (const char ch : part) {
            if (!std::isdigit(static_cast<unsigned char>(ch))) return {};
        }
        parts.push_back(part);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (parts.size() < 1 || parts.size() > 2) return {};
    return parts[0] + "." + (parts.size() == 2 ? parts[1] : "0");
}

} // namespace

bool NeoForgeCatalog::isLegacy(const std::string& gameVersion) {
    return gameVersion == "1.20.1";
}

std::string NeoForgeCatalog::metadataUrl(const std::string& gameVersion) {
    return std::string(kMavenBase) + (isLegacy(gameVersion) ? "net/neoforged/forge/maven-metadata.xml"
                                                             : "net/neoforged/neoforge/maven-metadata.xml");
}

std::vector<std::string> NeoForgeCatalog::parseMetadata(const std::string& xml) {
    std::vector<std::string> versions;
    const std::string open = "<version>";
    const std::string close = "</version>";
    size_t position = 0;
    while ((position = xml.find(open, position)) != std::string::npos) {
        const size_t begin = position + open.size();
        const size_t end = xml.find(close, begin);
        if (end == std::string::npos) break;
        const std::string value = trim(xml.substr(begin, end - begin));
        if (!value.empty()) versions.push_back(value);
        position = end + close.size();
    }
    return versions;
}

std::string NeoForgeCatalog::selectVersion(const std::string& gameVersion,
                                           const std::vector<std::string>& versions,
                                           const std::string& requested) {
    std::string wanted = trim(requested);
    if (startsWith(wanted, "neoforge-")) wanted.erase(0, 9);
    std::vector<std::string> candidates;
    if (isLegacy(gameVersion)) {
        const std::string prefix = gameVersion + "-";
        for (const auto& version : versions) {
            if (!startsWith(version, prefix)) continue;
            const std::string suffix = version.substr(prefix.size());
            if (suffix.empty()) continue;
            if (!wanted.empty()) {
                if (version == wanted || suffix == wanted) return version;
                continue;
            }
            if (suffix.find("beta") != std::string::npos || suffix.find("alpha") != std::string::npos) continue;
            candidates.push_back(version);
        }
    } else {
        const std::string prefix = modernPrefix(gameVersion);
        if (prefix.empty()) return {};
        for (const auto& version : versions) {
            if (version != prefix && !startsWith(version, prefix + ".")) continue;
            if (!wanted.empty()) {
                if (version == wanted) return version;
                continue;
            }
            if (!isStable(version)) continue;
            candidates.push_back(version);
        }
    }
    if (candidates.empty()) return {};
    auto best = std::max_element(candidates.begin(), candidates.end(), versionLess);
    return *best;
}

std::string NeoForgeCatalog::installerFileVersion(const std::string& gameVersion, const std::string& selected) {
    if (isLegacy(gameVersion) && !startsWith(selected, gameVersion + "-")) return gameVersion + "-" + selected;
    return selected;
}

std::string NeoForgeCatalog::installerUrl(const std::string& gameVersion, const std::string& selected) {
    if (selected.empty()) return {};
    if (isLegacy(gameVersion)) {
        const std::string fileVersion = installerFileVersion(gameVersion, selected);
        return std::string(kMavenBase) + "net/neoforged/forge/" + fileVersion + "/forge-" + fileVersion + "-installer.jar";
    }
    return std::string(kMavenBase) + "net/neoforged/neoforge/" + selected + "/neoforge-" + selected + "-installer.jar";
}

int NeoForgeCatalog::requiredJavaMajor(const std::string& gameVersion) {
    if (!startsWith(gameVersion, "1.")) return 17;
    const auto parts = numericParts(gameVersion.substr(2));
    if (parts.empty()) return 17;
    const long long minor = parts[0];
    const long long patch = parts.size() > 1 ? parts[1] : 0;
    if (minor >= 21) return 21;
    if (minor == 20 && patch >= 5) return 21;
    return 17;
}

} // namespace itsl3

#include "itsl3/JavaRuntime.h"
#include <algorithm>
#include <cctype>

namespace itsl3 {
namespace {
std::string lowerCopy(const std::string& input) {
    std::string out = input;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string detectVendor(const std::string& lower) {
    if (lower.find("temurin") != std::string::npos || lower.find("eclipse adoptium") != std::string::npos) return "Eclipse Adoptium";
    if (lower.find("microsoft") != std::string::npos) return "Microsoft OpenJDK";
    if (lower.find("zulu") != std::string::npos) return "Azul Zulu";
    if (lower.find("corretto") != std::string::npos) return "Amazon Corretto";
    if (lower.find("graal") != std::string::npos) return "GraalVM";
    if (lower.find("semeru") != std::string::npos || lower.find("ibm") != std::string::npos) return "IBM Semeru";
    if (lower.find("oracle") != std::string::npos) return "Oracle";
    if (lower.find("openjdk") != std::string::npos) return "OpenJDK";
    if (lower.find("java(tm)") != std::string::npos) return "Oracle";
    return "未知";
}
} // namespace

int JavaRuntime::parseMajorFromVersion(const std::string& version) {
    // 版本号可能是 1.8.0_392、17.0.9+9、21、21-ea
    std::vector<int> parts;
    std::string current;
    for (const char c : version) {
        if (c >= '0' && c <= '9') {
            current += c;
        } else if (!current.empty()) {
            try {
                parts.push_back(std::stoi(current));
            } catch (...) {
                return 0;
            }
            current.clear();
            if (parts.size() == 3) break;
        }
    }
    if (!current.empty() && parts.size() < 3) {
        try {
            parts.push_back(std::stoi(current));
        } catch (...) {
            return 0;
        }
    }
    if (parts.empty()) return 0;
    if (parts[0] == 1 && parts.size() >= 2) return parts[1];
    return parts[0];
}

JavaVersionInfo JavaRuntime::parseVersionOutput(const std::string& output) {
    JavaVersionInfo info;
    const std::string lower = lowerCopy(output);
    info.vendor = detectVendor(lower);

    const std::string marker = "version \"";
    const auto begin = output.find(marker);
    if (begin == std::string::npos) return info;
    const auto start = begin + marker.size();
    const auto end = output.find('"', start);
    if (end == std::string::npos) return info;
    info.version = output.substr(start, end - start);
    info.major = parseMajorFromVersion(info.version);
    if (info.major <= 0) {
        info.version.clear();
        info.vendor.clear();
    }
    return info;
}

int JavaRuntime::selectBestIndex(const std::vector<int>& majors, int requiredMajor) {
    int bestHigher = -1;
    int bestLower = -1;
    for (int i = 0; i < static_cast<int>(majors.size()); ++i) {
        const int major = majors[static_cast<size_t>(i)];
        if (major <= 0) continue;
        if (major == requiredMajor) return i;
        if (major > requiredMajor) {
            if (bestHigher < 0 || major < majors[static_cast<size_t>(bestHigher)]) bestHigher = i;
        } else {
            if (bestLower < 0 || major > majors[static_cast<size_t>(bestLower)]) bestLower = i;
        }
    }
    return bestHigher >= 0 ? bestHigher : bestLower;
}
} // namespace itsl3

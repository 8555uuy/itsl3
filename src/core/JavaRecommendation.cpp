#include "itsl3/JavaRecommendation.h"
#include <vector>

namespace itsl3 {
int JavaRecommendation::featureForGameVersion(const std::string& gameVersion) {
    std::vector<int> parts;
    std::string current;
    for (char c : gameVersion) {
        if (c >= '0' && c <= '9') current += c;
        else if (!current.empty()) {
            parts.push_back(std::stoi(current));
            current.clear();
        }
        if (parts.size() == 3) break;
    }
    if (!current.empty() && parts.size() < 3) parts.push_back(std::stoi(current));
    if (parts.empty()) return 17;
    if (parts[0] != 1) return 21;
    if (parts.size() < 2 || parts[1] <= 16) return 8;
    if (parts[1] <= 17) return 17;
    if (parts[1] < 20) return 17;
    if (parts.size() >= 3 && parts[1] == 20 && parts[2] <= 1) return 17;
    return 21;
}
} // namespace itsl3

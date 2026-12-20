#pragma once
#include <string>
#include <vector>

namespace itsl3 {
struct Diagnosis {
    std::string ruleId;
    std::string summary;
    std::string evidence;
    std::vector<std::string> suggestions;
};

class CrashDoctor {
public:
    static std::vector<Diagnosis> analyze(const std::string& log);
};
} // namespace itsl3

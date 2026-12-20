#include "itsl3/CrashDoctor.h"
#include <algorithm>
#include <sstream>

namespace itsl3 {
namespace {
struct Rule {
    const char* id;
    const char* keyword;
    const char* summary;
    std::vector<std::string> suggestions;
};

std::string evidenceFor(const std::string& log, const std::string& keyword) {
    std::istringstream input(log);
    std::string line;
    while (std::getline(input, line)) {
        if (line.find(keyword) != std::string::npos) {
            if (line.size() > 500) line.resize(500);
            return line;
        }
    }
    return keyword;
}
}

std::vector<Diagnosis> CrashDoctor::analyze(const std::string& log) {
    const std::vector<Rule> rules = {
        {"JAVA-001", "UnsupportedClassVersionError", "游戏或 Mod 需要更高版本的 Java。",
         {"检查实例的 Java 版本，1.20.2 及以后通常使用 Java 21。", "在实例设置中重新选择 Java 后重试。"}},
        {"MEM-001", "OutOfMemoryError", "游戏运行内存不足。",
         {"适当提高实例最大内存，但不要把系统内存全部分给游戏。", "减少大型整合包中不必要的内容。"}},
        {"MOD-001", "MissingModsException", "日志显示可能缺少 Mod 前置。",
         {"检查证据行中的 ModID 与要求版本。", "安装匹配当前游戏版本和加载器的前置 Mod。"}},
        {"MOD-002", "NoClassDefFoundError", "某个类无法加载，常见于前置缺失、Mod 版本不匹配或加载器混用。",
         {"核对最近安装或更新的 Mod。", "确认 Mod 同时匹配游戏版本与加载器，不要混用 Forge 和 Fabric 文件。"}},
        {"MOD-003", "MixinApplyError", "Mod 的 Mixin 注入失败，可能与其他 Mod 或游戏版本冲突。",
         {"优先检查证据附近出现的 ModID。", "用二分法停用最近添加的 Mod，确认冲突组合。"}},
        {"GPU-001", "Pixel format not accelerated", "显卡驱动或 OpenGL 环境不可用。",
         {"更新显卡驱动。", "检查是否错误地使用了远程桌面或不受支持的渲染环境。"}},
        {"NET-001", "Failed to download", "运行库或资源下载失败。",
         {"检查网络，并在设置中切换官方源与 BMCLAPI。", "重新执行安装，已下载且校验通过的文件会复用。"}},
        {"MOD-004", "DuplicateModsFoundException", "发现重复 Mod。",
         {"删除 mods 目录中同一 ModID 的重复文件，只保留匹配版本。"}}
    };
    std::vector<Diagnosis> result;
    for (const auto& rule : rules) {
        if (log.find(rule.keyword) == std::string::npos) continue;
        Diagnosis d;
        d.ruleId = rule.id;
        d.summary = rule.summary;
        d.evidence = evidenceFor(log, rule.keyword);
        d.suggestions = rule.suggestions;
        result.push_back(std::move(d));
    }
    return result;
}
} // namespace itsl3

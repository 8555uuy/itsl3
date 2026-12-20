#include "itsl3/CrashDoctor.h"
#include <algorithm>
#include <sstream>

namespace itsl3 {
namespace {
struct Rule {
    const char* id;
    std::vector<std::string> keywords;
    const char* summary;
    std::vector<std::string> suggestions;
};

// 在日志里找第一条包含任一关键字的行作为证据；对内存错误优先找 heap space 细节行
std::string evidenceFor(const std::string& log, const Rule& rule) {
    std::istringstream input(log);
    std::string line;
    std::string firstMatch;
    while (std::getline(input, line)) {
        for (const auto& keyword : rule.keywords) {
            if (line.find(keyword) == std::string::npos) continue;
            if (firstMatch.empty()) {
                firstMatch = line;
                if (line.size() > 500) line.resize(500);
            }
            // 内存错误的 "Java heap space" 行信息量更大
            if (rule.id == "MEM-001" && line.find("Java heap space") != std::string::npos) {
                std::string detailed = line;
                if (detailed.size() > 500) detailed.resize(500);
                return detailed;
            }
        }
    }
    return firstMatch.empty() ? rule.keywords.front() : firstMatch;
}
}

std::vector<Diagnosis> CrashDoctor::analyze(const std::string& log) {
    const std::vector<Rule> rules = {
        {"JAVA-001", {"UnsupportedClassVersionError"},
         "游戏或 Mod 需要更高版本的 Java。",
         {"检查实例的 Java 版本，1.17 使用 Java 16+，1.18-1.20.4 使用 Java 17，1.20.5 及以后使用 Java 21。",
          "在设置页的 Java 管理中一键下载匹配的运行时，或在实例设置中重新选择 Java 后重试。"}},
        {"JAVA-002", {"Unsupported major.minor version", "class file version"},
         "Java 版本过旧，无法运行当前内容。",
         {"证据行中的 xx.0 数字代表需要的 class 文件版本：61=Java 17，65=Java 21。",
          "下载并使用对应版本的 Java，而不是系统默认的旧版本。"}},
        {"JVM-001", {"Could not reserve enough space for object heap", "unable to create native thread"},
         "无法为 JVM 分配请求的内存。",
         {"当前 Java 可能是 32 位，或系统可用内存不足；换用 64 位 Java。",
          "适当调小实例最大内存后再试。"}},
        {"MEM-001", {"OutOfMemoryError"},
         "游戏运行内存不足。",
         {"适当提高实例最大内存（建议 4-8 GB），但不要把系统内存全部分给游戏。",
          "减少大型整合包中不必要的内容；如果分配了很大的内存仍崩溃，可能是物理内存真的不够。"}},
        {"MOD-001", {"MissingModsException", "Missing or unsupported mandatory dependencies"},
         "日志显示可能缺少 Mod 前置。",
         {"检查证据行中的 ModID 与要求版本。",
          "安装匹配当前游戏版本和加载器的前置 Mod（下载页安装 Mod 时会自动带上前置）。"}},
        {"MOD-002", {"NoClassDefFoundError", "ClassNotFoundException"},
         "某个类无法加载，常见于前置缺失、Mod 版本不匹配或加载器混用。",
         {"核对证据行里报错的包名，找到所属 Mod。",
          "确认 Mod 同时匹配游戏版本与加载器，不要混用 Forge 和 Fabric 文件。",
          "刚更新过 Mod 的话，检查它的新前置是否也已更新。"}},
        {"MOD-003", {"MixinApplyError", "Mixin apply failed", "MixinTargetNotFound"},
         "Mod 的 Mixin 注入失败，可能与其他 Mod 或游戏版本冲突。",
         {"优先检查证据附近出现的 ModID。",
          "用二分法停用最近添加的 Mod，确认冲突组合。",
          "确认 Mod 与当前游戏小版本完全一致，Mixin 对版本极其敏感。"}},
        {"MOD-004", {"DuplicateModsFoundException", "duplicate module"},
         "发现重复 Mod。",
         {"删除 mods 目录中同一 ModID 的重复文件，只保留匹配版本。",
          "注意 jar 和 jar.disabled 同时存在时也会重复，启用前先删除旧副本。"}},
        {"MOD-005", {"Incompatible mod set!", "Mod file .* is not compatible", "Failed to parse mod config"},
         "Mod 集合不兼容或 Mod 文件损坏。",
         {"检查证据行中列出的 Mod 及原因。",
          "重新下载对应的 Mod 文件（文件可能下载不完整），或更换与当前环境匹配的版本。"}},
        {"MOD-006", {"LoadingError", "Failed to load mod", "Mod loading error has occurred"},
         "Mod 加载阶段出现错误。",
         {"查看证据行之后的几行，通常会指出具体哪个 Mod 抛出了异常。",
          "单独移除可疑 Mod 后再启动，确认后向 Mod 作者反馈。"}},
        {"MOD-007", {"ModResolutionException", "Exceptions mod data", "provided mod file is not valid"},
         "Mod 解析失败，文件可能不是当前加载器能识别的格式。",
         {"确认没有把 Forge 的 Mod 放进 Fabric 实例（或相反）。",
          "确认文件是 .jar 而不是网盘套壳压缩包。"}},
        {"FILE-001", {"AccessDeniedException", "FileNotFoundException", "FileSystemException"},
         "文件读取或写入被拒绝。",
         {"检查实例目录是否被杀毒软件、OneDrive 同步或资源管理器占用。",
          "尝试把游戏目录移动到没有中文和空格的纯英文路径。"}},
        {"DISK-001", {"No space left on device"},
         "磁盘空间不足。",
         {"清理游戏所在磁盘，保留至少 2 GB 空间。",
          "启动器设置里可以更换数据目录到剩余空间更大的磁盘。"}},
        {"GPU-001", {"Pixel format not accelerated", "GLX error", "OpenGL error", "Failed to create OpenGL context"},
         "显卡驱动或 OpenGL 环境不可用。",
         {"更新显卡驱动（核显笔记本注意更新核显驱动而非独显）。",
          "检查是否错误地使用了远程桌面或不受支持的渲染环境。",
          "双显卡设备可在系统设置中为 Java 指定高性能 GPU。"}},
        {"GPU-002", {"OpenAL initialization failed", "Couldn't open OpenAL"},
         "音频设备初始化失败。",
         {"检查声卡与音频驱动，或临时禁用蓝牙音频设备。",
          "游戏一般会自动回退到无声模式，此错误通常不致命。"}},
        {"NET-001", {"Failed to download", "Download failed"},
         "运行库或资源下载失败。",
         {"检查网络，并在设置中切换官方源与 BMCLAPI。",
          "重新执行安装，已下载且校验通过的文件会复用。"}},
        {"NET-002", {"UnknownHostException", "Connection refused", "Connection reset", "Timed out"},
         "连接服务器失败（网络不通或被墙）。",
         {"检查代理 / VPN 设置；国内直连建议在下载源设置中选择“自动”使用镜像。",
          "进入服务器失败时，确认服务器地址与端口正确。"}},
        {"AUTH-001", {"Invalid session", "InvalidSessionException", "SessionException"},
         "登录会话无效。",
         {"如果是外置登录，令牌可能过期：重新登录账号即可。",
          "离线账号无法进入需要正版验证的服务器，这是正常限制。"}},
        {"AUTH-002", {"ForbiddenOperationException", "Invalid credentials", "UserMigratableException"},
         "账号凭据校验失败。",
         {"检查邮箱 / 用户名与密码是否正确；LittleSkin 等皮肤站账号需在对应站点注册。",
          "频繁尝试会触发限流，稍等几分钟再试。"}},
        {"LANG-001", {"Character .* is not supported", "Unsupported char"},
         "路径或参数包含无法处理的字符。",
         {"把游戏安装到纯英文路径，避免中文、空格或特殊符号。"}},
    };
    std::vector<Diagnosis> result;
    for (const auto& rule : rules) {
        bool matched = false;
        for (const auto& keyword : rule.keywords) {
            if (log.find(keyword) != std::string::npos) { matched = true; break; }
        }
        if (!matched) continue;
        Diagnosis d;
        d.ruleId = rule.id;
        d.summary = rule.summary;
        d.evidence = evidenceFor(log, rule);
        d.suggestions = rule.suggestions;
        result.push_back(std::move(d));
    }
    return result;
}
} // namespace itsl3

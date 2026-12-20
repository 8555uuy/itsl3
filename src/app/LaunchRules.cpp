#include "LaunchRules.h"
#include <QRegularExpression>
#include <QSysInfo>

namespace LaunchRules {

QString osName() {
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("osx");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("linux");
#else
    return QStringLiteral("unknown");
#endif
}

QString osArch() {
    const QString arch = QSysInfo::currentCpuArchitecture().toLower();
    if (arch == "x86_64" || arch == "amd64") return QStringLiteral("x86_64");
    if (arch == "x86" || arch == "i386" || arch == "i686") return QStringLiteral("x86");
    if (arch == "arm64" || arch == "aarch64") return QStringLiteral("arm64");
    return arch;
}

QString osVersion() {
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    return QSysInfo::kernelVersion();
#else
    return QSysInfo::productVersion();
#endif
}

bool ruleMatches(const QJsonObject& rule, const QHash<QString, bool>& features) {
    const auto os = rule.value("os").toObject();
    if (!os.isEmpty()) {
        if (os.contains("name") && os.value("name").toString() != osName()) return false;
        if (os.contains("arch") && os.value("arch").toString() != osArch()) return false;
        if (os.contains("version")) {
            const QRegularExpression pattern(os.value("version").toString());
            if (!pattern.isValid() || !pattern.match(osVersion()).hasMatch()) return false;
        }
    }
    const auto required = rule.value("features").toObject();
    for (auto it = required.begin(); it != required.end(); ++it) {
        if (features.value(it.key(), false) != it.value().toBool()) return false;
    }
    return true;
}

bool allow(const QJsonArray& rules, const QHash<QString, bool>& features) {
    if (rules.isEmpty()) return true;
    bool allowed = false;
    for (const auto& value : rules) {
        const auto rule = value.toObject();
        if (!ruleMatches(rule, features)) continue;
        allowed = rule.value("action").toString() == "allow";
    }
    return allowed;
}

bool libraryAllowed(const QJsonObject& library, const QHash<QString, bool>& features) {
    return allow(library.value("rules").toArray(), features);
}

QJsonObject nativeDownload(const QJsonObject& library) {
    const auto classifiers = library.value("downloads").toObject().value("classifiers").toObject();
    if (classifiers.isEmpty()) return {};

    QStringList candidates;
    const auto natives = library.value("natives").toObject();
    const QString os = osName();
    QString templateKey = natives.value(os).toString();
    // 个别新版本清单用 macos 作为键名
    if (templateKey.isEmpty() && os == "osx") templateKey = natives.value("macos").toString();
    if (!templateKey.isEmpty()) {
        const bool is64 = osArch() != "x86";
        templateKey.replace("${arch}", is64 ? "64" : "32");
        candidates << templateKey;
    }
    // 旧版清单里未写 natives 字段时的兜底
    if (os == "windows") {
        if (osArch() == "x86") candidates << "natives-windows-32";
        else candidates << "natives-windows-64" << "natives-windows-x86_64";
        candidates << "natives-windows";
    } else if (os == "osx") {
        candidates << "natives-osx" << "natives-macos";
    } else if (os == "linux") {
        candidates << "natives-linux";
    }
    for (const auto& key : candidates) {
        if (classifiers.contains(key)) return classifiers.value(key).toObject();
    }
    return {};
}

} // namespace LaunchRules

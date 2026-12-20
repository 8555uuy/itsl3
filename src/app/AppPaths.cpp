#include "AppPaths.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {
// 读取/写入“数据目录”覆盖项时不能依赖 dataRoot 本身（否则会变成先有鸡还是先有蛋）
QSettings rootSettings() {
    return QSettings("itsl3", "itsl3");
}

bool writableDirectory(const QString& path) {
    if (path.isEmpty()) return false;
    if (!QDir().mkpath(path)) return false;
    QFile probe(path + "/.itsl3-write-test-" + QString::number(QCoreApplication::applicationPid()));
    if (!probe.open(QIODevice::WriteOnly)) return false;
    const bool ok = probe.write("ok") == 2;
    probe.close();
    probe.remove();
    return ok;
}

QString clean(const QString& path) {
    return QDir::cleanPath(QDir(path).absolutePath());
}
} // namespace

bool AppPaths::isWritable(const QString& dir) {
    return writableDirectory(dir);
}

QString AppPaths::customDataRoot() {
    const QString value = rootSettings().value("dataRoot").toString().trimmed();
    return value.isEmpty() ? QString() : clean(value);
}

QString AppPaths::defaultDataRoot() {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString portable = clean(appDir + "/data");
    // 便携模式：程序旁存在 portable.flag 或已有 data 目录，并且确实可写（避免放在 Program Files 时静默失败）
    if ((QDir(portable).exists() || QFile::exists(appDir + "/portable.flag")) && writableDirectory(portable)) {
        return portable;
    }
    const QString roaming = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QStringList candidates{
        // 与早期版本保持同一目录（<AppData>/itsl3），已有数据可直接沿用
        clean(roaming + "/.."),
        clean(roaming),
        clean(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/itsl3"),
        clean(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/itsl3"),
        clean(QDir::homePath() + "/.itsl3"),
        portable,
    };
    for (const auto& candidate : candidates) {
        if (writableDirectory(candidate)) return candidate;
    }
    // 全都不允许写入时仍返回系统目录，后续写操作会给出带路径的错误提示
    return clean(roaming);
}

QString AppPaths::dataRoot() {
    static QString cached;
    if (!cached.isEmpty()) return cached;
    const QString custom = customDataRoot();
    if (!custom.isEmpty()) {
        if (writableDirectory(custom)) {
            cached = custom;
            return cached;
        }
        // 自定义目录失效（U 盘拔出、权限变化等）时回退，不阻塞启动
    }
    cached = defaultDataRoot();
    return cached;
}

bool AppPaths::setCustomDataRoot(const QString& path, QString* error) {
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        rootSettings().remove("dataRoot");
        return true;
    }
    const QString target = clean(trimmed);
    if (!writableDirectory(target)) {
        if (error) *error = "目录无法创建或不可写：" + target;
        return false;
    }
    auto settings = rootSettings();
    settings.setValue("dataRoot", target);
    settings.sync();
    return true;
}

void AppPaths::ensureDirectories() {
    for (const auto& path : {dataRoot(), versionsDir(), librariesDir(), assetsDir(), instancesDir(), runtimesDir(), logsDir(), updatesDir(), avatarCacheDir()}) {
        QDir().mkpath(path);
    }
}

#define ITSL3_SUBDIR(name, sub) QString AppPaths::name() { return dataRoot() + sub; }
ITSL3_SUBDIR(versionsDir, "/versions")
ITSL3_SUBDIR(librariesDir, "/libraries")
ITSL3_SUBDIR(assetsDir, "/assets")
ITSL3_SUBDIR(instancesDir, "/instances")
ITSL3_SUBDIR(runtimesDir, "/runtimes")
ITSL3_SUBDIR(logsDir, "/logs")
ITSL3_SUBDIR(updatesDir, "/updates")
ITSL3_SUBDIR(avatarCacheDir, "/cache/avatars")
ITSL3_SUBDIR(accountsFile, "/accounts.json")
ITSL3_SUBDIR(settingsFile, "/settings.ini")
#undef ITSL3_SUBDIR

QString AppPaths::instanceDir(const QString& id) {
    return instancesDir() + "/" + id;
}

QString AppPaths::instanceConfigPath(const QString& id) {
    return instanceDir(id) + "/instance.ini";
}

#include "InstanceFiles.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStringList>
#include <QVector>

namespace {

void setError(QString* error, const QString& message) {
    if (error) *error = message;
}

bool copyDirectory(const QString& from, const QString& to, QString* error) {
    if (!QDir().mkpath(to)) {
        setError(error, "无法创建目录：" + to);
        return false;
    }
    QDirIterator it(from, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString relative = QDir(from).relativeFilePath(it.filePath());
        const QString target = to + "/" + relative;
        if (it.fileInfo().isDir()) {
            if (!QDir().mkpath(target)) {
                setError(error, "无法创建目录：" + target);
                return false;
            }
        } else {
            if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
                setError(error, "无法创建目录：" + QFileInfo(target).absolutePath());
                return false;
            }
            if (!QFile::copy(it.filePath(), target)) {
                setError(error, "无法复制文件：" + it.filePath() + " → " + target);
                return false;
            }
        }
    }
    return true;
}

void removeTree(const QString& path) {
    if (path.isEmpty()) return;
    const QFileInfo info(path);
    if (info.isDir()) QDir(path).removeRecursively();
    else if (info.exists()) QFile::remove(path);
}

bool readJson(const QString& path, QJsonObject* object) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return false;
    if (object) *object = doc.object();
    return true;
}

bool writeJson(const QString& path, const QJsonObject& object, QString* error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setError(error, "无法写入版本 JSON：" + path + "（" + file.errorString() + "）");
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        setError(error, "版本 JSON 保存失败：" + path + "（" + file.errorString() + "）");
        return false;
    }
    return true;
}

QString copyIdCandidate(const QString& base, int index) {
    return index <= 1 ? base + "-copy" : base + "-copy" + QString::number(index);
}

bool pathTaken(const QString& root, const QString& id) {
    const QString versions = root + "/versions/" + id;
    const QString instances = root + "/instances/" + id;
#ifdef Q_OS_WIN
    const auto fold = Qt::CaseInsensitive;
#else
    const auto fold = Qt::CaseSensitive;
#endif
    const auto list = QDir(root + "/versions").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto& entry : list) {
        if (entry.compare(id, fold) == 0) return true;
    }
    const auto instList = QDir(root + "/instances").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto& entry : instList) {
        if (entry.compare(id, fold) == 0) return true;
    }
    return QDir(versions).exists() || QDir(instances).exists() || QFile::exists(versions) || QFile::exists(instances);
}

} // namespace

bool InstanceFiles::validateId(const QString& id, QString* error) {
    const QString value = id.trimmed();
    if (value.isEmpty()) {
        setError(error, "名称不能为空");
        return false;
    }
    if (value.size() > 64) {
        setError(error, "名称不能超过 64 个字符");
        return false;
    }
    if (value == "." || value == "..") {
        setError(error, "名称不能是 . 或 ..");
        return false;
    }
    if (value.endsWith('.') || value.endsWith(' ')) {
        setError(error, "名称不能以空格或点结尾");
        return false;
    }
    static const QString illegal = QStringLiteral("\\/:*?\"<>|");
    for (const QChar ch : value) {
        if (ch.unicode() < 0x20 || illegal.contains(ch)) {
            setError(error, QString("名称包含非法字符：%1").arg(ch));
            return false;
        }
    }
    static const QSet<QString> reserved{
        "con", "prn", "aux", "nul",
        "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
        "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"
    };
    if (reserved.contains(value.section('.', 0, 0).toLower())) {
        setError(error, "名称是 Windows 保留设备名：" + value);
        return false;
    }
    return true;
}

bool InstanceFiles::renameInstance(const QString& root, const QString& oldId, const QString& newIdRaw,
                                   QString* error) {
    const QString oldName = oldId.trimmed();
    const QString newName = newIdRaw.trimmed();
    QString why;
    if (!validateId(oldName, &why)) {
        setError(error, "原名称无效：" + why);
        return false;
    }
    if (!validateId(newName, &why)) {
        setError(error, "新名称无效：" + why);
        return false;
    }
    if (oldName == newName) {
        setError(error, "新名称与原名称相同");
        return false;
    }
    const QString versionsRoot = root + "/versions";
    const QString oldVer = versionsRoot + "/" + oldName;
    const QString newVer = versionsRoot + "/" + newName;
    if (!QDir(oldVer).exists()) {
        setError(error, "找不到版本目录：" + oldVer);
        return false;
    }
    if (pathTaken(root, newName)) {
        setError(error, "目标名称已存在：" + newName);
        return false;
    }
    if (!QFile::exists(oldVer + "/" + oldName + ".json")) {
        setError(error, "版本 JSON 不存在：" + oldVer + "/" + oldName + ".json");
        return false;
    }

    // 先收集引用旧 ID 的加载器版本，重命名后同步更新 inheritsFrom / jar
    struct RefUpdate {
        QString path;
        QJsonObject original;
        QJsonObject updated;
    };
    QVector<RefUpdate> refs;
    for (const auto& dirId : QDir(versionsRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (dirId == oldName) continue;
        const QString jsonPath = versionsRoot + "/" + dirId + "/" + dirId + ".json";
        QJsonObject obj;
        if (!readJson(jsonPath, &obj)) continue;
        QJsonObject updated = obj;
        bool changed = false;
        if (updated.value("inheritsFrom").toString() == oldName) {
            updated.insert("inheritsFrom", newName);
            changed = true;
        }
        if (updated.value("jar").toString() == oldName) {
            updated.insert("jar", newName);
            changed = true;
        }
        if (changed) refs.push_back({jsonPath, obj, updated});
    }

    if (!QFile::rename(oldVer, newVer)) {
        setError(error, "无法重命名版本目录（可能被游戏、Java 进程或资源管理器占用）：" + oldVer);
        return false;
    }
    // 目录已改名：内部 JSON / jar 的源路径位于新目录中，仍使用旧文件名
    const QString oldJson = newVer + "/" + oldName + ".json";
    const QString newJson = newVer + "/" + newName + ".json";
    const QString oldJar = newVer + "/" + oldName + ".jar";
    const QString newJar = newVer + "/" + newName + ".jar";
    bool jsonRenamed = false;
    bool jarRenamed = false;
    const QString oldInst = root + "/instances/" + oldName;
    const QString newInst = root + "/instances/" + newName;
    bool instRenamed = false;
    int refsWritten = 0;

    const auto rollback = [&]() {
        for (int i = refsWritten - 1; i >= 0; --i) writeJson(refs.at(i).path, refs.at(i).original, nullptr);
        if (instRenamed) QFile::rename(newInst, oldInst);
        if (jarRenamed) QFile::rename(newJar, oldJar);
        if (jsonRenamed) QFile::rename(newJson, oldJson);
        QFile::rename(newVer, oldVer);
    };

    if (!QFile::rename(oldJson, newJson)) {
        rollback();
        setError(error, "无法重命名版本 JSON：" + oldJson);
        return false;
    }
    jsonRenamed = true;
    if (QFile::exists(oldJar)) {
        if (!QFile::rename(oldJar, newJar)) {
            rollback();
            setError(error, "无法重命名版本 jar：" + oldJar);
            return false;
        }
        jarRenamed = true;
    }

    QJsonObject versionObject;
    if (!readJson(newJson, &versionObject)) {
        rollback();
        setError(error, "重命名后的版本 JSON 无法读取：" + newJson);
        return false;
    }
    versionObject.insert("id", newName);
    if (!writeJson(newJson, versionObject, error)) {
        rollback();
        return false;
    }

    for (auto& ref : refs) {
        QString refError;
        if (!writeJson(ref.path, ref.updated, &refError)) {
            setError(error, "无法更新引用该版本的实例：" + refError);
            rollback();
            return false;
        }
        ++refsWritten;
    }

    if (QDir(oldInst).exists()) {
        if (!QFile::rename(oldInst, newInst)) {
            rollback();
            setError(error, "无法重命名实例目录（可能被游戏或资源管理器占用）：" + oldInst);
            return false;
        }
        instRenamed = true;
    }
    return true;
}

bool InstanceFiles::copyInstance(const QString& root, const QString& oldId, QString* newId, QString* error) {
    const QString oldName = oldId.trimmed();
    QString why;
    if (!validateId(oldName, &why)) {
        setError(error, "实例名称无效：" + why);
        return false;
    }
    const QString oldVer = root + "/versions/" + oldName;
    if (!QDir(oldVer).exists() || !QFile::exists(oldVer + "/" + oldName + ".json")) {
        setError(error, "找不到可复制的版本目录：" + oldVer);
        return false;
    }

    QString candidate;
    for (int i = 1; i < 1000; ++i) {
        candidate = copyIdCandidate(oldName, i);
        if (!validateId(candidate, nullptr)) {
            setError(error, "无法生成副本名称（名称过长）");
            return false;
        }
        if (!pathTaken(root, candidate)) break;
        candidate.clear();
    }
    if (candidate.isEmpty()) {
        setError(error, "无法生成可用的副本名称，请先清理过期的副本");
        return false;
    }

    const QString newVer = root + "/versions/" + candidate;
    const QString oldInst = root + "/instances/" + oldName;
    const QString newInst = root + "/instances/" + candidate;
    const auto cleanup = [&]() {
        removeTree(newVer);
        removeTree(newInst);
    };

    if (!copyDirectory(oldVer, newVer, error)) {
        cleanup();
        return false;
    }
    const QString oldJson = newVer + "/" + oldName + ".json";
    const QString newJson = newVer + "/" + candidate + ".json";
    const QString oldJar = newVer + "/" + oldName + ".jar";
    const QString newJar = newVer + "/" + candidate + ".jar";
    if (!QFile::rename(oldJson, newJson)) {
        cleanup();
        setError(error, "无法重命名副本的版本 JSON：" + oldJson);
        return false;
    }
    if (QFile::exists(oldJar) && !QFile::rename(oldJar, newJar)) {
        cleanup();
        setError(error, "无法重命名副本的版本 jar：" + oldJar);
        return false;
    }
    QJsonObject versionObject;
    if (!readJson(newJson, &versionObject)) {
        cleanup();
        setError(error, "副本的版本 JSON 无法读取：" + newJson);
        return false;
    }
    versionObject.insert("id", candidate);
    if (!writeJson(newJson, versionObject, error)) {
        cleanup();
        return false;
    }

    if (QDir(oldInst).exists()) {
        if (!copyDirectory(oldInst, newInst, error)) {
            cleanup();
            return false;
        }
        if (QFile::exists(newInst + "/instance.ini")) {
            QSettings ini(newInst + "/instance.ini", QSettings::IniFormat);
            ini.remove("instance/name");
            ini.remove("instance/favorite");
            ini.sync();
        }
    }
    if (newId) *newId = candidate;
    return true;
}

bool InstanceFiles::removeInstance(const QString& root, const QString& id, QString* error) {
    const QString name = id.trimmed();
    QString why;
    if (!validateId(name, &why)) {
        setError(error, "实例名称无效：" + why);
        return false;
    }
    const QString verDir = root + "/versions/" + name;
    const QString instDir = root + "/instances/" + name;
    const bool hasVer = QDir(verDir).exists();
    const bool hasInst = QDir(instDir).exists();
    if (!hasVer && !hasInst) {
        setError(error, "实例不存在：" + name);
        return false;
    }
    QStringList failures;
    if (hasVer && !QDir(verDir).removeRecursively()) {
        failures << "版本目录（可能被游戏、Java 进程或资源管理器占用）：" + verDir;
    }
    if (hasInst && !QDir(instDir).removeRecursively()) {
        failures << "实例目录（含存档、Mod 与配置，可能被占用）：" + instDir;
    }
    if (!failures.isEmpty()) {
        setError(error, "无法完整删除：" + failures.join("；"));
        return false;
    }
    return true;
}

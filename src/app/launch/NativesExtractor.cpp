#include "NativesExtractor.h"
#include "../LaunchRules.h"
#include "itsl3/ZipArchive.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSet>

namespace {

bool isMetaEntry(const QString& rel) {
    const QString lower = rel.toLower();
    if (lower.startsWith(QStringLiteral("meta-inf/"))) return true;
    if (lower.contains(QStringLiteral("/meta-inf/"))) return true;
    if (lower.endsWith(QStringLiteral(".sf")) || lower.endsWith(QStringLiteral(".rsa")) || lower.endsWith(QStringLiteral(".dsa"))) return true;
    return false;
}

} // namespace

bool NativesExtractor::extract(const QJsonObject& resolvedJson, const QString& librariesDir,
                               const QString& targetDir, QString* error) {
    const QHash<QString, bool> features{{QStringLiteral("has_custom_resolution"), true}};
    QStringList nativePaths;
    QSet<QString> seen;
    for (const auto& value : resolvedJson.value(QStringLiteral("libraries")).toArray()) {
        const auto library = value.toObject();
        if (!LaunchRules::libraryAllowed(library, features)) continue;
        const auto native = LaunchRules::nativeDownload(library);
        if (native.isEmpty()) continue;
        QString rel = native.value(QStringLiteral("path")).toString();
        if (rel.isEmpty()) rel = native.value(QStringLiteral("path")).toString();
        if (rel.isEmpty()) continue;
        const QString full = librariesDir + QLatin1Char('/') + rel;
        if (!seen.contains(full)) {
            seen.insert(full);
            nativePaths << full;
        }
    }

    if (!QDir().mkpath(targetDir)) {
        if (error) *error = QStringLiteral("无法创建 natives 目录：") + targetDir;
        return false;
    }

    const QString staging = targetDir + QStringLiteral(".staging");
    QDir(staging).removeRecursively();
    QDir().mkpath(staging);

    int extractedArchives = 0;
    QStringList problems;
    for (const QString& path : nativePaths) {
        if (!QFileInfo::exists(path)) {
            problems << QStringLiteral("缺少库文件：") + QFileInfo(path).fileName();
            continue;
        }
        std::string zipErr;
        const int count = itsl3::ZipArchive::extractAll(path.toStdString(), staging.toStdString(), &zipErr);
        if (count < 0) {
            problems << QStringLiteral("natives 压缩包损坏：") + QFileInfo(path).fileName();
        } else {
            ++extractedArchives;
        }
    }

    QSet<QString> expected;
    int copied = 0;
    if (extractedArchives > 0) {
        QDirIterator it(staging, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QString rel = QDir(staging).relativeFilePath(it.filePath());
            if (isMetaEntry(rel)) continue;
            expected.insert(rel);
            const QString dst = targetDir + QLatin1Char('/') + rel;
            const QFileInfo srcInfo(it.filePath());
            const QFileInfo dstInfo(dst);
            if (dstInfo.exists() && dstInfo.size() == srcInfo.size()) {
                QFile::setPermissions(dst, srcInfo.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
                continue;
            }
            QDir().mkpath(QFileInfo(dst).absolutePath());
            if (dstInfo.exists() && !QFile::remove(dst)) {
                // 正被另一个正在运行的游戏锁定，直接沿用旧文件
                continue;
            }
            if (!QFile::copy(srcInfo.absoluteFilePath(), dst)) {
                if (!QFileInfo::exists(dst)) problems << QStringLiteral("无法写入 natives 文件：") + rel;
                continue;
            }
            QFile::setPermissions(dst, srcInfo.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
            ++copied;
        }

        // 清理已不属于当前版本的残留 DLL
        QDirIterator existing(targetDir, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
        QStringList stale;
        while (existing.hasNext()) {
            existing.next();
            const QString rel = QDir(targetDir).relativeFilePath(existing.filePath());
            if (!expected.contains(rel)) stale << existing.filePath();
        }
        for (const QString& path : stale) QFile::remove(path);
    }

    QDir(staging).removeRecursively();
    if (!problems.isEmpty()) {
        if (error) *error = problems.join(QStringLiteral("\n"));
        return false;
    }
    (void)copied;
    return true;
}

#include "CurseForgeSupport.h"
#include <QDateTime>
#include <QRegularExpression>
#include <QTextDocument>

namespace curseforge {

QString loaderTag(const QString& loader) {
    if (loader == "fabric" || loader == "quilt") return "Fabric";
    if (loader == "forge") return "Forge";
    if (loader == "neoforge") return "NeoForge";
    return {};
}

QJsonObject normalizeFile(const QJsonObject& file) {
    QJsonObject out;
    const qint64 fileId = static_cast<qint64>(file.value("id").toDouble());
    QString filename = file.value("fileName").toString();
    if (filename.isEmpty()) filename = file.value("name").toString();
    QString display = file.value("displayName").toString();
    if (display.isEmpty()) display = file.value("display").toString();
    if (display.isEmpty()) display = filename;
    QString date = file.value("fileDate").toString();
    if (date.isEmpty()) date = file.value("uploaded_at").toString();
    QString type;
    if (file.contains("releaseType")) {
        const int release = static_cast<int>(file.value("releaseType").toDouble());
        type = release == 1 ? "release" : release == 2 ? "beta" : "alpha";
    } else {
        type = file.value("type").toString();
    }
    // PCL2 做法：CF versions/gameVersions 混有 Client/Forge/Fabric 等标签，需拆分为游戏版本与加载器
    QJsonArray gameVersions;
    QJsonArray loaders;
    const auto tags = file.value("gameVersions").toArray(file.value("versions").toArray());
    const QStringList loaderNames{"fabric", "forge", "neoforge", "quilt", "liteloader"};
    for (const auto& tag : tags) {
        const QString name = tag.toString().trimmed();
        if (name.isEmpty()) continue;
        const QString lower = name.toLower();
        if (loaderNames.contains(lower)) {
            QString canonical = lower;
            canonical[0] = canonical[0].toUpper();
            if (!loaders.contains(canonical)) loaders.append(canonical);
        } else if (name.at(0).isDigit() && !gameVersions.contains(name)) {
            gameVersions.append(name);
        }
    }
    for (const auto& l : file.value("loaders").toArray()) {
        const QString name = l.toString().trimmed();
        if (name.isEmpty()) continue;
        bool alreadyThere = false;
        for (const auto& existing : loaders) {
            if (existing.toString().compare(name, Qt::CaseInsensitive) == 0) { alreadyThere = true; break; }
        }
        if (!alreadyThere) loaders.append(name);
    }
    QString sha1;
    for (const auto& hash : file.value("hashes").toArray()) {
        const auto entry = hash.toObject();
        // 官方 API 与 cfwidget 的哈希算法字段为 algo，部分接口为 algorithm；1 = SHA1
        const QJsonValue algo = entry.contains("algo") ? entry.value("algo") : entry.value("algorithm");
        if (algo.toInt() == 1 || algo.toString().compare("SHA1", Qt::CaseInsensitive) == 0) {
            sha1 = entry.value("value").toString();
            if (!sha1.isEmpty()) break;
        }
    }
    const QString downloadUrl = file.value("downloadUrl").toString();
    const QString idText = QString::number(fileId);
    out.insert("id", idText);
    out.insert("fileId", idText);
    out.insert("name", display);
    out.insert("filename", filename);
    out.insert("versionName", display);
    out.insert("type", type);
    out.insert("gameVersions", gameVersions);
    out.insert("loaders", loaders);
    out.insert("date", date);
    out.insert("downloads", file.value("downloads").toDouble(file.value("downloadCount").toDouble()));
    out.insert("size", file.value("fileLength").toDouble(file.value("filesize").toDouble()));
    out.insert("url", downloadUrl);
    out.insert("sha1", sha1);
    // 保留原始依赖声明（relationType == 3 为必须前置依赖），供安装侧自动安装
    out.insert("dependencies", file.value("dependencies").toArray());
    return out;
}

QJsonObject pickFile(const QJsonArray& files, const QString& game, const QString& loader, bool requireLoader) {
    QJsonObject best;
    QDateTime bestDate;
    for (const auto& value : files) {
        const auto file = value.toObject();
        bool gameOk = false;
        for (const auto& g : file.value("gameVersions").toArray()) {
            if (g.toString() == game) {
                gameOk = true;
                break;
            }
        }
        if (!gameOk) continue;
        if (requireLoader) {
            const QString tag = loaderTag(loader == "neoforge" && game == "1.20.1" ? "forge" : loader);
            bool loaderOk = tag.isEmpty();
            for (const auto& l : file.value("loaders").toArray()) {
                if (l.toString().compare(tag, Qt::CaseInsensitive) == 0
                    || (loader == "quilt" && l.toString().compare("Fabric", Qt::CaseInsensitive) == 0)) {
                    loaderOk = true;
                    break;
                }
            }
            if (!loaderOk) continue;
        }
        const QDateTime date = QDateTime::fromString(file.value("date").toString(), Qt::ISODate);
        const bool bestIsRelease = !best.isEmpty() && best.value("type").toString() == "release";
        const bool isRelease = file.value("type").toString() == "release";
        if (best.isEmpty()
            || (isRelease && !bestIsRelease)
            || (isRelease == bestIsRelease && date.isValid() && (!bestDate.isValid() || date > bestDate))) {
            best = file;
            bestDate = date;
        }
    }
    return best;
}

double downloadsTotal(const QJsonValue& value) {
    if (value.isObject()) return value.toObject().value("total").toDouble();
    return value.toDouble();
}

QString htmlToPlainText(const QString& html) {
    if (!Qt::mightBeRichText(html)) return html;
    QTextDocument document;
    document.setHtml(html);
    return document.toPlainText().simplified();
}

QString extractProjectRef(const QString& raw) {
    const QString input = raw.trimmed();
    if (input.isEmpty()) return {};
    const QRegularExpression urlPattern(
        "curseforge\\.com/minecraft/(?:mc-mods|shaderpacks|modpacks|mc-addons|mc-textures)/([0-9A-Za-z_-]+)");
    const auto match = urlPattern.match(input);
    if (match.hasMatch()) return match.captured(1);
    // 显式 cf:slug / cf:数字ID 前缀
    if (input.left(3).compare("cf:", Qt::CaseInsensitive) == 0) {
        const QString rest = input.mid(3).trimmed();
        if (QRegularExpression("^[0-9A-Za-z_.-]{2,64}$").match(rest).hasMatch()) return rest;
        return {};
    }
    // 纯数字 CurseForge 项目 ID
    if (QRegularExpression("^[0-9]{2,12}$").match(input).hasMatch()) return input;
    return {};
}

int classIdForKind(const QString& kind) {
    if (kind == "shader") return 6552;
    if (kind == "modpack") return 4471;
    return 6;
}

QString widgetSegment(const QString& kind) {
    if (kind == "shader") return "shaderpacks";
    if (kind == "modpack") return "modpacks";
    return "mc-mods";
}

} // namespace curseforge

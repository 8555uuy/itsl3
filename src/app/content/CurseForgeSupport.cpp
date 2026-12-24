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
    QString date = file.value("fileDate").toString();
    if (date.isEmpty()) date = file.value("uploaded_at").toString();
    QString type;
    if (file.contains("releaseType")) {
        const int release = static_cast<int>(file.value("releaseType").toDouble());
        type = release == 1 ? "release" : release == 2 ? "beta" : "alpha";
    } else {
        type = file.value("type").toString();
    }
    QJsonArray gameVersions;
    QJsonArray loaders;
    for (const auto& tag : file.value("gameVersions").toArray(file.value("versions").toArray())) {
        const QString name = tag.toString();
        if (name.isEmpty()) continue;
        gameVersions.append(name);
        if (name == "Fabric" || name == "Forge" || name == "NeoForge" || name == "Quilt") loaders.append(name);
    }
    QString sha1;
    for (const auto& hash : file.value("hashes").toArray()) {
        const auto entry = hash.toObject();
        if (entry.value("algorithm").toInt() == 1 || entry.value("algorithm").toString() == "SHA1") {
            sha1 = entry.value("value").toString();
        }
    }
    const QString downloadUrl = file.value("downloadUrl").toString();
    out.insert("fileId", QString::number(fileId));
    out.insert("filename", filename);
    out.insert("versionName", display.isEmpty() ? filename : display);
    out.insert("type", type);
    out.insert("gameVersions", gameVersions);
    out.insert("loaders", loaders);
    out.insert("date", date);
    out.insert("downloads", file.value("downloads").toDouble());
    out.insert("size", file.value("fileLength").toDouble(file.value("filesize").toDouble()));
    out.insert("url", downloadUrl);
    out.insert("sha1", sha1);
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
                if (l.toString() == tag) {
                    loaderOk = true;
                    break;
                }
            }
            if (!loaderOk) continue;
        }
        const QDateTime date = QDateTime::fromString(file.value("date").toString(), Qt::ISODateWithMs);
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
    // 裸输入只接受 slug 风格或纯数字，避免把长句当项目名
    if (QRegularExpression("^[0-9A-Za-z_-]{2,64}$").match(input).hasMatch()) return input;
    return {};
}

QString widgetSegment(const QString& kind) {
    if (kind == "shader") return "shaderpacks";
    if (kind == "modpack") return "modpacks";
    return "mc-mods";
}

} // namespace curseforge

#include "ModMetadata.h"
#include "itsl3/ZipArchive.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>

namespace modmeta {
namespace {

QString stringFromValue(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    if (v.isDouble() || v.isBool()) return v.toVariant().toString();
    if (v.isObject()) {
        const auto obj = v.toObject();
        if (obj.contains(QStringLiteral("version"))) return stringFromValue(obj.value(QStringLiteral("version")));
        const QString zh = obj.value(QStringLiteral("zh_cn")).toString();
        if (!zh.isEmpty()) return zh;
        const QString en = obj.value(QStringLiteral("en_us")).toString();
        if (!en.isEmpty()) return en;
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (it.value().isString()) return it.value().toString();
        }
    }
    return {};
}

QString iconFromValue(const QJsonValue& v) {
    if (v.isString()) return v.toString().trimmed();
    if (v.isObject()) {
        // 常见为 {"32x32": "icon.png", "64x64": "icon.png"}，取分辨率最大的路径
        int bestSize = -1;
        QString best;
        const auto obj = v.toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (!it.value().isString()) continue;
            const int side = it.key().section(QLatin1Char('x'), 0, 0).toInt();
            if (side >= bestSize) { bestSize = side; best = it.value().toString(); }
        }
        return best;
    }
    return {};
}

QString normalizeZipEntry(QString entry) {
    entry = entry.trimmed();
    while (entry.startsWith(QLatin1Char('/'))) entry.remove(0, 1);
    return entry;
}

// 从 Forge/NeoForge TOML 文本中解析键值对（处理引号转义、单引号字面量、多行字符串与注释）
QMap<QString, QString> parseTomlBlock(const QString& text) {
    QMap<QString, QString> map;
    int i = 0;
    const int n = text.size();
    while (i < n) {
        // 跳过空白与注释
        while (i < n && (text[i].isSpace() || text[i] == QLatin1Char(','))) ++i;
        if (i >= n) break;
        if (text[i] == QLatin1Char('#')) {
            while (i < n && text[i] != QLatin1Char('\n')) ++i;
            continue;
        }
        if (text[i] == QLatin1Char('[')) {
            // 新表/数组表头结束当前块
            break;
        }

        // 读取键
        QString key;
        if (text[i] == QLatin1Char('"') || text[i] == QLatin1Char('\'')) {
            const QChar q = text[i++];
            while (i < n && text[i] != q) { key += text[i]; ++i; }
            if (i < n) ++i;
        } else {
            while (i < n && !text[i].isSpace() && text[i] != QLatin1Char('=')) { key += text[i]; ++i; }
        }
        while (i < n && text[i].isSpace()) ++i;
        if (i >= n || text[i] != QLatin1Char('=')) { ++i; continue; }
        ++i;
        while (i < n && text[i].isSpace()) ++i;
        if (i >= n) break;

        QString value;
        if (text.mid(i, 3) == QLatin1String("\"\"\"")) {
            i += 3;
            if (i < n && text[i] == QLatin1Char('\n')) ++i;
            while (i < n && text.mid(i, 3) != QLatin1String("\"\"\"")) {
                if (text[i] == QLatin1Char('\\') && i + 1 < n) {
                    const QChar next = text[i + 1];
                    if (next == QLatin1Char('n')) value += QLatin1Char('\n');
                    else if (next == QLatin1Char('t')) value += QLatin1Char('\t');
                    else value += next;
                    i += 2;
                } else { value += text[i]; ++i; }
            }
            if (text.mid(i, 3) == QLatin1String("\"\"\"")) i += 3;
        } else if (text[i] == QLatin1Char('"')) {
            ++i;
            while (i < n) {
                const QChar c = text[i];
                if (c == QLatin1Char('"')) { ++i; break; }
                if (c == QLatin1Char('\\') && i + 1 < n) {
                    const QChar next = text[i + 1];
                    if (next == QLatin1Char('n')) value += QLatin1Char('\n');
                    else if (next == QLatin1Char('t')) value += QLatin1Char('\t');
                    else if (next == QLatin1Char('r')) value += QLatin1Char('\r');
                    else value += next;
                    i += 2;
                } else { value += c; ++i; }
            }
        } else if (text[i] == QLatin1Char('\'')) {
            ++i;
            while (i < n && text[i] != QLatin1Char('\'')) { value += text[i]; ++i; }
            if (i < n) ++i;
        } else {
            while (i < n && text[i] != QLatin1Char('\n') && text[i] != QLatin1Char('#')) { value += text[i]; ++i; }
            value = value.trimmed();
        }
        if (!key.isEmpty()) map.insert(key, value.trimmed());
        while (i < n && text[i] != QLatin1Char('\n')) ++i;
        if (i < n) ++i;
    }
    return map;
}

QString firstModTomlBlock(const QString& text, bool* foundTable) {
    *foundTable = false;
    static const QRegularExpression headerRe(QStringLiteral("(?m)^\\s*\\[\\[mods\\]\\]\\s*$"));
    const auto match = headerRe.match(text);
    if (!match.hasMatch()) return text;
    *foundTable = true;
    const int start = match.capturedEnd();
    static const QRegularExpression nextTableRe(QStringLiteral("(?m)^\\s*\\["));
    const auto next = nextTableRe.match(text, start);
    return next.hasMatch() ? text.mid(start, next.capturedStart() - start) : text.mid(start);
}

QString readZipText(const std::string& zip, const QString& entry, QTemporaryDir& tmp, const std::vector<std::string>& entries) {
    const QString clean = normalizeZipEntry(entry);
    if (clean.isEmpty()) return {};
    if (!entries.empty()) {
        bool exact = false;
        for (const auto& e : entries) if (QString::fromStdString(e) == clean) { exact = true; break; }
        if (!exact) return {};
    }
    std::string err;
    const QString outDir = tmp.path();
    QFile::remove(outDir + QLatin1Char('/') + clean);
    if (!itsl3::ZipArchive::extractEntry(zip, clean.toStdString(), outDir.toStdString(), &err)) return {};
    QFile f(outDir + QLatin1Char('/') + clean);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

QString manifestImplementationVersion(const std::string& zip, QTemporaryDir& tmp, const std::vector<std::string>& entries) {
    const QString mf = readZipText(zip, QStringLiteral("META-INF/MANIFEST.MF"), tmp, entries);
    static const QRegularExpression re(QStringLiteral("(?m)^Implementation-Version:\\s*(.+?)\\s*$"));
    const auto m = re.match(mf);
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}

} // namespace

ModMeta parseJar(const QString& jarPath) {
    ModMeta meta;
    QTemporaryDir tmp;
    if (!tmp.isValid()) return meta;
    std::string zipErr;
    const std::string zip = jarPath.toStdString();
    const auto entries = itsl3::ZipArchive::entries(zip, &zipErr);
    if (entries.empty() && !zipErr.empty()) return meta;

    auto hasEntry = [&entries](const QString& name) {
        for (const auto& e : entries) if (QString::fromStdString(e) == name) return true;
        return false;
    };

    const auto fillJsonMeta = [&](const QJsonObject& obj, const QString& nameKey, const QString& versionKey, const QString& descKey, const QString& iconKey, const QString& idKey) {
        meta.name = stringFromValue(obj.value(nameKey));
        meta.version = stringFromValue(obj.value(versionKey));
        meta.description = stringFromValue(obj.value(descKey));
        meta.iconEntry = normalizeZipEntry(iconFromValue(obj.value(iconKey)));
        meta.id = stringFromValue(obj.value(idKey));
    };

    if (hasEntry(QStringLiteral("quilt.mod.json"))) {
        const QString text = readZipText(zip, QStringLiteral("quilt.mod.json"), tmp, entries);
        const auto obj = QJsonDocument::fromJson(text.toUtf8()).object();
        const auto ql = obj.value(QStringLiteral("quilt_loader")).toObject();
        const auto qmeta = ql.value(QStringLiteral("metadata")).toObject();
        meta.loader = QStringLiteral("quilt");
        meta.id = ql.value(QStringLiteral("id")).toString();
        meta.name = stringFromValue(ql.value(QStringLiteral("name")));
        if (meta.name.isEmpty()) meta.name = stringFromValue(qmeta.value(QStringLiteral("name")));
        meta.version = stringFromValue(ql.value(QStringLiteral("version")));
        meta.description = stringFromValue(ql.value(QStringLiteral("description")));
        if (meta.description.isEmpty()) meta.description = stringFromValue(qmeta.value(QStringLiteral("description")));
        meta.iconEntry = iconFromValue(ql.value(QStringLiteral("icon")));
        if (meta.iconEntry.isEmpty()) meta.iconEntry = iconFromValue(qmeta.value(QStringLiteral("icon")));
        meta.iconEntry = normalizeZipEntry(meta.iconEntry);
        return meta;
    }

    if (hasEntry(QStringLiteral("fabric.mod.json"))) {
        const QString text = readZipText(zip, QStringLiteral("fabric.mod.json"), tmp, entries);
        const auto obj = QJsonDocument::fromJson(text.toUtf8()).object();
        meta.loader = QStringLiteral("fabric");
        fillJsonMeta(obj, QStringLiteral("name"), QStringLiteral("version"), QStringLiteral("description"),
                     QStringLiteral("icon"), QStringLiteral("id"));
        return meta;
    }

    const bool neo = hasEntry(QStringLiteral("META-INF/neoforge.mods.toml"));
    const bool forge = !neo && hasEntry(QStringLiteral("META-INF/mods.toml"));
    if (neo || forge) {
        meta.loader = neo ? QStringLiteral("neoforge") : QStringLiteral("forge");
        const QString raw = readZipText(zip, neo ? QStringLiteral("META-INF/neoforge.mods.toml") : QStringLiteral("META-INF/mods.toml"), tmp, entries);
        bool foundTable = false;
        const QString block = firstModTomlBlock(raw, &foundTable);
        const auto values = parseTomlBlock(block);
        meta.name = values.value(QStringLiteral("displayName"));
        if (meta.name.isEmpty()) meta.name = values.value(QStringLiteral("modId"));
        meta.id = values.value(QStringLiteral("modId"));
        meta.version = values.value(QStringLiteral("version"));
        meta.description = values.value(QStringLiteral("description"));
        meta.iconEntry = normalizeZipEntry(values.value(QStringLiteral("logoFile")));
        if (meta.version.contains(QStringLiteral("${"))) {
            const QString impl = manifestImplementationVersion(zip, tmp, entries);
            if (!impl.isEmpty()) meta.version = impl;
        }
        if (meta.version.contains(QStringLiteral("${"))) meta.version.clear();
        return meta;
    }

    if (hasEntry(QStringLiteral("mcmod.info"))) {
        meta.loader = QStringLiteral("legacy");
        const QString text = readZipText(zip, QStringLiteral("mcmod.info"), tmp, entries);
        QJsonArray arr;
        const auto doc = QJsonDocument::fromJson(text.toUtf8());
        if (doc.isArray()) arr = doc.array();
        else if (doc.isObject()) arr = doc.object().value(QStringLiteral("modList")).toArray();
        if (!arr.isEmpty()) {
            const auto obj = arr.first().toObject();
            fillJsonMeta(obj, QStringLiteral("name"), QStringLiteral("version"), QStringLiteral("description"),
                         QStringLiteral("logoFile"), QStringLiteral("modid"));
        }
    }
    return meta;
}

QVariantMap parseToMap(const QString& jarPath) {
    const ModMeta m = parseJar(jarPath);
    return QVariantMap{
        {QStringLiteral("name"), m.name}, {QStringLiteral("version"), m.version},
        {QStringLiteral("description"), m.description}, {QStringLiteral("iconEntry"), m.iconEntry},
        {QStringLiteral("id"), m.id}, {QStringLiteral("loader"), m.loader}
    };
}

QVariantList instanceModsList(const QString& runDir, const QVariantMap& updatesByFile, const QString& iconCacheDir) {
    QVariantList list;
    QDir().mkpath(iconCacheDir);
    QDirIterator it(runDir + QStringLiteral("/mods"), {QStringLiteral("*.jar"), QStringLiteral("*.jar.disabled")}, QDir::Files);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        QVariantMap item;
        item[QStringLiteral("file")] = info.fileName();
        item[QStringLiteral("enabled")] = info.suffix() == QLatin1String("jar");
        item[QStringLiteral("size")] = info.size();
        item[QStringLiteral("modified")] = info.lastModified().toMSecsSinceEpoch();
        const ModMeta meta = parseJar(info.absoluteFilePath());
        item[QStringLiteral("name")] = meta.name.isEmpty() ? info.completeBaseName() : meta.name;
        item[QStringLiteral("version")] = meta.version;
        item[QStringLiteral("modId")] = meta.id;
        item[QStringLiteral("loader")] = meta.loader;
        item[QStringLiteral("description")] = meta.description;
        item[QStringLiteral("iconEntry")] = meta.iconEntry;

        QString iconPath;
        if (!meta.iconEntry.isEmpty()) {
            const QString key = QString::fromLatin1(QCryptographicHash::hash(
                (info.absoluteFilePath() + QLatin1Char('|') + meta.iconEntry).toUtf8(), QCryptographicHash::Md5).toHex());
            const QString cached = iconCacheDir + QLatin1Char('/') + key + QStringLiteral(".png");
            if (QFileInfo::exists(cached)) {
                iconPath = cached;
            } else {
                QTemporaryDir tmp;
                if (tmp.isValid()) {
                    std::string err;
                    if (itsl3::ZipArchive::extractEntry(info.absoluteFilePath().toStdString(), meta.iconEntry.toStdString(), tmp.path().toStdString(), &err)) {
                        const QString extracted = tmp.path() + QLatin1Char('/') + meta.iconEntry;
                        if (QFileInfo::exists(extracted)) {
                            const QString tmpOut = cached + QLatin1String(".tmp-") + QString::number(QCoreApplication::applicationPid()) + QLatin1String("-") + QString::number(reinterpret_cast<quintptr>(&info) & 0xffff);
                            if (QFile::copy(extracted, tmpOut)) {
                                if (QFile::rename(tmpOut, cached)) iconPath = cached;
                                else QFile::remove(tmpOut);
                            }
                        }
                    }
                }
            }
        }
        item[QStringLiteral("iconFile")] = iconPath;

        const auto upd = updatesByFile.value(info.fileName()).toMap();
        item[QStringLiteral("hasUpdate")] = !upd.isEmpty();
        item[QStringLiteral("updateVersion")] = upd.value(QStringLiteral("versionNumber")).toString();
        list.append(item);
    }
    std::sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
        const auto x = a.toMap(), y = b.toMap();
        if (x.value(QStringLiteral("hasUpdate")).toBool() != y.value(QStringLiteral("hasUpdate")).toBool())
            return x.value(QStringLiteral("hasUpdate")).toBool();
        if (x.value(QStringLiteral("enabled")).toBool() != y.value(QStringLiteral("enabled")).toBool())
            return x.value(QStringLiteral("enabled")).toBool();
        return x.value(QStringLiteral("name")).toString().compare(y.value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
    });
    return list;
}

} // namespace modmeta

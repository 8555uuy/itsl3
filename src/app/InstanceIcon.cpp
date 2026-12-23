#include "InstanceIcon.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMap>
#include <QRegularExpression>
#include <QUrl>
#include <QVariantMap>

namespace {

struct BuiltinIcon {
    const char* key;
    const char* label;
    const char* file;     // assets/blocks 下文件名（不含扩展名）
    const char* pclName;  // PCL2 Images/Blocks 下文件名（不含扩展名）
};

const BuiltinIcon kBuiltins[] = {
    {"grass", "草方块（正式版）", "grass", "Grass"},
    {"command", "命令方块（快照）", "command", "CommandBlock"},
    {"cobble", "圆石（远古版本）", "cobble", "CobbleStone"},
    {"anvil", "铁砧（Forge）", "anvil", "Anvil"},
    {"fabric", "布料（Fabric）", "fabric", "Fabric"},
    {"neoforge", "狐狸（NeoForge）", "neoforge", "NeoForge"},
    {"grasspath", "土径（OptiFine）", "grasspath", "GrassPath"},
    {"egg", "鸡蛋（LiteLoader）", "egg", "Egg"},
    {"goldblock", "金块（愚人节）", "goldblock", "GoldBlock"},
    {"redstoneblock", "红石块", "redstoneblock", "RedstoneBlock"},
    {"lampon", "红石灯（开）", "lampon", "RedstoneLampOn"},
    {"lampoff", "红石灯（关）", "lampoff", "RedstoneLampOff"},
};

QString simpleIniValue(const QString& filePath, const QString& key) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
    const QString target = key.toLower();
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';') || line.startsWith('[')) continue;
        const int eq = line.indexOf('=');
        if (eq <= 0) continue;
        if (line.left(eq).trimmed().toLower() == target) return line.mid(eq + 1).trimmed();
    }
    return QString();
}

bool writeSimpleIniValues(const QString& filePath, const QList<QPair<QString, QString>>& values, QString* error) {
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    QStringList lines;
    QFile f(filePath);
    if (f.exists() && f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            QString line = QString::fromUtf8(f.readLine());
            if (line.endsWith('\n')) line.chop(1);
            if (line.endsWith('\r')) line.chop(1);
            lines.append(line);
        }
        f.close();
    }
    for (const auto& kv : values) {
        bool found = false;
        for (QString& line : lines) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith('[')) continue;
            const int eq = line.indexOf('=');
            if (eq > 0 && line.left(eq).trimmed().compare(kv.first, Qt::CaseInsensitive) == 0) {
                line = kv.first + "=" + kv.second;
                found = true;
            }
        }
        if (!found) lines.append(kv.first + "=" + kv.second);
    }
    QFile out(filePath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (error) *error = QStringLiteral("无法写入配置：") + filePath;
        return false;
    }
    const QByteArray data = (lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
    out.write(data);
    return true;
}

QString localFileUrl(const QString& path) {
    return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString();
}

// 从 PCL2 Logo 字符串解析出图片源；返回空表示无法识别
QString sourceFromLogoValue(const QString& logo, const QStringList& baseDirs, QString* matchedKey) {
    if (matchedKey) matchedKey->clear();
    const QString trimmed = logo.trimmed();
    if (trimmed.isEmpty()) return QString();
    for (const auto& b : kBuiltins) {
        const QString pclTag = QStringLiteral("pack://application:,,,/images/Blocks/") + QLatin1String(b.pclName) + QStringLiteral(".png");
        const QString bareTag = QString::fromLatin1(b.pclName) + QStringLiteral(".png");
        if (trimmed.compare(pclTag, Qt::CaseInsensitive) == 0
            || trimmed.endsWith(bareTag, Qt::CaseInsensitive)) {
            if (matchedKey) *matchedKey = QLatin1String(b.key);
            return instanceicon::builtinSource(QLatin1String(b.key));
        }
    }
    // 文件形式：PCL\Logo.png（相对版本目录）或完整路径
    QString rel = trimmed;
    rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (QFileInfo(rel).isAbsolute() && QFileInfo::exists(rel)) {
        return localFileUrl(rel);
    }
    for (const QString& base : baseDirs) {
        const QString candidate = base + QLatin1Char('/') + rel;
        if (QFileInfo::exists(candidate)) return localFileUrl(candidate);
    }
    return QString();
}

bool setupLogoCustom(const QString& setupIni) {
    const QString raw = simpleIniValue(setupIni, QStringLiteral("LogoCustom")).toLower();
    return raw == QStringLiteral("true") || raw == QStringLiteral("1");
}

// 在目录内按候选相对路径寻找整合包图标文件
QString findPackIcon(const QString& dir) {
    static const QStringList names{QStringLiteral("PCL/Logo.png"), QStringLiteral("icon.png"),
                                   QStringLiteral("icon.jpg"), QStringLiteral("modpack.png")};
    for (const QString& n : names) {
        const QString p = dir + QLatin1Char('/') + n;
        if (QFileInfo::exists(p)) return p;
    }
    return QString();
}

} // namespace

QString instanceicon::builtinSource(const QString& key) {
    for (const auto& b : kBuiltins) {
        if (key == QLatin1String(b.key))
            return QStringLiteral("qrc:/assets/blocks/") + QLatin1String(b.file) + QStringLiteral(".png");
    }
    return QStringLiteral("qrc:/assets/blocks/grass.png");
}

QString instanceicon::pclLogoForKey(const QString& key) {
    for (const auto& b : kBuiltins) {
        if (key == QLatin1String(b.key)) {
            return QStringLiteral("pack://application:,,,/images/Blocks/") + QLatin1String(b.pclName) + QStringLiteral(".png");
        }
    }
    return QStringLiteral("pack://application:,,,/images/Blocks/Grass.png");
}

QVariantList instanceicon::iconOptions() {
    QVariantList out;
    out.append(QVariantMap{{"key", "auto"}, {"label", "自动（按版本类型）"}, {"source", ""}});
    for (const auto& b : kBuiltins) {
        out.append(QVariantMap{{"key", QLatin1String(b.key)}, {"label", QString::fromUtf8(b.label)},
                               {"source", builtinSource(QLatin1String(b.key))}});
    }
    return out;
}

bool instanceicon::isBuiltinKey(const QString& key) {
    for (const auto& b : kBuiltins) {
        if (key == QLatin1String(b.key)) return true;
    }
    return false;
}

QString instanceicon::autoKeyFor(const QString& id, const QJsonObject& raw, const QJsonObject& resolved) {
    const QString type = raw.value(QStringLiteral("type")).toString();
    const QString mainClass = resolved.value(QStringLiteral("mainClass")).toString().toLower();
    QString hay = id.toLower() + QLatin1Char(' ') + mainClass + QLatin1Char(' ')
                  + raw.value(QStringLiteral("inheritsFrom")).toString().toLower() + QLatin1Char(' ')
                  + resolved.value(QStringLiteral("id")).toString().toLower();
    // 加载器库名也能佐证类型（部分整合包 mainClass 与 id 都不含特征）
    const auto libs = resolved.value(QStringLiteral("libraries")).toArray();
    for (const auto& v : libs) {
        const QString name = v.toObject().value(QStringLiteral("name")).toString().toLower();
        if (name.contains(QStringLiteral("fabric")) || name.contains(QStringLiteral("forge"))
            || name.contains(QStringLiteral("neoforge")) || name.contains(QStringLiteral("optifine"))
            || name.contains(QStringLiteral("liteloader"))) {
            hay += QLatin1Char(' ') + name;
        }
    }

    // 远古版本（Alpha / Beta / Classic / rd 等）：圆石，优先级同 PCL2（不受加载器影响）
    static const QRegularExpression oldRe(
        QStringLiteral("^(a\\d+\\.|b\\d+\\.|c\\d+\\.|rd[- ]|inf-|0\\.0\\.\\d+|alpha|beta|old_alpha|old_beta)"),
        QRegularExpression::CaseInsensitiveOption);
    const QString shortId = id.section(QLatin1Char(' '), 0, 0);
    if (type == QLatin1String("old_alpha") || type == QLatin1String("old_beta")
        || oldRe.match(shortId).hasMatch() || oldRe.match(id).hasMatch()) {
        return QStringLiteral("cobble");
    }

    bool fool = false;
    static const QStringList foolTokens{
        QStringLiteral("15w14a"), QStringLiteral("1.rv-pre1"), QStringLiteral("3d shareware"),
        QStringLiteral("3d_shareware"), QStringLiteral("20w14∞"), QStringLiteral("20w14infinite"),
        QStringLiteral("22w13oneblockatatime"), QStringLiteral("23w13a_or_b"), QStringLiteral("24w14potato"),
        QStringLiteral("25w14craftmine")};
    const QString lowId = id.toLower();
    for (const QString& t : foolTokens) {
        if (lowId.contains(t.toLower())) { fool = true; break; }
    }
    if (!fool && (lowId.contains(QStringLiteral("2.0_red")) || lowId.contains(QStringLiteral("2.0_blue"))
                  || lowId.contains(QStringLiteral("2.0_purple")))) fool = true;

    static const QRegularExpression snapshotRe(QStringLiteral("\\d{2}w\\d{2}[a-z]"), QRegularExpression::CaseInsensitiveOption);
    const bool isSnapshot = !fool && (type == QLatin1String("snapshot")
                                      || snapshotRe.match(shortId).hasMatch()
                                      || shortId.contains(QStringLiteral("-pre"), Qt::CaseInsensitive)
                                      || shortId.contains(QStringLiteral("-rc"), Qt::CaseInsensitive)
                                      || shortId.contains(QStringLiteral("snapshot"), Qt::CaseInsensitive));

    // 覆盖顺序与 PCL2 一致：Fabric > Forge > NeoForge > LiteLoader > OptiFine
    if (hay.contains(QStringLiteral("fabric")) || mainClass.contains(QStringLiteral("fabricmc"))) return QStringLiteral("fabric");
    if (hay.contains(QStringLiteral("neoforge"))) return QStringLiteral("neoforge");
    if (hay.contains(QStringLiteral("forge")) || mainClass.contains(QStringLiteral("forge"))) return QStringLiteral("anvil");
    if (hay.contains(QStringLiteral("liteloader"))) return QStringLiteral("egg");
    if (hay.contains(QStringLiteral("optifine"))) return QStringLiteral("grasspath");
    if (fool) return QStringLiteral("goldblock");
    if (isSnapshot) return QStringLiteral("command");
    return QStringLiteral("grass");
}

instanceicon::IconInfo instanceicon::resolve(const QString& id, const QString& localDir, const QString& externalDir,
                                            const QJsonObject& raw, const QJsonObject& resolved) {
    // 1) 本地 Setup.ini 自定义（用户在 itsl3 或 PCL2 里改的图标）
    const QString localSetup = localDir + QStringLiteral("/PCL/Setup.ini");
    if (setupLogoCustom(localSetup)) {
        QString matchedKey;
        const QString src = sourceFromLogoValue(simpleIniValue(localSetup, QStringLiteral("Logo")),
                                                {localDir}, &matchedKey);
        if (!src.isEmpty()) {
            return {src, matchedKey.isEmpty() ? QStringLiteral("custom") : matchedKey, true};
        }
    }
    // 2) 外部版本目录的 PCL2 设置（从 PCL2 整合包目录直接导入/引用时）
    if (!externalDir.isEmpty() && externalDir != localDir) {
        const QString extSetup = externalDir + QStringLiteral("/PCL/Setup.ini");
        if (setupLogoCustom(extSetup)) {
            QString matchedKey;
            const QString src = sourceFromLogoValue(simpleIniValue(extSetup, QStringLiteral("Logo")),
                                                    {externalDir}, &matchedKey);
            if (!src.isEmpty()) {
                return {src, matchedKey.isEmpty() ? QStringLiteral("custom") : matchedKey, true};
            }
        }
        const QString extLogo = externalDir + QStringLiteral("/PCL/Logo.png");
        if (QFileInfo::exists(extLogo)) {
            return {localFileUrl(extLogo), QStringLiteral("pack"), true};
        }
    }
    // 3) 本地 PCL/Logo.png（整合包自带图标或外部复制过来的）；
    //    若用户曾显式切回“自动”（写入了 LogoCustom=False），则不捡回残留的 Logo.png
    const QString localLogo = localDir + QStringLiteral("/PCL/Logo.png");
    if (QFileInfo::exists(localLogo)) {
        const QString flag = simpleIniValue(localSetup, QStringLiteral("LogoCustom")).toLower();
        const bool explicitlyDisabled = (flag == QStringLiteral("false") || flag == QStringLiteral("0"));
        if (!explicitlyDisabled) {
            return {localFileUrl(localLogo), QStringLiteral("pack"), true};
        }
    }
    // 4) 按类型自动
    const QString key = autoKeyFor(id, raw, resolved);
    return {builtinSource(key), key, false};
}

bool instanceicon::setIcon(const QString& localDir, const QString& key, const QString& filePath, QString* error) {
    const QString pclDir = localDir + QStringLiteral("/PCL");
    const QString setup = pclDir + QStringLiteral("/Setup.ini");
    if (key == QLatin1String("auto")) {
        return writeSimpleIniValues(setup, {{QStringLiteral("Logo"), QString()},
                                            {QStringLiteral("LogoCustom"), QStringLiteral("False")}}, error);
    }
    if (key == QLatin1String("customFile")) {
        if (filePath.isEmpty() || !QFileInfo::exists(filePath)) {
            if (error) *error = QStringLiteral("图标文件不存在");
            return false;
        }
        QImage image(filePath);
        if (image.isNull()) {
            if (error) *error = QStringLiteral("无法识别该图片文件");
            return false;
        }
        QDir().mkpath(pclDir);
        const QString dest = pclDir + QStringLiteral("/Logo.png");
        // 同路径覆盖时先读后写，QImage 已读入内存可直接覆盖
        if (!image.save(dest, "PNG")) {
            if (error) *error = QStringLiteral("保存图标失败：") + dest;
            return false;
        }
        return writeSimpleIniValues(setup, {{QStringLiteral("Logo"), QStringLiteral("PCL\\Logo.png")},
                                            {QStringLiteral("LogoCustom"), QStringLiteral("True")}}, error);
    }
    if (!isBuiltinKey(key)) {
        if (error) *error = QStringLiteral("未知的图标类型");
        return false;
    }
    return writeSimpleIniValues(setup, {{QStringLiteral("Logo"), pclLogoForKey(key)},
                                        {QStringLiteral("LogoCustom"), QStringLiteral("True")}}, error);
}

bool instanceicon::applyPackIconFile(const QString& localDir, const QString& imageFile, QString* error) {
    if (imageFile.isEmpty() || !QFileInfo::exists(imageFile)) return false;
    QImage image(imageFile);
    if (image.isNull()) return false;
    const QString pclDir = localDir + QStringLiteral("/PCL");
    QDir().mkpath(pclDir);
    const QString dest = pclDir + QStringLiteral("/Logo.png");
    if (QFileInfo(imageFile).canonicalFilePath() != QFileInfo(dest).canonicalFilePath()) {
        image = image.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (!image.save(dest, "PNG")) {
        if (error) *error = QStringLiteral("写入整合包图标失败");
        return false;
    }
    return writeSimpleIniValues(pclDir + QStringLiteral("/Setup.ini"),
                                {{QStringLiteral("Logo"), QStringLiteral("PCL\\Logo.png")},
                                 {QStringLiteral("LogoCustom"), QStringLiteral("True")}}, error);
}

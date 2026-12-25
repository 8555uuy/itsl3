#include "LaunchCommandBuilder.h"
#include "../VersionJson.h"
#include "../LaunchRules.h"
#include "itsl3/JavaRequirement.h"
#include "itsl3/ZipArchive.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <algorithm>

namespace {

QStringList argumentValues(const QJsonArray& array, const QHash<QString, bool>& features) {
    QStringList out;
    for (const auto& value : array) {
        if (value.isString()) {
            out << value.toString();
            continue;
        }
        const auto obj = value.toObject();
        if (!LaunchRules::allow(obj.value("rules").toArray(), features)) continue;
        const auto item = obj.value("value");
        if (item.isString()) out << item.toString();
        else if (item.isArray()) {
            for (const auto& entry : item.toArray()) out << entry.toString();
        }
    }
    return out;
}

bool listContainsFlag(const QString& rawArgs, const QString& flag) {
    const auto tokens = itsl3::JavaRequirement::splitCommandLine(rawArgs.toStdString());
    for (const auto& t : tokens) {
        if (QString::fromStdString(t) == flag) return true;
    }
    return false;
}

bool isGcFlag(const QString& arg) {
    static const QRegularExpression re(QStringLiteral(
        "^-XX:(\\+|-)?(Use\\w*GC|ZGenerational|UseCompactObjectHeaders|G1\\w+Percent|G1\\w+Size|MaxGCPauseMillis|MinHeapFreeRatio|MaxHeapFreeRatio)$"));
    return re.match(arg).hasMatch();
}

// 把文件按硬链接或复制写入目标（已存在且大小一致则跳过）
bool placeFile(const QString& source, const QString& target) {
    const QFileInfo srcInfo(source);
    const QFileInfo dstInfo(target);
    if (!srcInfo.exists()) return false;
    if (dstInfo.exists() && dstInfo.size() == srcInfo.size()) return true;
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (dstInfo.exists()) QFile::remove(target);
    if (QFile::link(source, target)) return true;
    return QFile::copy(source, target);
}

} // namespace

QString LaunchCommandBuilder::defaultLanguageCode(const QJsonObject& json) {
    const QString releaseTime = json.value(QStringLiteral("releaseTime")).toString();
    if (!releaseTime.isEmpty() && releaseTime < QStringLiteral("2016-11-11")) return QStringLiteral("zh_CN");
    return QStringLiteral("zh_cn");
}

bool LaunchCommandBuilder::ensureDefaultLanguage(const QString& instanceDir, const QString& code) {
    const QString path = instanceDir + QStringLiteral("/options.txt");
    QFile file(path);
    QString content;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) return false;
        content = QString::fromUtf8(file.readAll());
        file.close();
        static const QRegularExpression langLine(QStringLiteral("(?m)^lang:.*$"));
        if (langLine.match(content).hasMatch()) return true;
        if (!content.isEmpty() && !content.endsWith(QLatin1Char('\n'))) content += QLatin1Char('\n');
    }
    content += QStringLiteral("lang:") + code + QLatin1Char('\n');
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(content.toUtf8());
    return out.commit();
}

int LaunchCommandBuilder::resourcePackFormat(const QJsonObject& json) {
    const auto pv = json.value(QStringLiteral("pack_version"));
    if (pv.isObject() && pv.toObject().value(QStringLiteral("resource")).isDouble())
        return pv.toObject().value(QStringLiteral("resource")).toInt();
    if (json.value(QStringLiteral("pack_version")).isDouble()) return json.value(QStringLiteral("pack_version")).toInt();

    const QString id = json.value(QStringLiteral("id")).toString();
    static const QRegularExpression re(QStringLiteral(R"(^1\.(\d+)(?:\.(\d+))?$)"));
    const auto m = re.match(id);
    if (!m.hasMatch()) return 15;
    const int minor = m.captured(1).toInt();
    if (minor >= 21) return 34;
    if (minor == 20) return m.captured(2).toInt() >= 5 ? 32 : (m.captured(2).toInt() >= 2 ? 18 : 15);
    if (minor >= 16) return minor >= 17 ? 9 : 6;
    return 4;
}

bool LaunchCommandBuilder::applyOfflineSkinPack(const QString& instanceDir, const QString& skinPng, bool slim,
                                                int packFormat, QString* error) {
    if (!QFileInfo::exists(skinPng)) {
        if (error) *error = QStringLiteral("皮肤图片不存在：") + skinPng;
        return false;
    }
    QTemporaryDir stage;
    if (!stage.isValid()) {
        if (error) *error = QStringLiteral("无法创建皮肤资源包临时目录");
        return false;
    }
    QStringList texturePaths{
        QStringLiteral("assets/minecraft/textures/entity/steve.png"),
        QStringLiteral("assets/minecraft/textures/entity/alex.png"),
        QStringLiteral("assets/minecraft/textures/entity/player/wide/steve.png"),
        QStringLiteral("assets/minecraft/textures/entity/player/wide/alex.png"),
        QStringLiteral("assets/minecraft/textures/entity/player/slim/alex.png"),
    };
    if (slim) texturePaths << QStringLiteral("assets/minecraft/textures/entity/slim/alex.png");
    for (const QString& rel : texturePaths) {
        const QString dst = stage.path() + QLatin1Char('/') + rel;
        QDir().mkpath(QFileInfo(dst).absolutePath());
        if (!QFile::copy(skinPng, dst)) {
            if (error) *error = QStringLiteral("写入皮肤贴图失败");
            return false;
        }
    }
    QFile meta(stage.path() + QStringLiteral("/pack.mcmeta"));
    if (!meta.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法写入 pack.mcmeta");
        return false;
    }
    meta.write(QJsonDocument(QJsonObject{{QStringLiteral("pack"), QJsonObject{
        {QStringLiteral("pack_format"), packFormat},
        {QStringLiteral("description"), QStringLiteral("itsl3 offline skin")}
    }}}).toJson(QJsonDocument::Compact));
    meta.close();

    const QString zipPath = instanceDir + QStringLiteral("/resourcepacks/itsl3-skin.zip");
    QDir().mkpath(QFileInfo(zipPath).absolutePath());
    std::string zipError;
    if (!itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), stage.path().toStdString(), &zipError)) {
        if (error) *error = QStringLiteral("打包皮肤资源包失败：") + QString::fromStdString(zipError);
        return false;
    }

    const QString optionsPath = instanceDir + QStringLiteral("/options.txt");
    QString content;
    QFile in(optionsPath);
    if (in.exists() && in.open(QIODevice::ReadOnly)) {
        content = QString::fromUtf8(in.readAll());
        in.close();
    }
    static const QRegularExpression rpLine(QStringLiteral("resourcePacks:\\[[^\\n]*\\]"));
    const auto match = rpLine.match(content);
    QStringList packs;
    if (match.hasMatch()) {
        const QString token = match.captured(0).mid(QStringLiteral("resourcePacks:").size());
        const auto doc = QJsonDocument::fromJson(token.toUtf8());
        for (const auto& v : doc.array()) packs << v.toString();
    }
    if (!packs.contains(QStringLiteral("vanilla"))) packs.prepend(QStringLiteral("vanilla"));
    const QString entry = QStringLiteral("file/itsl3-skin.zip");
    packs.removeAll(entry);
    packs.append(entry); // 放在最后以覆盖默认皮肤
    QJsonArray arr;
    for (const auto& p : packs) arr.append(p);
    const QString line = QStringLiteral("resourcePacks:") + QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    if (match.hasMatch()) {
        content = content.left(match.capturedStart()) + line + content.mid(match.capturedEnd());
    } else {
        if (!content.isEmpty() && !content.endsWith(QLatin1Char('\n'))) content += QLatin1Char('\n');
        content += line + QLatin1Char('\n');
    }
    QSaveFile out(optionsPath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法写入 options.txt");
        return false;
    }
    out.write(content.toUtf8());
    return out.commit();
}

QString LaunchCommandBuilder::ensureVirtualAssets(const QString& assetsDir, const QJsonObject& json, const QString& instanceDir) {
    QString indexId = json.value(QStringLiteral("assetIndex")).toObject().value(QStringLiteral("id")).toString();
    if (indexId.isEmpty()) indexId = json.value(QStringLiteral("assets")).toString();
    if (indexId.isEmpty()) indexId = json.value(QStringLiteral("assets")).toString(QStringLiteral("legacy"));
    const QString virtualRoot = assetsDir + QStringLiteral("/virtual/") + indexId;

    QFile file(assetsDir + QStringLiteral("/indexes/") + indexId + QStringLiteral(".json"));
    if (!file.open(QIODevice::ReadOnly)) return virtualRoot;
    const auto index = QJsonDocument::fromJson(file.readAll()).object();
    const bool isVirtual = index.value(QStringLiteral("virtual")).toBool(false);
    const bool mapToResources = index.value(QStringLiteral("map_to_resources")).toBool(false);
    if (!isVirtual && !mapToResources) return virtualRoot;

    const auto objects = index.value(QStringLiteral("objects")).toObject();
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const QString hash = it.value().toObject().value(QStringLiteral("hash")).toString();
        if (hash.size() < 4 || it.key().contains(QStringLiteral(".."))) continue;
        const QString src = assetsDir + QStringLiteral("/objects/") + hash.left(2) + QLatin1Char('/') + hash;
        const QString relName = it.key();
        if (mapToResources) {
            placeFile(src, instanceDir + QStringLiteral("/resources/") + relName);
        } else {
            placeFile(src, virtualRoot + QLatin1Char('/') + relName);
        }
    }
    return virtualRoot;
}

LaunchCommandResult LaunchCommandBuilder::build(const LaunchBuildSpec& spec) {
    LaunchCommandResult out;
    out.workingDirectory = spec.instanceDir;
    if (spec.resolvedJson.isEmpty()) {
        out.error = QStringLiteral("版本 JSON 为空");
        return out;
    }
    if (spec.account.isEmpty()) {
        out.error = QStringLiteral("请先创建并选择一个账号");
        return out;
    }
    if (spec.instanceDir.contains(QLatin1Char('!')) || spec.instanceDir.contains(QLatin1Char(';'))
        || spec.nativesDir.contains(QLatin1Char('!')) || spec.nativesDir.contains(QLatin1Char(';'))) {
        out.error = QStringLiteral("游戏目录路径不能包含 ! 或 ;（会导致 classpath 参数解析错误）：") + spec.instanceDir;
        return out;
    }

    const QJsonObject& json = spec.resolvedJson;
    const QString mainClass = json.value(QStringLiteral("mainClass")).toString();
    if (mainClass.isEmpty()) {
        out.error = QStringLiteral("版本 JSON 缺少 mainClass");
        return out;
    }
    out.mainClass = mainClass;

    const QString assetIndex = json.value(QStringLiteral("assetIndex")).toObject().value(QStringLiteral("id"))
                                   .toString(json.value(QStringLiteral("assets")).toString(QStringLiteral("legacy")));
    const QString virtualGameAssets = ensureVirtualAssets(spec.assetsDir, json, spec.instanceDir);

    const QHash<QString, bool> features{{QStringLiteral("has_custom_resolution"), true}};
    QStringList classPath;
    QSet<QString> seenCp;
    const auto addCp = [&](const QString& p) {
        if (p.isEmpty() || seenCp.contains(p)) return;
        seenCp.insert(p);
        classPath << p;
    };
    for (const auto& value : json.value(QStringLiteral("libraries")).toArray()) {
        const auto library = value.toObject();
        if (!LaunchRules::libraryAllowed(library, features)) continue;
        QString rel = library.value(QStringLiteral("downloads")).toObject()
                          .value(QStringLiteral("artifact")).toObject().value(QStringLiteral("path")).toString();
        if (rel.isEmpty()) rel = VersionJson::mavenPath(library.value(QStringLiteral("name")).toString());
        if (!rel.isEmpty()) addCp(spec.librariesDir + QLatin1Char('/') + rel);
    }
    const QString versionDir = spec.versionsDir + QLatin1Char('/') + spec.jarId;
    const QString mainJar = versionDir + QLatin1Char('/') + spec.jarId + QStringLiteral(".jar");
    if (QFileInfo::exists(mainJar)) addCp(mainJar);
    out.classPath = classPath;

#ifdef Q_OS_WIN
    const QString separator = QStringLiteral(";");
#else
    const QString separator = QStringLiteral(":");
#endif

    const QString playerName = spec.account.value(QStringLiteral("name")).toString();
    const QString uuid = spec.account.value(QStringLiteral("uuid")).toString();
    const QString token = spec.account.value(QStringLiteral("token")).toString(QStringLiteral("0"));
    const QString accountType = spec.account.value(QStringLiteral("type")).toString(QStringLiteral("offline"));
    const QString userType = accountType == QLatin1String("microsoft") ? QStringLiteral("msa")
                             : (accountType == QLatin1String("external") ? QStringLiteral("mojang") : QStringLiteral("offline"));

    QHash<QString, QString> variables{
        {QStringLiteral("auth_player_name"), playerName}, {QStringLiteral("auth_session"), token},
        {QStringLiteral("auth_uuid"), uuid}, {QStringLiteral("auth_access_token"), token},
        {QStringLiteral("user_type"), userType}, {QStringLiteral("user_properties"), QStringLiteral("{}")},
        {QStringLiteral("version_name"), json.value(QStringLiteral("id")).toString(spec.versionId)},
        {QStringLiteral("game_directory"), spec.instanceDir},
        {QStringLiteral("assets_root"), spec.assetsDir}, {QStringLiteral("game_assets"), virtualGameAssets},
        {QStringLiteral("assets_index_name"), assetIndex},
        {QStringLiteral("version_type"), json.value(QStringLiteral("type")).toString(QStringLiteral("release"))},
        {QStringLiteral("resolution_width"), QString::number(spec.width)},
        {QStringLiteral("resolution_height"), QString::number(spec.height)},
        {QStringLiteral("natives_directory"), spec.nativesDir},
        {QStringLiteral("launcher_name"), QStringLiteral("itsl3")},
        {QStringLiteral("launcher_version"), spec.appVersion},
        {QStringLiteral("library_directory"), spec.librariesDir},
        {QStringLiteral("classpath_separator"), separator},
        {QStringLiteral("classpath"), classPath.join(separator)}
    };
    const auto expand = [&variables](const QString& value) {
        QString s = value;
        for (auto it = variables.constBegin(); it != variables.constEnd(); ++it) {
            s.replace(QStringLiteral("${") + it.key() + QLatin1Char('}'), it.value());
        }
        return s;
    };

    const QString customJvmRaw = spec.customJvmArgs.trimmed().isEmpty() ? QString() : spec.customJvmArgs;
    const auto customJvmTokensRaw = itsl3::JavaRequirement::splitCommandLine(customJvmRaw.toStdString());
    QStringList customJvm;
    for (const auto& t : customJvmTokensRaw) customJvm << expand(QString::fromStdString(t));
    bool userHasXmx = false, userHasXms = false;
    for (const auto& t : customJvm) {
        if (t.startsWith(QStringLiteral("-Xmx"))) userHasXmx = true;
        if (t.startsWith(QStringLiteral("-Xms"))) userHasXms = true;
    }

    const int memoryMb = qMax(512, spec.memoryMb);
    QStringList jvm;
    if (!userHasXms) jvm << QStringLiteral("-Xms") + QString::number(qBound(256, memoryMb / 4, 1024)) + QStringLiteral("m");
    if (!userHasXmx) jvm << QStringLiteral("-Xmx") + QString::number(memoryMb) + QStringLiteral("m");

    const auto argumentsObj = json.value(QStringLiteral("arguments")).toObject();
    QStringList jsonJvm;
    if (argumentsObj.contains(QStringLiteral("jvm"))) {
        for (const auto& value : argumentValues(argumentsObj.value(QStringLiteral("jvm")).toArray(), features)) {
            const QString expanded = expand(value);
            if (expanded == QStringLiteral("-XX:MaxDirectMemorySize=256M")) continue;
            if (spec.gcMode != QLatin1String("none") && isGcFlag(expanded)) continue;
            if (userHasXmx && expanded.startsWith(QStringLiteral("-Xmx"))) continue;
            if (userHasXms && expanded.startsWith(QStringLiteral("-Xms"))) continue;
            jsonJvm << expanded;
        }
    } else {
        jsonJvm << QStringLiteral("-Djava.library.path=") + spec.nativesDir
                << QStringLiteral("-cp") << classPath.join(separator);
    }
    jvm << jsonJvm;

    bool hasLibraryPath = false, hasClasspath = false;
    for (const auto& a : jvm) {
        if (a.startsWith(QStringLiteral("-Djava.library.path="))) hasLibraryPath = true;
        if (a == QStringLiteral("-cp") || a == QStringLiteral("-classpath")) hasClasspath = true;
    }
    if (!hasLibraryPath) jvm << QStringLiteral("-Djava.library.path=") + spec.nativesDir;
    if (!hasClasspath) jvm << QStringLiteral("-cp") << classPath.join(separator);

    // GC 策略
    const bool isG1 = spec.gcMode != QLatin1String("zgc");
    if (spec.gcMode != QLatin1String("none")) {
        if (spec.gcMode == QLatin1String("zgc") && spec.javaMajor >= 15) {
            jvm << QStringLiteral("-XX:+UnlockExperimentalVMOptions") << QStringLiteral("-XX:+UseZGC");
            if (spec.javaMajor == 21 || spec.javaMajor == 22) jvm << QStringLiteral("-XX:+ZGenerational");
        } else if (isG1 || spec.javaMajor < 15) {
            jvm << QStringLiteral("-XX:+UseG1GC");
            if (spec.javaMajor >= 9) {
                // G1NewSizePercent/G1ReservePercent 属实验性 VM 选项，解锁参数必须先于它们出现
                jvm << QStringLiteral("-XX:+UnlockExperimentalVMOptions")
                    << QStringLiteral("-XX:G1NewSizePercent=20") << QStringLiteral("-XX:G1ReservePercent=20")
                    << QStringLiteral("-XX:G1HeapRegionSize=32M") << QStringLiteral("-XX:MaxGCPauseMillis=50");
            } else if (spec.javaMajor <= 7) {
                jvm << QStringLiteral("-XX:MaxPermSize=512m");
            }
        }
        if (spec.javaMajor >= 24) jvm << QStringLiteral("-XX:+UnlockExperimentalVMOptions")
                                      << QStringLiteral("-XX:+UseCompactObjectHeaders");
    }

    // Log4Shell 安全防御参数
    jvm << QStringLiteral("-Dlog4j2.formatMsgNoLookups=true");

    if (accountType == QLatin1String("external")) {
        const QString authlib = spec.account.value(QStringLiteral("authlibPath")).toString();
        const QString server = spec.account.value(QStringLiteral("server")).toString();
        if (!QFileInfo::exists(authlib)) {
            out.error = QStringLiteral("外置登录需要有效的 authlib-injector.jar，请在账号设置中配置");
            return out;
        }
        jvm << QStringLiteral("-javaagent:") + authlib + QLatin1Char('=') + server;
    }

    jvm << customJvm; // 自定义参数在后，覆盖同名 -D / -Xmx 等

    std::vector<std::string> jvmStd, jvmDedup;
    for (const auto& a : jvm) jvmStd.push_back(a.toStdString());
    jvmDedup = itsl3::JavaRequirement::deduplicateArgs(jvmStd, true);
    QStringList finalJvm;
    for (const auto& a : jvmDedup) finalJvm << QString::fromStdString(a);

    // 同时合并 -XX:+X / -XX:-X 布尔开关互斥（后出现的优先）
    QStringList cleanedJvm;
    QHash<QString, int> booleanFlagPos;
    for (const QString& a : finalJvm) {
        static const QRegularExpression boolRe(QStringLiteral("^-XX:([+-])(.+)$"));
        const auto m = boolRe.match(a);
        if (m.hasMatch()) {
            const QString name = m.captured(2);
            if (booleanFlagPos.contains(name)) cleanedJvm[booleanFlagPos.value(name)] = a;
            else { booleanFlagPos[name] = cleanedJvm.size(); cleanedJvm << a; }
            continue;
        }
        cleanedJvm << a;
    }

    QStringList gameArgs;
    if (argumentsObj.contains(QStringLiteral("game"))) {
        for (const auto& value : argumentValues(argumentsObj.value(QStringLiteral("game")).toArray(), features)) {
            gameArgs << expand(value);
        }
    } else {
        // 先按空格切原始模板再替换变量，避免路径含空格把参数拆碎
        const QString legacy = json.value(QStringLiteral("minecraftArguments")).toString();
        const auto rawTokens = legacy.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const auto& token : rawTokens) gameArgs << expand(token);
    }

    const QString languageCode = defaultLanguageCode(json);
    bool hasLang = gameArgs.contains(QStringLiteral("--lang")) || listContainsFlag(spec.customGameArgs, QStringLiteral("--lang"));
    if (!hasLang) {
        gameArgs << QStringLiteral("--lang") << languageCode;
    }

    // 自动进服 / Quick Play
    QString server = spec.serverAddress.trimmed();
    if (!server.isEmpty()) {
        static const QRegularExpression httpPrefix(QStringLiteral("^[a-zA-Z]+://"));
        server.remove(httpPrefix);
        QString host = server, port = QStringLiteral("25565");
        if (server.startsWith(QLatin1Char('['))) {
            const int close = server.indexOf(QLatin1Char(']'));
            if (close > 0) {
                host = server.mid(1, close - 1);
                if (close + 1 < server.size() && server[close + 1] == QLatin1Char(':'))
                    port = server.mid(close + 2);
            }
        } else {
            const int colon = server.lastIndexOf(QLatin1Char(':'));
            if (colon > 0 && server.indexOf(QLatin1Char(':')) == colon) {
                host = server.left(colon);
                port = server.mid(colon + 1);
            }
        }
        if (itsl3::JavaRequirement::compareVersion(spec.gameVersion.toStdString(), "1.20.2") >= 0) {
            gameArgs << QStringLiteral("--quickPlayMultiplayer") << server;
        } else {
            gameArgs << QStringLiteral("--server") << host << QStringLiteral("--port") << port;
        }
    }

    const auto customGameRaw = itsl3::JavaRequirement::splitCommandLine(spec.customGameArgs.toStdString());
    for (const auto& t : customGameRaw) gameArgs << expand(QString::fromStdString(t));

    std::vector<std::string> gameStd;
    for (const auto& a : gameArgs) gameStd.push_back(a.toStdString());
    QStringList finalGame;
    for (const auto& a : itsl3::JavaRequirement::deduplicateArgs(gameStd, false)) finalGame << QString::fromStdString(a);

    out.program = spec.javaPath.isEmpty() ? QStringLiteral("java") : spec.javaPath;
    out.arguments = finalJvm;
    out.arguments << mainClass;
    out.arguments << finalGame;
    out.ok = true;
    return out;
}

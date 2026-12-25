#include "GameLauncher.h"
#include "AppPaths.h"
#include "LaunchRules.h"
#include "VersionJson.h"
#include "launch/LaunchHookRegistry.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QSaveFile>

namespace {
// 1.20.1 等客户端不识别 --lang 启动参数，需通过 options.txt 的 lang 项设置默认语言；
// 1.11（16w32a）起语言代码是小写 zh_cn，更早版本使用大写 zh_CN。
QString defaultLanguageCode(const QJsonObject& json) {
    const QString releaseTime = json.value("releaseTime").toString();
    if (!releaseTime.isEmpty() && releaseTime < "2016-11-11") return QStringLiteral("zh_CN");
    return QStringLiteral("zh_cn");
}

// 仅在实例 options.txt 未指定 lang 时补上简体中文，尊重玩家之后在游戏内改过的语言
void ensureDefaultLanguage(const QString& instanceDir, const QString& code) {
    const QString path = instanceDir + "/options.txt";
    QFile file(path);
    QString content;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly)) return;
        content = QString::fromUtf8(file.readAll());
        file.close();
        static const QRegularExpression langLine(QStringLiteral("(?m)^lang:.*$"));
        if (langLine.match(content).hasMatch()) return;
        if (!content.isEmpty() && !content.endsWith('\n')) content += '\n';
    }
    content += "lang:" + code + "\n";
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(content.toUtf8());
    out.commit();
}
}

GameLauncher::GameLauncher(QObject* parent) : QObject(parent) {}

QStringList GameLauncher::argumentValues(const QJsonArray& arguments, const QHash<QString, bool>& features) {
    QStringList result;
    for (const auto& value : arguments) {
        if (value.isString()) {
            result << value.toString();
            continue;
        }
        const auto object = value.toObject();
        if (!LaunchRules::allow(object.value("rules").toArray(), features)) continue;
        const auto item = object.value("value");
        if (item.isString()) result << item.toString();
        else if (item.isArray()) {
            for (const auto& entry : item.toArray()) result << entry.toString();
        }
    }
    return result;
}

bool GameLauncher::launch(const QString& versionId, const QJsonObject& account,
                          const QString& javaPath, int memoryMb, int width, int height) {
    const auto fail = [this](const QString& message) {
        emit startFailed(message);
        return false;
    };
    if (account.isEmpty()) return fail("请先创建并选择一个账号");
    if (versionId.isEmpty()) return fail("请先选择已安装的实例");
    // 加载器版本（Fabric / Quilt 等）含 inheritsFrom，先合并父版本得到完整版本描述
    QString resolveError;
    const auto json = VersionJson::resolve(AppPaths::versionsDir(), versionId, &resolveError);
    if (json.isEmpty()) return fail(resolveError.isEmpty() ? "版本 JSON 不存在，请重新安装实例" : resolveError);
    const QString mainClass = json.value("mainClass").toString();
    if (mainClass.isEmpty()) return fail("版本 JSON 缺少 mainClass");
    const QString jarId = VersionJson::clientJarId(json, versionId);

    const QString versionDir = AppPaths::versionsDir() + "/" + jarId;
    // 外部引用实例（导入时选择"直接使用原目录"）在原目录运行游戏
    QString instanceDir = AppPaths::instancesDir() + "/" + versionId;
    {
        const QSettings ini(AppPaths::instanceConfigPath(versionId), QSettings::IniFormat);
        const QString externalRun = ini.value("external/runDir").toString();
        if (!externalRun.isEmpty() && QDir(externalRun).exists()) instanceDir = externalRun;
    }
    const QString nativesDir = versionDir + "/natives";
    for (const auto& dir : {instanceDir, instanceDir + "/mods", instanceDir + "/config",
                            instanceDir + "/saves", instanceDir + "/resourcepacks", instanceDir + "/shaderpacks", nativesDir}) {
        QDir().mkpath(dir);
    }
    const QString languageCode = defaultLanguageCode(json);
    ensureDefaultLanguage(instanceDir, languageCode);

    // 我们始终传入窗口宽高，对应官方的 has_custom_resolution 特性
    const QHash<QString, bool> features{{"has_custom_resolution", true}};
    QStringList classPath;
    for (const auto& value : json.value("libraries").toArray()) {
        const auto library = value.toObject();
        if (!LaunchRules::libraryAllowed(library, features)) continue;
        QString path = library.value("downloads").toObject().value("artifact").toObject().value("path").toString();
        if (path.isEmpty()) path = VersionJson::mavenPath(library.value("name").toString());
        if (!path.isEmpty()) classPath << AppPaths::librariesDir() + "/" + path;
    }
    const QString mainJar = versionDir + "/" + jarId + ".jar";
    if (QFile::exists(mainJar)) classPath << mainJar;
#ifdef Q_OS_WIN
    const QString separator = ";";
#else
    const QString separator = ":";
#endif

    const QString logPath = AppPaths::logsDir() + "/" + versionId + "-"
        + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss") + ".log";
    const QString playerName = account.value("name").toString();
    const QString uuid = account.value("uuid").toString();
    const QString token = account.value("token").toString("0");
    const QString accountType = account.value("type").toString("offline");
    const QString userType = accountType == "microsoft" ? "msa" : (accountType == "external" ? "mojang" : "offline");
    const QString assetIndex = json.value("assetIndex").toObject().value("id").toString(json.value("assets").toString());

    QHash<QString, QString> variables{
        {"auth_player_name", playerName}, {"auth_session", token}, {"auth_uuid", uuid},
        {"auth_access_token", token}, {"user_type", userType}, {"user_properties", "{}"},
        {"version_name", versionId}, {"game_directory", instanceDir},
        {"assets_root", AppPaths::assetsDir()}, {"game_assets", AppPaths::assetsDir() + "/virtual/legacy"},
        {"assets_index_name", assetIndex}, {"version_type", json.value("type").toString("release")},
        {"resolution_width", QString::number(width)}, {"resolution_height", QString::number(height)},
        {"natives_directory", nativesDir}, {"launcher_name", "itsl3"}, {"launcher_version", "0.2.0"},
        {"library_directory", AppPaths::librariesDir()}, {"classpath_separator", separator},
        {"classpath", classPath.join(separator)}
    };
    const auto expand = [&variables](QString value) {
        for (auto it = variables.begin(); it != variables.end(); ++it) value.replace("${" + it.key() + "}", it.value());
        return value;
    };

    QStringList arguments{"-Xms" + QString::number(qBound(256, memoryMb / 4, 1024)) + "m",
                          "-Xmx" + QString::number(qMax(512, memoryMb)) + "m"};
    const auto argumentsObject = json.value("arguments").toObject();
    if (argumentsObject.contains("jvm")) {
        for (auto value : argumentValues(argumentsObject.value("jvm").toArray(), features)) arguments << expand(value);
    } else {
        arguments << "-Djava.library.path=" + nativesDir << "-cp" << classPath.join(separator);
    }
    if (account.value("type").toString() == "external") {
        const QString authlib = account.value("authlibPath").toString();
        const QString server = account.value("server").toString();
        if (!QFile::exists(authlib)) return fail("外置登录需要有效的 authlib-injector.jar，请在账号设置中配置");
        arguments.prepend("-javaagent:" + authlib + "=" + server);
    }
    arguments << mainClass;
    if (argumentsObject.contains("game")) {
        bool hasLang = false;
        for (auto value : argumentValues(argumentsObject.value("game").toArray(), features)) {
            const auto expanded = expand(value);
            if (expanded == "--lang") hasLang = true;
            arguments << expanded;
        }
        // 尚未识别 --lang 的版本会忽略该参数，实际默认语言由上面的 options.txt lang 项保证
        if (!hasLang) arguments << "--lang" << languageCode;
    } else {
        const auto legacy = json.value("minecraftArguments").toString().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (auto value : legacy) arguments << expand(value);
    }

    QHash<QString, QString> hookEnv;
    if (m_hooks) {
        LaunchHookContext hookContext;
        hookContext.versionId = versionId;
        hookContext.gameVersion = json.value("inheritsFrom").toString(json.value("id").toString(versionId));
        hookContext.instanceDir = instanceDir;
        hookContext.javaPath = javaPath;
        hookContext.account = account;
        QString hookError;
        if (!m_hooks->applyToArguments(arguments, mainClass, hookContext, hookError, hookEnv)) {
            return fail(hookError);
        }
    }

    auto* process = new QProcess(this);
    process->setWorkingDirectory(instanceDir);
    if (!hookEnv.isEmpty()) {
        auto env = QProcessEnvironment::systemEnvironment();
        for (auto it = hookEnv.constBegin(); it != hookEnv.constEnd(); ++it) env.insert(it.key(), it.value());
        process->setProcessEnvironment(env);
    }
    process->setStandardOutputFile(logPath);
    process->setStandardErrorFile(logPath, QIODevice::Append);
    const QString program = javaPath.isEmpty() ? "java" : javaPath;
    process->setProgram(program);
    process->setArguments(arguments);
    qint64 pid = 0;
    if (!process->startDetached(&pid)) {
        process->deleteLater();
        return fail("Java 启动失败，请检查 Java 路径与版本；也可查看日志：" + logPath);
    }
    process->deleteLater();
    emit gameStarted(versionId, logPath);
    return true;
}

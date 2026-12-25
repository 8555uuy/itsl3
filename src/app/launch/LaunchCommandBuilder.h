#pragma once
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

struct LaunchBuildSpec {
    QJsonObject resolvedJson;
    QString versionId;        // 实例 ID
    QString gameVersion;      // 原版游戏版本（1.20.1 等）
    QString jarId;            // 客户端 jar 版本目录名
    QString instanceDir;      // 游戏运行目录（gameDir）
    QString nativesDir;       // 本实例独立 natives 目录
    QString versionsDir;
    QString librariesDir;
    QString assetsDir;
    QString appVersion;       // 启动器版本号
    QJsonObject account;      // name / uuid / token / type / authlibPath / server
    QString javaPath;
    int javaMajor = 17;
    int memoryMb = 4096;
    int width = 854;
    int height = 480;
    QString customJvmArgs;
    QString customGameArgs;
    QString serverAddress;    // 非空时启动自动进服（1.20.2+ QuickPlay，老版本 --server/--port）
    QString gcMode = QStringLiteral("auto"); // auto / g1 / zgc / none
    QString offlineSkinPng;   // 离线皮肤 PNG 路径（可选）
    bool offlineSkinSlim = false;
};

struct LaunchCommandResult {
    bool ok = false;
    QString error;
    QString program;
    QStringList arguments; // 完整参数（JVM + mainClass + 游戏参数）
    QString mainClass;
    QString workingDirectory;
    QStringList classPath;
};

// 纯 QtCore 参数拼装：真实启动、导出 .bat/.sh 与命令预览共用同一份结果
class LaunchCommandBuilder {
public:
    static LaunchCommandResult build(const LaunchBuildSpec& spec);
    static QString defaultLanguageCode(const QJsonObject& json);
    static bool ensureDefaultLanguage(const QString& instanceDir, const QString& code);

    // 构建离线自定义皮肤覆盖资源包并写入 options.txt 的 resourcePacks
    static bool applyOfflineSkinPack(const QString& instanceDir, const QString& skinPng, bool slim,
                                     int packFormat, QString* error = nullptr);

    // 生成旧版本 virtual 资源映射（或 map_to_resources 目录），返回 game_assets 路径
    static QString ensureVirtualAssets(const QString& assetsDir, const QJsonObject& json, const QString& instanceDir);

    static int resourcePackFormat(const QJsonObject& json);
};

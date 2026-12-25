#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace itsl3 {

struct PluginManifest {
    QString id;
    QString name;
    QString version;
    QString author;
    QString description;
    QString subtitle;
    QString icon = QStringLiteral("plug");
    // entry 与 main 至少存在一个：entry 为空表示纯后台 JS 插件（不进侧边栏），main 为可选 main.js
    QString entry = QStringLiteral("Main.qml");
    QString main;
    QJsonObject configSchema; // 规范化后的 {"fields": [...]}，空表示无自动配置表单
    QString minAppVersion;
    QStringList permissions;
    QStringList inject; // 声明式依赖的服务名列表（对应 Cordis inject，就绪后才执行 apply）
};

/// QML 插件包（.itslpack，标准 zip）的清单解析与安装前安全校验。
/// 不执行包内任何代码，可在安装确认弹窗前同步调用。
namespace PluginPackage {

constexpr qint64 kMaxPackageUncompressedBytes = 128LL * 1024 * 1024;
constexpr int kMaxPackageEntries = 2000;

QStringList knownPermissions();
QVariantList permissionCatalog();
QString permissionTitle(const QString& permission);
QString permissionRiskLevel(const QString& permission); // normal / sensitive / high

bool isValidPluginId(const QString& id);
bool isSafeRelativePath(const QString& relativePath);

struct InspectResult {
    bool ok = false;
    QString error;
    QString packagePath;
    QString sha256;
    qint64 size = 0;
    QString rootPrefix; // zip 内根前缀："" 或 "<dir>/"
    PluginManifest manifest;

    QVariantMap toVariantMap() const;
};

/// 校验 zip 条目安全性（拒绝 .. / 绝对路径 / 盘符 / 符号链接 / 超限包），
/// 读取 plugin.json 并校验字段与最低宿主版本。
InspectResult inspectPackage(const QString& zipPath, const QString& appVersion);

/// 解析已解压目录中的 plugin.json（用于启动时重新加载已安装插件）。
bool loadInstalledManifest(const QString& pluginDir, PluginManifest* out, QString* error);

/// 将插件声明的权限与用户批准的权限取交集（只返回合法已知权限）。
QStringList intersectPermissions(const QStringList& requested, const QStringList& approved);

/// 规范化 configSchema（支持 {"fields":[...]}），限制字段数与类型；非法时返回空对象并填 error。
/// 支持字段类型：bool / int / string / text（多行文本）/ choice（需 options）。
QJsonObject normalizeConfigSchema(const QJsonObject& raw, QString* error = nullptr);

/// 按 schema 校验单个字段值并输出规范化后的 QVariant（int 取整并钳制区间，choice 校验候选值）。
/// 未在 schema 中声明的 key 视为自由存储项，允许 bool / int / double / string 标量。
bool validateConfigValue(const QJsonObject& schema, const QString& key,
                         const QVariant& value, QVariant* normalized);

/// 返回 schema 所有字段的默认值 map。
QVariantMap defaultConfigValues(const QJsonObject& schema);
bool isSecretConfigField(const QJsonObject& schema, const QString& key);

} // namespace PluginPackage
} // namespace itsl3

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
    QString entry = QStringLiteral("Main.qml");
    QString minAppVersion;
    QStringList permissions;
};

/// QML 插件包（.itslpack，标准 zip）的清单解析与安装前安全校验。
/// 不执行包内任何代码，可在安装确认弹窗前同步调用。
namespace PluginPackage {

constexpr qint64 kMaxPackageUncompressedBytes = 128LL * 1024 * 1024;
constexpr int kMaxPackageEntries = 2000;

QStringList knownPermissions();
QVariantList permissionCatalog();
QString permissionTitle(const QString& permission);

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

} // namespace PluginPackage
} // namespace itsl3

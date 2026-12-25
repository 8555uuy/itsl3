#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class PluginContext;

/// ctx.fs：沙箱化文件与 ZIP/JAR 读写。
/// 可读根目录：插件私有 data 目录 + （拥有 instances.read 权限时的）各实例运行目录。
/// 可写根目录：插件私有 data 目录 + （拥有 files.instanceWrite 权限时的）各实例运行目录。
/// 路径解析做前缀边界与符号链接真实路径双重校验，拒绝越界与 ".."。
class PluginFileScope : public QObject {
    Q_OBJECT
public:
    explicit PluginFileScope(PluginContext* ctx, QObject* parent = nullptr);

    Q_INVOKABLE QVariantMap instanceDir(const QString& instanceId);
    Q_INVOKABLE QString pluginDataDir() const;
    Q_INVOKABLE QVariantMap javaPathFor(const QString& gameVersion);

    Q_INVOKABLE QVariantMap readText(const QString& path);
    Q_INVOKABLE QVariantMap writeText(const QString& path, const QString& content);
    Q_INVOKABLE QVariantMap listDir(const QString& path, const QString& nameFilter = QString());
    Q_INVOKABLE bool fileExists(const QString& path);

    // 二进制与目录级高自由度接口（目标路径均经 resolveReadable/WritablePath 校验；files.fullAccess 授权后可访问全盘）
    Q_INVOKABLE QVariantMap readBase64(const QString& path);
    Q_INVOKABLE QVariantMap writeBase64(const QString& path, const QString& base64);
    Q_INVOKABLE QVariantMap makeDir(const QString& path);
    Q_INVOKABLE QVariantMap remove(const QString& path, bool recursive = false);
    Q_INVOKABLE QVariantMap copy(const QString& from, const QString& to);
    Q_INVOKABLE QVariantMap move(const QString& from, const QString& to);
    Q_INVOKABLE QVariantMap stat(const QString& path);

    Q_INVOKABLE QVariantMap zipEntries(const QString& zipPath);
    Q_INVOKABLE QVariantMap readZipEntry(const QString& zipPath, const QString& entryName);
    Q_INVOKABLE QVariantMap writeZip(const QString& zipPath, const QVariantMap& entriesMap);

private:
    PluginContext* m_context;
};

#pragma once
#include <QJsonObject>
#include <QString>

/// 版本 JSON 的读取与 inheritsFrom 合并。
/// 加载器版本（Fabric / Quilt / Forge 等）的 JSON 只描述自己新增的库与参数，
/// 其余字段继承自父版本；启动与校验前先合并成一份完整 JSON。
class VersionJson {
public:
    /// 读取版本 JSON；若含 inheritsFrom，则递归读取父版本并合并（子版本优先）。
    static QJsonObject resolve(const QString& versionsRoot, const QString& id, QString* error = nullptr);

    /// 合并父版本与子版本：子版本覆盖主类、参数模板、资源索引等；
    /// libraries 与 arguments.game/jvm 采用追加合并，并按库名去重（子版本优先）。
    static QJsonObject merge(const QJsonObject& parent, const QJsonObject& child);

    /// Maven 坐标（group:artifact:version[:classifier][@ext]）转库相对路径。
    /// Fabric / Quilt 的库只有 name + url，没有 downloads.artifact.path。
    static QString mavenPath(const QString& name);

    /// 实际包含客户端 jar 的版本号：加载器版本通过 "jar" 字段指向父版本；
    /// Forge / NeoForge 1.17+ 不再回退父版本（其 jar 可以不存在，启动时会被跳过）。
    static QString clientJarId(const QJsonObject& resolved, const QString& id);
};

#pragma once
#include <QString>

/// 实例目录级操作：重命名 / 复制 / 删除。
/// 约定目录布局：<root>/versions/<id>/<id>.json|jar 与 <root>/instances/<id>/（版本隔离目录）。
class InstanceFiles {
public:
    /// 校验实例 ID 是否可作为目录名：非空、不超过 64 字符、不含路径分隔符与 Windows 保留字符。
    static bool validateId(const QString& id, QString* error = nullptr);

    /// 重命名：同步重命名版本目录、实例目录、JSON 内的 id / jar 与文件名，
    /// 并更新其它版本 JSON 中指向该 ID 的 inheritsFrom / jar。失败时尽量回滚。
    static bool renameInstance(const QString& root, const QString& oldId, const QString& newId,
                               QString* error = nullptr);

    /// 复制：生成不冲突的新 ID（<id>-copy、<id>-copy2…），复制版本目录与实例目录，
    /// 更新副本 JSON 的 id / jar / 文件名；副本清除自定义显示名与收藏标记。
    static bool copyInstance(const QString& root, const QString& oldId, QString* newId,
                             QString* error = nullptr);

    /// 删除：删除 versions/<id> 与 instances/<id>（含存档、Mod、配置）。
    static bool removeInstance(const QString& root, const QString& id, QString* error = nullptr);
};

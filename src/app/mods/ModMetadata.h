#pragma once
#include <QVariantMap>

namespace modmeta {

struct ModMeta {
    QString id;
    QString name;
    QString version;
    QString description;
    QString iconEntry;
    QString loader; // fabric / quilt / forge / neoforge / legacy
};

// 解析本地 Mod jar 元数据（线程安全，内部使用独立临时目录）
ModMeta parseJar(const QString& jarPath);
QVariantMap parseToMap(const QString& jarPath);
QVariantList instanceModsList(const QString& runDir, const QVariantMap& updatesByFile, const QString& iconCacheDir);

} // namespace modmeta

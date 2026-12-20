#pragma once
#include <QByteArray>
#include <QString>

struct JavaCatalogAsset {
    QString url;
    QString sha256;
    QString name;
    QString version;
    qint64 size = 0;
};

/// 解析 Adoptium（Eclipse Temurin）最新 JRE 发行信息。
class JavaCatalog {
public:
    static QString currentOs();
    static QString currentArch();
    static QString adoptiumUrl(int feature, const QString& os, const QString& arch);
    static bool parseAdoptium(const QByteArray& json, JavaCatalogAsset* asset, QString* error = nullptr);
};

#include "JavaCatalog.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSysInfo>

QString JavaCatalog::currentOs() {
#if defined(Q_OS_WIN)
    return "windows";
#elif defined(Q_OS_MACOS)
    return "mac";
#else
    return "linux";
#endif
}

QString JavaCatalog::currentArch() {
    const QString arch = QSysInfo::currentCpuArchitecture().toLower();
    if (arch == "arm64" || arch == "aarch64" || arch == "arm") return "aarch64";
    if (arch == "x86" || arch == "i386" || arch == "i686") return "x32";
    return "x64";
}

QString JavaCatalog::adoptiumUrl(int feature, const QString& os, const QString& arch) {
    return QString("https://api.adoptium.net/v3/assets/latest/%1/hotspot?architecture=%2&image_type=jre&os=%3&vendor=eclipse")
        .arg(feature).arg(arch, os);
}

bool JavaCatalog::parseAdoptium(const QByteArray& json, JavaCatalogAsset* asset, QString* error) {
    const auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };
    if (!asset) return fail("内部错误：缺少输出对象");
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) return fail("Java 运行时信息服务返回了无法解析的数据");
    const auto list = document.isArray() ? document.array() : QJsonArray{};
    if (list.isEmpty()) return fail("没有找到可用的 Java 运行时（可能暂不支持当前系统架构）");
    for (const auto& value : list) {
        const auto binary = value.toObject().value("binary").toObject();
        const auto package = binary.value("package").toObject();
        const QString link = package.value("link").toString().trimmed();
        if (link.isEmpty()) continue;
        JavaCatalogAsset found;
        found.url = link;
        found.sha256 = package.value("checksum").toString().trimmed().toLower();
        found.name = package.value("name").toString().trimmed();
        if (found.name.isEmpty()) found.name = QFileInfo(link).fileName();
        found.size = package.value("size").toVariant().toLongLong();
        const auto version = value.toObject().value("version").toObject();
        found.version = version.value("semver").toString();
        if (found.version.isEmpty()) found.version = value.toObject().value("release_name").toString();
        *asset = found;
        return true;
    }
    return fail("Java 运行时信息中缺少下载地址");
}

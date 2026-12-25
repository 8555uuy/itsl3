#include "PluginFileScope.h"

#include "PluginContext.h"
#include "itsl3/ZipArchive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QDateTime>

namespace {

constexpr qint64 kMaxTextBytes = 16 * 1024 * 1024;

QVariantMap okMap() { return {{QStringLiteral("ok"), true}}; }

QVariantMap errMap(const QString& message) {
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), message.left(400)}};
}

} // namespace

PluginFileScope::PluginFileScope(PluginContext* ctx, QObject* parent)
    : QObject(parent), m_context(ctx) {}

QVariantMap PluginFileScope::instanceDir(const QString& instanceId) {
    if (!m_context->hasPermission(QStringLiteral("instances.read"))) {
        m_context->reportPermissionDenied(QStringLiteral("instances.read"));
        return errMap(QStringLiteral("缺少 instances.read 权限"));
    }
    const QString dir = m_context->instanceRunDirFor(instanceId);
    if (dir.isEmpty()) return errMap(QStringLiteral("未找到实例或其运行目录：") + instanceId);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), dir}};
}

QString PluginFileScope::pluginDataDir() const {
    return m_context->pluginDataDir();
}

QVariantMap PluginFileScope::javaPathFor(const QString& gameVersion) {
    const QString java = m_context->javaPathForGameVersion(gameVersion);
    if (java.isEmpty()) return errMap(QStringLiteral("未找到匹配的 Java 运行时，请先在设置中配置 Java"));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), java}};
}

QVariantMap PluginFileScope::readText(const QString& path) {
    QString err;
    const QString abs = m_context->resolveReadablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    QFile f(abs);
    if (!f.open(QIODevice::ReadOnly)) return errMap(QStringLiteral("无法读取文件：") + f.errorString());
    if (f.size() > kMaxTextBytes) return errMap(QStringLiteral("文件过大（超过 16 MiB）"));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("text"), QString::fromUtf8(f.readAll())}};
}

QVariantMap PluginFileScope::writeText(const QString& path, const QString& content) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString abs = m_context->resolveWritablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    if (content.toUtf8().size() > kMaxTextBytes) return errMap(QStringLiteral("写入内容超过 16 MiB 限制"));
    QDir().mkpath(QFileInfo(abs).absolutePath());
    QSaveFile f(abs);
    if (!f.open(QIODevice::WriteOnly)) return errMap(QStringLiteral("无法写入文件：") + f.errorString());
    f.write(content.toUtf8());
    if (!f.commit()) return errMap(QStringLiteral("保存文件失败：") + f.errorString());
    return okMap();
}

QVariantMap PluginFileScope::listDir(const QString& path, const QString& nameFilter) {
    QString err;
    const QString abs = m_context->resolveReadablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    QDir dir(abs);
    if (!dir.exists()) return errMap(QStringLiteral("目录不存在：") + abs);
    const QStringList filters = nameFilter.trimmed().isEmpty() ? QStringList() : QStringList{nameFilter.trimmed()};
    QVariantList files;
    for (const QFileInfo& fi : dir.entryInfoList(filters, QDir::Files, QDir::Name)) {
        files.append(QVariantMap{
            {QStringLiteral("name"), fi.fileName()},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("size"), static_cast<double>(fi.size())},
        });
        if (files.size() >= 20000) break;
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), abs}, {QStringLiteral("files"), files}};
}

bool PluginFileScope::fileExists(const QString& path) {
    const QString abs = m_context->resolveReadablePath(path, nullptr);
    return !abs.isEmpty() && QFileInfo::exists(abs);
}

QVariantMap PluginFileScope::zipEntries(const QString& zipPath) {
    QString err;
    const QString abs = m_context->resolveReadablePath(zipPath, &err);
    if (abs.isEmpty()) return errMap(err);
    std::string zerr;
    const auto entries = itsl3::ZipArchive::entries(abs.toStdString(), &zerr);
    if (entries.empty() && !zerr.empty()) return errMap(QString::fromStdString(zerr));

    QVariantList list;
    for (const std::string& name : entries) {
        if (!name.empty() && name.back() == '/') continue;
        list.append(QString::fromStdString(name));
        if (list.size() >= 50000) break;
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("entries"), list}};
}

QVariantMap PluginFileScope::readZipEntry(const QString& zipPath, const QString& entryName) {
    QString err;
    const QString abs = m_context->resolveReadablePath(zipPath, &err);
    if (abs.isEmpty()) return errMap(err);
    std::string out, zerr;
    if (!itsl3::ZipArchive::readEntry(abs.toStdString(), entryName.toStdString(), &out, kMaxTextBytes, &zerr))
        return errMap(QString::fromStdString(zerr));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("text"), QString::fromUtf8(out.data(), static_cast<int>(out.size()))}};
}

QVariantMap PluginFileScope::writeZip(const QString& zipPath, const QVariantMap& entriesMap) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString abs = m_context->resolveWritablePath(zipPath, &err);
    if (abs.isEmpty()) return errMap(err);
    if (entriesMap.size() > 10000) return errMap(QStringLiteral("ZIP 条目数超过 10000 上限"));

    std::vector<std::pair<std::string, std::string>> files;
    files.reserve(static_cast<size_t>(entriesMap.size()));
    qint64 totalBytes = 0;
    for (auto it = entriesMap.constBegin(); it != entriesMap.constEnd(); ++it) {
        const QByteArray content = it.value().toString().toUtf8();
        totalBytes += content.size();
        if (totalBytes > 256 * 1024 * 1024) return errMap(QStringLiteral("ZIP 未压缩总内容超过 256 MiB 上限"));
        files.emplace_back(it.key().toStdString(), content.toStdString());
    }
    QDir().mkpath(QFileInfo(abs).absolutePath());
    std::string zerr;
    if (!itsl3::ZipArchive::writeFiles(abs.toStdString(), files, &zerr))
        return errMap(QString::fromStdString(zerr));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), abs}};
}

QVariantMap PluginFileScope::readBase64(const QString& path) {
    QString err;
    const QString abs = m_context->resolveReadablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    QFile f(abs);
    if (!f.open(QIODevice::ReadOnly)) return errMap(QStringLiteral("无法读取文件：") + f.errorString());
    if (f.size() > 32 * 1024 * 1024) return errMap(QStringLiteral("二进制文件超过 32 MiB 上限"));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("base64"), QString::fromLatin1(f.readAll().toBase64())}};
}

QVariantMap PluginFileScope::writeBase64(const QString& path, const QString& base64) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString abs = m_context->resolveWritablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    const QByteArray data = QByteArray::fromBase64(base64.toLatin1());
    if (data.size() > 32 * 1024 * 1024) return errMap(QStringLiteral("二进制内容超过 32 MiB 上限"));
    QDir().mkpath(QFileInfo(abs).absolutePath());
    QSaveFile f(abs);
    if (!f.open(QIODevice::WriteOnly)) return errMap(QStringLiteral("无法写入文件：") + f.errorString());
    if (f.write(data) != data.size() || !f.commit())
        return errMap(QStringLiteral("保存二进制文件失败"));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("size"), static_cast<double>(data.size())}};
}

QVariantMap PluginFileScope::makeDir(const QString& path) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString abs = m_context->resolveWritablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    if (!QDir().mkpath(abs)) return errMap(QStringLiteral("创建目录失败：") + abs);
    return okMap();
}

QVariantMap PluginFileScope::remove(const QString& path, bool recursive) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString abs = m_context->resolveWritablePath(path, &err);
    if (abs.isEmpty()) return errMap(err);
    const QString clean = QDir::cleanPath(abs);
    // 永不删除文件系统根目录或磁盘根盘符
    if (clean == QLatin1String("/") || QDir::cleanPath(QDir::rootPath()) == clean
        || (clean.size() == 3 && clean.at(1) == QLatin1Char(':') && clean.at(2) == QLatin1Char('/')))
        return errMap(QStringLiteral("禁止删除文件系统根目录"));
    if (!QFileInfo::exists(clean)) return okMap(); // 幂等
    const bool ok = QFileInfo(clean).isDir() && !QFileInfo(clean).isSymLink()
        ? (recursive ? QDir(clean).removeRecursively() : (QDir().rmdir(clean)))
        : QFile::remove(clean);
    return ok ? okMap() : errMap(QStringLiteral("删除失败（目录非空或文件被占用）：") + clean);
}

namespace {

bool copyPathRecursively(const QString& src, const QString& dst, int* budget) {
    if (--(*budget) < 0) return false;
    const QFileInfo s(src);
    if (s.isDir() && !s.isSymLink()) {
        if (!QDir().mkpath(dst)) return false;
        for (const QFileInfo& child : QDir(src).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (!copyPathRecursively(child.absoluteFilePath(), QDir(dst).absoluteFilePath(child.fileName()), budget))
                return false;
        }
        return true;
    }
    QDir().mkpath(QFileInfo(dst).absolutePath());
    if (QFile::exists(dst) && !QFile::remove(dst)) return false;
    return QFile::copy(src, dst);
}

} // namespace

QVariantMap PluginFileScope::copy(const QString& from, const QString& to) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString src = m_context->resolveReadablePath(from, &err);
    if (src.isEmpty()) return errMap(err);
    const QString dst = m_context->resolveWritablePath(to, &err);
    if (dst.isEmpty()) return errMap(err);
    if (!QFileInfo::exists(src)) return errMap(QStringLiteral("源路径不存在"));
    int budget = 50000;
    return copyPathRecursively(src, dst, &budget) ? okMap() : errMap(QStringLiteral("复制失败"));
}

QVariantMap PluginFileScope::move(const QString& from, const QString& to) {
    if (m_context->isDisposed()) return errMap(QStringLiteral("插件已停止"));
    QString err;
    const QString src = m_context->resolveWritablePath(from, &err);
    if (src.isEmpty()) return errMap(err);
    const QString dst = m_context->resolveWritablePath(to, &err);
    if (dst.isEmpty()) return errMap(err);
    if (!QFileInfo::exists(src)) return errMap(QStringLiteral("源路径不存在"));
    if (QDir::cleanPath(src) == QDir::cleanPath(dst)) return okMap();
    QDir().mkpath(QFileInfo(dst).absolutePath());
    if (QFile::rename(src, dst)) return okMap();
    int budget = 50000;
    if (!copyPathRecursively(src, dst, &budget)) return errMap(QStringLiteral("跨设备移动失败（复制阶段出错）"));
    const bool rmOk = QFileInfo(src).isDir() ? QDir(src).removeRecursively() : QFile::remove(src);
    return rmOk ? okMap() : errMap(QStringLiteral("复制成功但清理源目录失败"));
}

QVariantMap PluginFileScope::stat(const QString& path) {
    const QString abs = m_context->resolveReadablePath(path, nullptr);
    if (abs.isEmpty()) return errMap(QStringLiteral("路径不在可读白名单内"));
    const QFileInfo fi(abs);
    if (!fi.exists()) return {{QStringLiteral("ok"), false}, {QStringLiteral("exists"), false}};
    return {
        {QStringLiteral("ok"), true}, {QStringLiteral("exists"), true},
        {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("isFile"), fi.isFile()}, {QStringLiteral("isDir"), fi.isDir()},
        {QStringLiteral("size"), static_cast<double>(fi.size())},
        {QStringLiteral("modified"), fi.lastModified().toString(Qt::ISODate)},
    };
}

#include "PluginPackage.h"

#include "itsl3/AppVersion.h"
#include "itsl3/ZipArchive.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <cstring>
#include <miniz.h>

namespace itsl3 {
namespace {

QVariantMap permissionMap(const char* id, const char* title, const char* description) {
    return {
        {QStringLiteral("id"), QString::fromLatin1(id)},
        {QStringLiteral("title"), QString::fromUtf8(title)},
        {QStringLiteral("description"), QString::fromUtf8(description)},
    };
}

bool readEntryBytes(mz_zip_archive* archive, const std::string& name, qint64 maxBytes, QByteArray* out) {
    const int index = mz_zip_reader_locate_file(archive, name.c_str(), nullptr, 0);
    if (index < 0) return false;
    mz_zip_archive_file_stat stat{};
    if (!mz_zip_reader_file_stat(archive, static_cast<mz_uint>(index), &stat)) return false;
    if (stat.m_uncomp_size > static_cast<mz_uint64>(maxBytes)) return false;
    size_t size = 0;
    void* data = mz_zip_reader_extract_to_heap(archive, static_cast<mz_uint>(index), &size, 0);
    if (!data) return false;
    *out = QByteArray(static_cast<const char*>(data), static_cast<int>(size));
    mz_free(data);
    return true;
}

bool parseManifestJson(const QJsonObject& obj, const QString& appVersion, bool checkMinVersion,
                       PluginManifest* out, QString* error) {
    auto fail = [&](const QString& msg) {
        if (error) *error = msg;
        return false;
    };
    PluginManifest m;
    m.id = obj.value(QStringLiteral("id")).toString().trimmed();
    if (!PluginPackage::isValidPluginId(m.id))
        return fail(QStringLiteral("插件 id 不合法（需 2~64 位小写字母、数字、- 或 _，且以字母或数字开头）"));

    m.name = obj.value(QStringLiteral("name")).toString().trimmed();
    if (m.name.isEmpty() || m.name.size() > 80)
        return fail(QStringLiteral("插件 name 不能为空且不能超过 80 个字符"));

    m.version = obj.value(QStringLiteral("version")).toString().trimmed();
    if (!AppVersion::isValid(m.version.toStdString()))
        return fail(QStringLiteral("插件 version 必须是有效版本号（如 1.0.0）"));

    m.author = obj.value(QStringLiteral("author")).toString().trimmed().left(80);
    m.description = obj.value(QStringLiteral("description")).toString().trimmed().left(1000);
    m.subtitle = obj.value(QStringLiteral("subtitle")).toString().trimmed().left(160);
    const QString icon = obj.value(QStringLiteral("icon")).toString().trimmed();
    if (!icon.isEmpty()) {
        static const QRegularExpression iconRe(QStringLiteral("^[a-zA-Z0-9]{1,32}$"));
        if (!iconRe.match(icon).hasMatch()) return fail(QStringLiteral("插件 icon 名称不合法"));
        m.icon = icon;
    }

    const QString entry = obj.value(QStringLiteral("entry")).toString().trimmed();
    if (!entry.isEmpty()) m.entry = entry;
    if (!m.entry.endsWith(QStringLiteral(".qml"), Qt::CaseInsensitive) || !PluginPackage::isSafeRelativePath(m.entry))
        return fail(QStringLiteral("插件 entry 必须是包内安全的 .qml 相对路径"));

    m.minAppVersion = obj.value(QStringLiteral("minAppVersion")).toString().trimmed();
    if (!m.minAppVersion.isEmpty()) {
        if (!AppVersion::isValid(m.minAppVersion.toStdString()))
            return fail(QStringLiteral("minAppVersion 版本号格式无效"));
        if (checkMinVersion && !appVersion.isEmpty()
            && AppVersion::compareCore(appVersion.toStdString(), m.minAppVersion.toStdString()) < 0) {
            return fail(QStringLiteral("插件要求启动器版本不低于 %1（当前 %2）").arg(m.minAppVersion, appVersion));
        }
    }

    const QJsonValue permsValue = obj.value(QStringLiteral("permissions"));
    if (!permsValue.isUndefined() && !permsValue.isArray())
        return fail(QStringLiteral("permissions 必须是字符串数组"));
    const QStringList known = PluginPackage::knownPermissions();
    for (const QJsonValue& v : permsValue.toArray()) {
        if (!v.isString()) return fail(QStringLiteral("permissions 中只能包含字符串"));
        const QString p = v.toString().trimmed();
        if (!known.contains(p)) return fail(QStringLiteral("未知的权限声明：%1").arg(p));
        if (!m.permissions.contains(p)) m.permissions.append(p);
    }

    *out = m;
    return true;
}

} // namespace

QStringList PluginPackage::knownPermissions() {
    return {QStringLiteral("instances.read"), QStringLiteral("game.launch"),
            QStringLiteral("account.read"), QStringLiteral("shell.openUrl"),
            QStringLiteral("game.control"), QStringLiteral("instances.open"),
            QStringLiteral("mods.read"), QStringLiteral("mods.manage"),
            QStringLiteral("accounts.manage"), QStringLiteral("launch.hook")};
}

QVariantList PluginPackage::permissionCatalog() {
    return {
        permissionMap("instances.read", "读取实例列表", "获取已安装实例的名称、游戏版本与加载器（不含账号令牌）"),
        permissionMap("game.launch", "启动游戏", "调用启动器启动指定的游戏实例"),
        permissionMap("account.read", "读取当前账号昵称", "读取当前选中账号的名称（不包含登录令牌）"),
        permissionMap("shell.openUrl", "打开外部链接", "在系统默认浏览器中打开 http / https 链接"),
        permissionMap("game.control", "查看与终止运行中的游戏", "查询实例是否正在运行并关闭指定实例的游戏进程"),
        permissionMap("instances.open", "打开实例文件夹", "在系统文件管理器中打开实例目录或其常用子目录（存档、Mod、截图等）"),
        permissionMap("mods.read", "读取实例 Mod 列表", "获取指定实例已安装 Mod 的文件名、名称、版本与启用状态"),
        permissionMap("mods.manage", "管理实例 Mod 与 Mod 文件夹", "启用/禁用指定 Mod 文件，并在文件管理器中打开实例的 Mod 目录"),
        permissionMap("accounts.manage", "读取并切换账号", "查看账号昵称/类型列表（不含令牌）并切换当前选中的启动账号"),
        permissionMap("launch.hook", "注册启动参数钩子", "在游戏启动前注入 JVM 参数、游戏参数与环境变量，或拦截本次启动"),
    };
}

QString PluginPackage::permissionTitle(const QString& permission) {
    const QVariantList catalog = permissionCatalog();
    for (const QVariant& item : catalog) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == permission)
            return map.value(QStringLiteral("title")).toString();
    }
    return permission;
}

bool PluginPackage::isValidPluginId(const QString& id) {
    static const QRegularExpression re(QStringLiteral("^[a-z0-9][a-z0-9_-]{1,63}$"));
    return re.match(id).hasMatch();
}

bool PluginPackage::isSafeRelativePath(const QString& rawPath) {
    if (rawPath.isEmpty() || rawPath.contains(QChar('\\')) || rawPath.contains(QChar('\0'))) return false;
    const QString path = rawPath;
    if (path.startsWith(QLatin1Char('/'))) return false;
    if (path.size() >= 2 && path[1] == QLatin1Char(':')) return false;
    const QStringList parts = path.split(QLatin1Char('/'));
    for (const QString& part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral("..")) return false;
    }
    return true;
}

QVariantMap PluginPackage::InspectResult::toVariantMap() const {
    QVariantList perms;
    for (const QString& p : manifest.permissions) perms.append(p);
    return {
        {QStringLiteral("ok"), ok},
        {QStringLiteral("error"), error},
        {QStringLiteral("packagePath"), packagePath},
        {QStringLiteral("sha256"), sha256},
        {QStringLiteral("size"), static_cast<double>(size)},
        {QStringLiteral("id"), manifest.id},
        {QStringLiteral("name"), manifest.name},
        {QStringLiteral("version"), manifest.version},
        {QStringLiteral("author"), manifest.author},
        {QStringLiteral("description"), manifest.description},
        {QStringLiteral("subtitle"), manifest.subtitle},
        {QStringLiteral("icon"), manifest.icon},
        {QStringLiteral("entry"), manifest.entry},
        {QStringLiteral("minAppVersion"), manifest.minAppVersion},
        {QStringLiteral("permissions"), perms},
    };
}

PluginPackage::InspectResult PluginPackage::inspectPackage(const QString& zipPath, const QString& appVersion) {
    InspectResult result;
    result.packagePath = QFileInfo(zipPath).absoluteFilePath();
    QFile zipFile(result.packagePath);
    if (!zipFile.exists() || !zipFile.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("无法读取插件包文件");
        return result;
    }
    result.size = zipFile.size();
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    while (!zipFile.atEnd()) {
        const QByteArray chunk = zipFile.read(1024 * 1024);
        if (chunk.isEmpty() && !zipFile.atEnd()) {
            zipFile.close();
            result.error = QStringLiteral("读取插件包失败");
            return result;
        }
        hasher.addData(chunk);
    }
    zipFile.close();
    result.sha256 = QString::fromLatin1(hasher.result().toHex());

    const QByteArray utf8Path = QFileInfo(result.packagePath).absoluteFilePath().toUtf8();
    mz_zip_archive archive{};
    if (!mz_zip_reader_init_file(&archive, utf8Path.constData(), 0)) {
        result.error = QStringLiteral("无法打开插件包（不是有效的 zip 文件）");
        return result;
    }

    struct ZipGuard {
        mz_zip_archive* a;
        ~ZipGuard() { mz_zip_reader_end(a); }
    } guard{&archive};

    const mz_uint count = mz_zip_reader_get_num_files(&archive);
    if (count == 0 || static_cast<int>(count) > kMaxPackageEntries) {
        result.error = QStringLiteral("插件包文件数量异常（0 或超过 %1 个）").arg(kMaxPackageEntries);
        return result;
    }

    QStringList names;
    qint64 totalUncompressed = 0;
    int manifestCount = 0;
    QString rootManifest;
    QStringList nestedPrefixes;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&archive, i, &stat)) {
            result.error = QStringLiteral("读取插件包目录项失败");
            return result;
        }
        const std::string rawName(stat.m_filename);
        if (!ZipArchive::isSafeEntryName(rawName) || rawName.find('\0') != std::string::npos) {
            result.error = QStringLiteral("插件包包含不安全路径条目：%1").arg(QString::fromUtf8(rawName.c_str()));
            return result;
        }
        // Unix 符号链接条目（S_IFLNK = 0120000）一律拒绝，避免解压后越界引用
        const unsigned int mode = (stat.m_external_attr >> 16) & 0170000U;
        if (mode == 0120000U) {
            result.error = QStringLiteral("插件包不允许包含符号链接：%1").arg(QString::fromUtf8(rawName.c_str()));
            return result;
        }
        totalUncompressed += static_cast<qint64>(stat.m_uncomp_size);
        if (totalUncompressed > kMaxPackageUncompressedBytes) {
            result.error = QStringLiteral("插件包解压后体积超过 128 MiB 限制");
            return result;
        }
        const QString name = QString::fromUtf8(rawName.c_str());
        names.append(name);
        if (name == QStringLiteral("plugin.json")) {
            ++manifestCount;
            rootManifest = name;
        } else {
            const QStringList segs = name.split(QLatin1Char('/'));
            if (segs.size() == 2 && segs.at(1) == QStringLiteral("plugin.json"))
                nestedPrefixes.append(segs.at(0));
        }
    }

    QByteArray manifestBytes;
    if (manifestCount == 1) {
        result.rootPrefix.clear();
        if (!readEntryBytes(&archive, rootManifest.toUtf8().toStdString(), 256 * 1024, &manifestBytes)) {
            result.error = QStringLiteral("plugin.json 读取失败或超过 256 KiB");
            return result;
        }
    } else if (manifestCount == 0 && !nestedPrefixes.isEmpty()) {
        QSet<QString> uniquePrefixes;
        for (const QString& p : nestedPrefixes) uniquePrefixes.insert(p);
        if (uniquePrefixes.size() != 1) {
            result.error = QStringLiteral("插件包内存在多个 plugin.json，无法确定根目录");
            return result;
        }
        const QString dirName = uniquePrefixes.values().constFirst();
        result.rootPrefix = dirName + QLatin1Char('/');
        for (const QString& n : names) {
            if (n.endsWith(QLatin1Char('/'))) continue;
            if (!n.startsWith(result.rootPrefix)) {
                result.error = QStringLiteral("插件包包含根目录 %1 之外的文件").arg(result.rootPrefix);
                return result;
            }
        }
        if (!readEntryBytes(&archive, result.rootPrefix.toUtf8().toStdString() + "plugin.json",
                            256 * 1024, &manifestBytes)) {
            result.error = QStringLiteral("plugin.json 读取失败或超过 256 KiB");
            return result;
        }
    } else {
        result.error = manifestCount > 1 ? QStringLiteral("插件包内存在重复的 plugin.json")
                                         : QStringLiteral("插件包根目录缺少 plugin.json");
        return result;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(manifestBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        result.error = QStringLiteral("plugin.json 不是有效的 JSON 对象");
        return result;
    }

    QString error;
    if (!parseManifestJson(doc.object(), appVersion, true, &result.manifest, &error)) {
        result.error = error;
        return result;
    }

    const QString fullEntry = result.rootPrefix + result.manifest.entry;
    if (!names.contains(fullEntry)) {
        result.error = QStringLiteral("插件入口文件不存在于包内：%1").arg(result.manifest.entry);
        return result;
    }

    result.ok = true;
    return result;
}

bool PluginPackage::loadInstalledManifest(const QString& pluginDir, PluginManifest* out, QString* error) {
    QFile file(pluginDir + QStringLiteral("/plugin.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取 plugin.json");
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("plugin.json 格式损坏");
        return false;
    }
    PluginManifest m;
    if (!parseManifestJson(doc.object(), QString(), false, &m, error)) return false;
    if (!QFileInfo::exists(pluginDir + QLatin1Char('/') + m.entry)) {
        if (error) *error = QStringLiteral("插件入口文件缺失：") + m.entry;
        return false;
    }
    *out = m;
    return true;
}

QStringList PluginPackage::intersectPermissions(const QStringList& requested, const QStringList& approved) {
    const QStringList known = PluginPackage::knownPermissions();
    QStringList out;
    for (const QString& p : requested) {
        if (known.contains(p) && approved.contains(p) && !out.contains(p)) out.append(p);
    }
    return out;
}

} // namespace itsl3

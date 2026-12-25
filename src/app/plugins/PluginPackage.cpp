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
#include <functional>
#include <miniz.h>

namespace itsl3 {
namespace {

QVariantMap permissionMap(const char* id, const char* title, const char* description,
                          const char* riskLevel = "normal") {
    return {
        {QStringLiteral("id"), QString::fromLatin1(id)},
        {QStringLiteral("title"), QString::fromUtf8(title)},
        {QStringLiteral("description"), QString::fromUtf8(description)},
        {QStringLiteral("riskLevel"), QString::fromLatin1(riskLevel)},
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

    const QString entryRaw = obj.value(QStringLiteral("entry")).toString().trimmed();
    m.main = obj.value(QStringLiteral("main")).toString().trimmed();
    for (const QJsonValue& iv : obj.value(QStringLiteral("inject")).toArray()) {
        const QString s = iv.toString().trimmed();
        if (!s.isEmpty() && s.size() <= 128 && !m.inject.contains(s)) m.inject.append(s);
    }
    if (!m.main.isEmpty()) {
        if (!m.main.endsWith(QStringLiteral(".js"), Qt::CaseInsensitive) || !PluginPackage::isSafeRelativePath(m.main))
            return fail(QStringLiteral("插件 main 必须是包内安全的 .js 相对路径"));
    }
    if (!entryRaw.isEmpty()) m.entry = entryRaw;
    else m.entry = m.main.isEmpty() ? QStringLiteral("Main.qml") : QString();
    if (!m.entry.isEmpty()) {
        if (!m.entry.endsWith(QStringLiteral(".qml"), Qt::CaseInsensitive) || !PluginPackage::isSafeRelativePath(m.entry))
            return fail(QStringLiteral("插件 entry 必须是包内安全的 .qml 相对路径"));
    }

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


QJsonValue extractRawSchema(const QJsonObject& obj) {
    QJsonValue raw = obj.value(QStringLiteral("configSchema"));
    if (!raw.isUndefined()) return raw;
    const QJsonValue contributes = obj.value(QStringLiteral("contributes"));
    if (contributes.isObject()) {
        const QJsonValue conf = contributes.toObject().value(QStringLiteral("config"));
        if (conf.isObject()) return conf.toObject().value(QStringLiteral("schema"));
        if (conf.isString()) return conf;
    }
    return QJsonValue();
}

bool loadManifestSchema(const QJsonObject& obj,
                        const std::function<QByteArray(const QString&)>& readFile,
                        QJsonObject* out, QString* error) {
    const QJsonValue raw = extractRawSchema(obj);
    if (raw.isUndefined() || raw.isNull()) return true;
    if (raw.isObject()) {
        *out = PluginPackage::normalizeConfigSchema(raw.toObject(), error);
        return error->isEmpty();
    }
    if (raw.isString()) {
        const QString rel = raw.toString().trimmed();
        if (!rel.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
            || !PluginPackage::isSafeRelativePath(rel)) {
            if (error) *error = QStringLiteral("configSchema 路径必须是包内安全的 .json 相对路径");
            return false;
        }
        const QByteArray bytes = readFile(rel);
        if (bytes.isEmpty()) {
            if (error) *error = QStringLiteral("configSchema 文件不存在或为空：") + rel;
            return false;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(bytes);
        if (!doc.isObject()) {
            if (error) *error = QStringLiteral("configSchema 文件不是有效 JSON 对象：") + rel;
            return false;
        }
        *out = PluginPackage::normalizeConfigSchema(doc.object(), error);
        return error->isEmpty();
    }
    if (error) *error = QStringLiteral("configSchema 必须是文件路径字符串或对象");
    return false;
}

} // namespace

QStringList PluginPackage::knownPermissions() {
    QStringList ids;
    const QVariantList catalog = permissionCatalog();
    for (const QVariant& item : catalog)
        ids.append(item.toMap().value(QStringLiteral("id")).toString());
    return ids;
}

QVariantList PluginPackage::permissionCatalog() {
    return {
        permissionMap("instances.read", "读取实例列表", "获取已安装实例的名称、游戏版本与加载器（不含账号令牌）"),
        permissionMap("game.launch", "启动游戏", "调用启动器启动指定的游戏实例"),
        permissionMap("account.read", "读取当前账号昵称", "读取当前选中账号的名称（不包含登录令牌）"),
        permissionMap("shell.openUrl", "打开外部链接", "在系统默认浏览器中打开 http / https 链接"),
        permissionMap("game.control", "查看与终止运行中的游戏", "查询实例是否正在运行并关闭指定实例的游戏进程", "sensitive"),
        permissionMap("instances.open", "打开实例文件夹", "在系统文件管理器中打开实例目录或其常用子目录（存档、Mod、截图等）"),
        permissionMap("mods.read", "读取实例 Mod 列表", "获取指定实例已安装 Mod 的文件名、名称、版本与启用状态"),
        permissionMap("mods.manage", "管理实例 Mod 与 Mod 文件夹", "启用/禁用指定 Mod 文件，并在文件管理器中打开实例的 Mod 目录", "sensitive"),
        permissionMap("accounts.manage", "读取并切换账号", "查看账号昵称/类型列表（不含令牌）并切换当前选中的启动账号", "sensitive"),
        permissionMap("launch.hook", "注册启动参数钩子", "在游戏启动前注入 JVM 参数、游戏参数与环境变量，或拦截本次启动", "sensitive"),
        // v1.0.0：声明式界面、深度接管与底层资源访问权限
        permissionMap("ui.declare", "声明插件界面", "注册插件自己的侧边栏页面，或在实例菜单、Mod 工具栏等插槽挂载声明式界面"),
        permissionMap("pages.override", "替换启动器内置页面", "将内置页面（如下载、诊断等）替换为插件界面；可随时在插件页或设置中一键恢复内置页面", "high"),
        permissionMap("network.http", "发起网络请求与下载", "向任意网络地址发送 HTTP 请求或下载文件（用于获取版本列表、核心文件或翻译接口）", "sensitive"),
        permissionMap("process.manage", "运行与管理外部程序", "在本机启动外部程序或子进程（如 Java 服务端）、向其发送指令、读取输出并终止进程", "high"),
        permissionMap("secrets.use", "读写插件密钥库", "以加密方式保存和读取插件密钥（如 API Key），不明文写入普通配置文件", "sensitive"),
        permissionMap("files.instanceWrite", "读写实例文件与压缩包", "读取指定实例目录内文件（含 Mod jar 语言文件），并在实例目录内写入文件或生成 ZIP 包（如汉化资源包）", "sensitive"),
        permissionMap("ai.request", "调用 AI 模型接口", "使用你配置的 OpenAI 兼容接口（Base URL / 模型 / API Key）发送对话请求，可能消耗 API 额度", "sensitive"),
        permissionMap("crash.analyze", "参与崩溃诊断分析", "在游戏异常退出时读取崩溃摘要与日志尾部，提供额外的诊断分析与建议", "normal"),
        permissionMap("network.listen", "启动本地网站与网络服务", "在本机或局域网监听端口，提供 HTTP / WebSocket 网站服务（默认仅 127.0.0.1 且带访问令牌）", "high"),
        permissionMap("files.fullAccess", "读写本机任意文件", "突破实例目录限制，读写本机磁盘任意位置的文件与目录（仅限你完全信任的插件）", "high"),
    };
}

QString PluginPackage::permissionRiskLevel(const QString& permission) {
    for (const QVariant& item : permissionCatalog()) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == permission)
            return map.value(QStringLiteral("riskLevel")).toString();
    }
    return QStringLiteral("normal");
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
        {QStringLiteral("main"), manifest.main},
        {QStringLiteral("inject"), QJsonArray::fromStringList(manifest.inject).toVariantList()},
        {QStringLiteral("configSchema"), manifest.configSchema},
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

    if (result.manifest.entry.isEmpty() && result.manifest.main.isEmpty()) {
        result.error = QStringLiteral("插件必须声明 entry（QML 页面）或 main（JS 后台脚本）至少一项");
        return result;
    }
    if (!result.manifest.entry.isEmpty()) {
        const QString fullEntry = result.rootPrefix + result.manifest.entry;
        if (!names.contains(fullEntry)) {
            result.error = QStringLiteral("插件入口文件不存在于包内：%1").arg(result.manifest.entry);
            return result;
        }
    }
    if (!result.manifest.main.isEmpty()) {
        const QString fullMain = result.rootPrefix + result.manifest.main;
        if (!names.contains(fullMain)) {
            result.error = QStringLiteral("插件 main 脚本不存在于包内：%1").arg(result.manifest.main);
            return result;
        }
    }
    auto readZipFile = [&](const QString& rel) -> QByteArray {
        QByteArray bytes;
        const std::string full = (result.rootPrefix + rel).toUtf8().toStdString();
        if (!readEntryBytes(&archive, full, 1024 * 1024, &bytes)) return {};
        return bytes;
    };
    if (!loadManifestSchema(doc.object(), readZipFile, &result.manifest.configSchema, &result.error))
        return result;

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
    if (m.entry.isEmpty() && m.main.isEmpty()) {
        if (error) *error = QStringLiteral("插件必须声明 entry 或 main 至少一项");
        return false;
    }
    if (!m.entry.isEmpty() && !QFileInfo::exists(pluginDir + QLatin1Char('/') + m.entry)) {
        if (error) *error = QStringLiteral("插件入口文件缺失：") + m.entry;
        return false;
    }
    if (!m.main.isEmpty() && !QFileInfo::exists(pluginDir + QLatin1Char('/') + m.main)) {
        if (error) *error = QStringLiteral("插件 main 脚本缺失：") + m.main;
        return false;
    }
    auto readLocalFile = [&](const QString& rel) -> QByteArray {
        QFile f(pluginDir + QLatin1Char('/') + rel);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    if (!loadManifestSchema(doc.object(), readLocalFile, &m.configSchema, error)) return false;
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


QJsonObject PluginPackage::normalizeConfigSchema(const QJsonObject& raw, QString* error) {
    auto fail = [&](const QString& msg) -> QJsonObject {
        if (error) *error = msg;
        return {};
    };
    if (error) error->clear();
    if (!raw.value(QStringLiteral("fields")).isArray())
        return fail(QStringLiteral("configSchema 需要包含 fields 数组"));

    QJsonArray normFields;
    QSet<QString> seenKeys;
    const QJsonArray inFields = raw.value(QStringLiteral("fields")).toArray();
    if (inFields.size() > 64)
        return fail(QStringLiteral("configSchema 字段数量超过 64 个上限"));

    static const QRegularExpression keyRe(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$"));
    for (const QJsonValue& fv : inFields) {
        if (!fv.isObject()) return fail(QStringLiteral("configSchema.fields 元素必须是对象"));
        const QJsonObject f = fv.toObject();
        const QString key = f.value(QStringLiteral("key")).toString().trimmed();
        if (!keyRe.match(key).hasMatch()) return fail(QStringLiteral("配置字段 key 不合法：") + key);
        if (seenKeys.contains(key)) return fail(QStringLiteral("配置字段 key 重复：") + key);
        seenKeys.insert(key);

        const QString typeRaw = f.value(QStringLiteral("type")).toString().trimmed().toLower();
        QString type = typeRaw;
        if (type == QLatin1String("string")) type = QStringLiteral("text");
        if (type != QLatin1String("bool") && type != QLatin1String("int")
            && type != QLatin1String("text") && type != QLatin1String("choice")) {
            return fail(QStringLiteral("配置字段 %1 的 type 不支持（支持 bool / int / text / choice）").arg(key));
        }

        QJsonObject nf;
        nf.insert(QStringLiteral("key"), key);
        nf.insert(QStringLiteral("type"), type);
        const QString label = f.value(QStringLiteral("label")).toString().trimmed();
        nf.insert(QStringLiteral("label"), label.isEmpty() ? key : label.left(80));
        nf.insert(QStringLiteral("description"), f.value(QStringLiteral("description")).toString().trimmed().left(300));
        nf.insert(QStringLiteral("multiline"), type == QLatin1String("text") && f.value(QStringLiteral("multiline")).toBool(false));
        nf.insert(QStringLiteral("secret"), type == QLatin1String("text") && f.value(QStringLiteral("secret")).toBool(false));

        if (type == QLatin1String("int")) {
            const int minV = f.value(QStringLiteral("min")).isDouble() ? f.value(QStringLiteral("min")).toInt(-2147483647) : -2147483647;
            const int maxV = f.value(QStringLiteral("max")).isDouble() ? f.value(QStringLiteral("max")).toInt(2147483647) : 2147483647;
            if (minV > maxV) return fail(QStringLiteral("配置字段 %1 的 min 大于 max").arg(key));
            nf.insert(QStringLiteral("min"), minV);
            nf.insert(QStringLiteral("max"), maxV);
        }
        if (type == QLatin1String("choice")) {
            QJsonArray opts;
            for (const QJsonValue& ov : f.value(QStringLiteral("options")).toArray()) {
                if (ov.isString()) {
                    opts.append(QJsonObject::fromVariantMap(QVariantMap{{QStringLiteral("label"), ov.toString()}, {QStringLiteral("value"), ov.toString()}}));
                } else if (ov.isObject()) {
                    const QString val = ov.toObject().value(QStringLiteral("value")).toVariant().toString();
                    const QString lab = ov.toObject().value(QStringLiteral("label")).toString();
                    if (val.isEmpty()) continue;
                    opts.append(QJsonObject::fromVariantMap(QVariantMap{{QStringLiteral("label"), lab.isEmpty() ? val : lab}, {QStringLiteral("value"), val}}));
                }
            }
            if (opts.isEmpty()) return fail(QStringLiteral("choice 配置字段 %1 缺少非空 options 数组").arg(key));
            nf.insert(QStringLiteral("options"), opts);
        }

        bool okDefault = true;
        const QVariant rawDef = f.value(QStringLiteral("default")).toVariant();
        QVariant normDef;
        if (type == QLatin1String("bool")) normDef = f.value(QStringLiteral("default")).isBool() ? f.value(QStringLiteral("default")).toBool() : false;
        else if (type == QLatin1String("int")) {
            if (f.value(QStringLiteral("default")).isDouble()) normDef = f.value(QStringLiteral("default")).toInt();
            else if (!rawDef.isValid() || rawDef.isNull()) normDef = 0;
            else okDefault = false;
        } else normDef = f.value(QStringLiteral("default")).isString() ? f.value(QStringLiteral("default")).toString() : QString();
        if (!okDefault) return fail(QStringLiteral("配置字段 %1 的 default 类型不匹配").arg(key));

        // 用字段自身规则收敛 default（区间、choice 候选）
        nf.insert(QStringLiteral("default"), QJsonValue::fromVariant(normDef));
        const QJsonObject tmpSchema{{QStringLiteral("fields"), QJsonArray{nf}}};
        QVariant fixedDef;
        if (!validateConfigValue(tmpSchema, key, normDef, &fixedDef)) {
            // default 不在 choice 候选内时回退到首个候选
            if (type == QLatin1String("choice") && !nf.value(QStringLiteral("options")).toArray().isEmpty())
                fixedDef = nf.value(QStringLiteral("options")).toArray().first().toObject().value(QStringLiteral("value")).toVariant().toString();
            else if (type == QLatin1String("int"))
                fixedDef = qBound(nf.value(QStringLiteral("min")).toInt(), normDef.toInt(), nf.value(QStringLiteral("max")).toInt());
            else
                fixedDef = normDef;
        }
        nf.insert(QStringLiteral("default"), QJsonValue::fromVariant(fixedDef));
        normFields.append(nf);
    }
    return QJsonObject{{QStringLiteral("fields"), normFields}};
}

QVariantMap PluginPackage::defaultConfigValues(const QJsonObject& schema) {
    QVariantMap out;
    for (const QJsonValue& v : schema.value(QStringLiteral("fields")).toArray()) {
        const QJsonObject f = v.toObject();
        const bool isSecret = f.value(QStringLiteral("secret")).toBool(false);
        out.insert(f.value(QStringLiteral("key")).toString(),
                   isSecret ? QVariant(QString()) : f.value(QStringLiteral("default")).toVariant());
    }
    return out;
}

bool PluginPackage::isSecretConfigField(const QJsonObject& schema, const QString& key) {
    for (const QJsonValue& v : schema.value(QStringLiteral("fields")).toArray()) {
        const QJsonObject f = v.toObject();
        if (f.value(QStringLiteral("key")).toString() == key)
            return f.value(QStringLiteral("secret")).toBool(false);
    }
    return false;
}

bool PluginPackage::validateConfigValue(const QJsonObject& schema, const QString& key,
                                        const QVariant& value, QVariant* normalized) {
    if (key.isEmpty() || key.size() > 64) return false;
    for (const QJsonValue& v : schema.value(QStringLiteral("fields")).toArray()) {
        const QJsonObject f = v.toObject();
        if (f.value(QStringLiteral("key")).toString() != key) continue;
        const QString type = f.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("bool")) {
            if (value.metaType().id() != QMetaType::Bool && value.metaType().id() != QMetaType::Int) return false;
            *normalized = value.toBool();
            return true;
        }
        if (type == QLatin1String("int")) {
            bool ok = false;
            const qlonglong raw = value.toLongLong(&ok);
            if (!ok) return false;
            const qlonglong lo = f.value(QStringLiteral("min")).toVariant().toLongLong();
            const qlonglong hi = f.value(QStringLiteral("max")).toVariant().toLongLong();
            *normalized = static_cast<int>(qBound(lo, raw, hi));
            return true;
        }
        if (value.metaType().id() != QMetaType::QString) return false;
        const QString text = value.toString().left(16384);
        if (type == QLatin1String("choice")) {
            bool found = false;
            for (const QJsonValue& ov : f.value(QStringLiteral("options")).toArray()) {
                if (ov.toObject().value(QStringLiteral("value")).toVariant().toString() == text) { found = true; break; }
            }
            if (!found) return false;
        }
        *normalized = text;
        return true;
    }
    if (!value.isValid() || value.isNull()) { *normalized = QVariant(); return true; }
    const int t = value.metaType().id();
    if (t == QMetaType::Bool || t == QMetaType::Int || t == QMetaType::LongLong || t == QMetaType::Double) {
        *normalized = value;
        return true;
    }
    if (t == QMetaType::QString) {
        *normalized = value.toString().left(16384);
        return true;
    }
    return false;
}

} // namespace itsl3

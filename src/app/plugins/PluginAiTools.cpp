#include "PluginAiTools.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace itsl3::AiBuiltinTools {
namespace {

constexpr qint64 kMaxToolReadBytes = 256 * 1024;

bool pathInsideRoot(const QString& root, const QString& target) {
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    const QString r = QDir::cleanPath(root);
    const QString t = QDir::cleanPath(target);
    return t == r || t.startsWith(r + QLatin1Char('/'), cs);
}

QString safeExistingFileInDir(const QString& instanceDir, const QString& relPath, QString* error) {
    if (relPath.trimmed().isEmpty() || relPath.contains(QChar('\0'))) {
        *error = QStringLiteral("relativePath 不能为空");
        return {};
    }
    const QString abs = QDir::cleanPath(QDir(instanceDir).absoluteFilePath(relPath));
    const QString canonRoot = QFileInfo(instanceDir).canonicalFilePath();
    const QString canonTarget = QFileInfo(abs).canonicalFilePath();
    if (canonRoot.isEmpty() || canonTarget.isEmpty() || !pathInsideRoot(canonRoot, canonTarget)
        || !pathInsideRoot(instanceDir, abs)) {
        *error = QStringLiteral("路径不在目标实例目录内，已拒绝读取");
        return {};
    }
    const QFileInfo fi(canonTarget);
    if (!fi.exists() || !fi.isFile()) {
        *error = QStringLiteral("文件不存在：") + relPath.left(120);
        return {};
    }
    if (fi.size() > kMaxToolReadBytes) {
        *error = QStringLiteral("文件超过 256 KiB 限制，请改用 itsl3_read_game_log 读取日志尾部");
        return {};
    }
    return canonTarget;
}

QString pickInstanceDir(const QString& requestedId, const PluginHostServices& services, QString* error) {
    QStringList ids;
    if (!requestedId.trimmed().isEmpty()) ids << requestedId.trimmed();
    if (services.listInstances) {
        for (const QVariant& v : services.listInstances()) {
            const QString id = v.toMap().value(QStringLiteral("id")).toString();
            if (!id.isEmpty() && !ids.contains(id)) ids << id;
        }
    }
    for (const QString& id : ids) {
        if (!services.instanceRunDir) continue;
        const QString dir = services.instanceRunDir(id);
        if (!dir.isEmpty() && QDir(dir).exists()) return dir;
    }
    *error = QStringLiteral("找不到可用的实例目录");
    return {};
}

QVariantMap toolSpec(const char* name, const char* desc, const QVariantMap& properties, const QVariantList& required = {}) {
    return QVariantMap{
        {QStringLiteral("name"), QString::fromLatin1(name)},
        {QStringLiteral("description"), QString::fromUtf8(desc)},
        {QStringLiteral("parameters"), QVariantMap{
             {QStringLiteral("type"), QStringLiteral("object")},
             {QStringLiteral("properties"), properties},
             {QStringLiteral("required"), required},
         }},
    };
}

} // namespace

QVariantList definitions() {
    return {
        toolSpec("itsl3_list_instances", "列出启动器内已安装的游戏实例（id、名称、游戏版本、加载器）", {}),
        toolSpec("itsl3_read_game_log",
                 "读取指定实例 logs/latest.log 的末尾日志行（不填 instanceId 时自动选择最近有日志的实例）",
                 QVariantMap{
                     {QStringLiteral("instanceId"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")}, {QStringLiteral("description"), QStringLiteral("实例 id，可选")}}},
                     {QStringLiteral("tailLines"), QVariantMap{{QStringLiteral("type"), QStringLiteral("integer")}, {QStringLiteral("description"), QStringLiteral("读取末尾行数，默认 120，最多 400")}}},
                 }),
        toolSpec("itsl3_search_crash_reports",
                 "检索实例 crash-reports 目录中的崩溃报告文本，可按关键词过滤并返回关键片段",
                 QVariantMap{
                     {QStringLiteral("instanceId"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")}, {QStringLiteral("description"), QStringLiteral("实例 id，可选")}}},
                     {QStringLiteral("keyword"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")}, {QStringLiteral("description"), QStringLiteral("错误关键词（如模组名或异常类名），可选")}}},
                     {QStringLiteral("maxResults"), QVariantMap{{QStringLiteral("type"), QStringLiteral("integer")}, {QStringLiteral("description"), QStringLiteral("最多返回的报告数量，默认 3，最多 8")}}},
                 }),
        toolSpec("itsl3_read_instance_file",
                 "读取指定实例目录内的文本文件（仅限实例目录内部、不超过 256 KiB 的非二进制文本）",
                 QVariantMap{
                     {QStringLiteral("instanceId"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")}, {QStringLiteral("description"), QStringLiteral("实例 id")}}},
                     {QStringLiteral("relativePath"), QVariantMap{{QStringLiteral("type"), QStringLiteral("string")}, {QStringLiteral("description"), QStringLiteral("相对实例目录的文件路径，例如 config/xxx.toml")}}},
                 },
                 QVariantList{QStringLiteral("instanceId"), QStringLiteral("relativePath")}),
    };
}

bool isBuiltinTool(const QString& name) {
    return name == QLatin1String("itsl3_list_instances") || name == QLatin1String("itsl3_read_game_log")
        || name == QLatin1String("itsl3_search_crash_reports") || name == QLatin1String("itsl3_read_instance_file");
}

QVariantMap execute(const QString& name, const QVariantMap& args, const PluginHostServices& services) {
    if (name == QLatin1String("itsl3_list_instances")) {
        return {{QStringLiteral("instances"), services.listInstances ? services.listInstances() : QVariantList()}};
    }

    QString error;
    if (name == QLatin1String("itsl3_read_game_log")) {
        QStringList ids;
        const QString wanted = args.value(QStringLiteral("instanceId")).toString().trimmed();
        if (!wanted.isEmpty()) ids << wanted;
        if (services.listInstances) {
            for (const QVariant& v : services.listInstances()) {
                const QString id = v.toMap().value(QStringLiteral("id")).toString();
                if (!id.isEmpty() && !ids.contains(id)) ids << id;
            }
        }
        for (const QString& id : ids) {
            const QString dir = services.instanceRunDir ? services.instanceRunDir(id) : QString();
            const QString logPath = QDir(dir).filePath(QStringLiteral("logs/latest.log"));
            if (dir.isEmpty() || !QFileInfo::exists(logPath)) continue;
            QFile f(logPath);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const qint64 size = f.size();
            if (size > kMaxToolReadBytes) f.seek(size - kMaxToolReadBytes);
            const QString text = QString::fromUtf8(f.readAll());
            const QStringList lines = text.split(QLatin1Char('\n'));
            const int tail = qBound(10, args.value(QStringLiteral("tailLines"), 120).toInt(), 400);
            const int start = qMax(0, lines.size() - tail);
            return QVariantMap{
                {QStringLiteral("instanceId"), id},
                {QStringLiteral("path"), logPath},
                {QStringLiteral("lines"), lines.mid(start)},
                {QStringLiteral("truncatedPrefix"), size > kMaxToolReadBytes},
            };
        }
        return {{QStringLiteral("error"), QStringLiteral("未找到任何实例的 logs/latest.log")}};
    }

    if (name == QLatin1String("itsl3_search_crash_reports")) {
        const QString dir = pickInstanceDir(args.value(QStringLiteral("instanceId")).toString(), services, &error);
        if (dir.isEmpty()) return {{QStringLiteral("error"), error}};
        const QDir reports(QDir(dir).filePath(QStringLiteral("crash-reports")));
        const QFileInfoList files = reports.entryInfoList({QStringLiteral("*.txt")}, QDir::Files, QDir::Time);
        const QString keyword = args.value(QStringLiteral("keyword")).toString().trimmed().toLower();
        const int maxResults = qBound(1, args.value(QStringLiteral("maxResults"), 3).toInt(), 8);
        QVariantList results;
        for (const QFileInfo& fi : files) {
            if (results.size() >= maxResults) break;
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QString content = QString::fromUtf8(f.read(kMaxToolReadBytes));
            QString excerpt = content.left(6000);
            if (!keyword.isEmpty()) {
                const QStringList lines = content.split(QLatin1Char('\n'));
                QStringList matched;
                for (int i = 0; i < lines.size(); ++i) {
                    if (lines.at(i).toLower().contains(keyword)) {
                        const int lo = qMax(0, i - 2), hi = qMin(lines.size() - 1, i + 4);
                        matched.append(lines.mid(lo, hi - lo + 1).join(QLatin1Char('\n')));
                        if (matched.join(QLatin1Char('\n')).size() > 7000) break;
                    }
                }
                if (matched.isEmpty()) continue;
                excerpt = matched.join(QStringLiteral("\n---\n")).left(7000);
            }
            results.append(QVariantMap{
                {QStringLiteral("fileName"), fi.fileName()},
                {QStringLiteral("modified"), fi.lastModified().toString(Qt::ISODate)},
                {QStringLiteral("excerpt"), excerpt},
            });
        }
        return QVariantMap{{QStringLiteral("count"), results.size()}, {QStringLiteral("reports"), results}};
    }

    if (name == QLatin1String("itsl3_read_instance_file")) {
        const QString instanceId = args.value(QStringLiteral("instanceId")).toString().trimmed();
        const QString dir = services.instanceRunDir ? services.instanceRunDir(instanceId) : QString();
        if (dir.isEmpty() || !QDir(dir).exists()) return {{QStringLiteral("error"), QStringLiteral("实例目录不存在：") + instanceId}};
        const QString safePath = safeExistingFileInDir(dir, args.value(QStringLiteral("relativePath")).toString(), &error);
        if (safePath.isEmpty()) return {{QStringLiteral("error"), error}};
        QFile f(safePath);
        if (!f.open(QIODevice::ReadOnly)) return {{QStringLiteral("error"), QStringLiteral("无法打开文件")}};
        const QByteArray raw = f.read(262144);
        if (raw.left(8192).contains('\0'))
            return {{QStringLiteral("error"), QStringLiteral("文件看起来是二进制文件，已拒绝以文本读取")}};
        return QVariantMap{
            {QStringLiteral("relativePath"), args.value(QStringLiteral("relativePath")).toString()},
            {QStringLiteral("text"), QString::fromUtf8(raw)},
        };
    }

    return {{QStringLiteral("error"), QStringLiteral("未知的内置工具：") + name}};
}

} // namespace itsl3::AiBuiltinTools

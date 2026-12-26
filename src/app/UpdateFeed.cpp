#include "UpdateFeed.h"
#include "itsl3/AppVersion.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>

namespace UpdateFeed {
namespace {

void setError(QString* error, const QString& message) {
    if (error) *error = message;
}

bool validWebUrl(const QString& text, bool allowInsecure) {
    if (text.isEmpty()) return false;
    const QUrl url(text);
    if (!url.isValid() || url.host().isEmpty()) return false;
    const QString scheme = url.scheme().toLower();
    return scheme == "https" || (allowInsecure && scheme == "http");
}

qint64 valueToInt64(const QJsonValue& value) {
    if (value.isDouble()) return static_cast<qint64>(value.toDouble());
    if (value.isString()) return value.toString().trimmed().toLongLong();
    return 0;
}

QString normalizedLevel(const QString& raw) {
    const QString level = raw.trimmed().toLower();
    if (level == "important" || level == "warning" || level == "success" || level == "info") return level;
    if (level == "danger" || level == "error") return "warning";
    return "info";
}

struct AnnouncementEntry {
    QVariantMap data;
    bool pinned = false;
    QString date;
    int order = 0;
};

} // namespace

bool parseUpdateManifest(const QByteArray& data, bool allowInsecure, QVariantMap* out, QString* error) {
    setError(error, {});
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        setError(error, "更新清单不是有效的 JSON 对象");
        return false;
    }
    const QJsonObject root = document.object();
    const QString version = root.value("version").toString().trimmed();
    if (!itsl3::AppVersion::isValid(version.toStdString())) {
        setError(error, "更新清单缺少有效的 version");
        return false;
    }

    const QString sha256 = root.value("sha256").toString().trimmed().toLower();
    const bool hasChecksum = QRegularExpression("^[0-9a-f]{64}$").match(sha256).hasMatch();
    QString downloadUrl = root.value("downloadUrl").toString().trimmed();
    if (!validWebUrl(downloadUrl, allowInsecure)) downloadUrl.clear();
    QString pageUrl = root.value("pageUrl").toString().trimmed();
    if (!validWebUrl(pageUrl, allowInsecure)) pageUrl.clear();

    QVariantMap info;
    info.insert("version", version);
    info.insert("tag", root.value("tag").toString().trimmed());
    info.insert("notes", root.value("notes").toString());
    info.insert("publishedAt", root.value("publishedAt").toString().trimmed());
    info.insert("downloadUrl", downloadUrl);
    info.insert("pageUrl", pageUrl);
    info.insert("sha256", hasChecksum ? sha256 : QString());
    info.insert("signature", root.value("signature").toString().trimmed());
    info.insert("size", valueToInt64(root.value("size")));
    info.insert("mandatory", root.value("mandatory").toBool(false));
    info.insert("hasChecksum", hasChecksum);
    const QString exeSha256 = root.value("exeSha256").toString().trimmed().toLower();
    const bool hasExeChecksum = QRegularExpression("^[0-9a-f]{64}$").match(exeSha256).hasMatch();
    QString exeDownloadUrl = root.value("exeDownloadUrl").toString().trimmed();
    if (!validWebUrl(exeDownloadUrl, allowInsecure)) exeDownloadUrl.clear();
    info.insert("exeDownloadUrl", exeDownloadUrl);
    info.insert("exeSha256", hasExeChecksum ? exeSha256 : QString());
    info.insert("exeSize", valueToInt64(root.value("exeSize")));
    info.insert("exeSignature", root.value("exeSignature").toString().trimmed());
    info.insert("hasExePackage", !exeDownloadUrl.isEmpty() && hasExeChecksum);
    info.insert("manualOnly", downloadUrl.isEmpty() || !hasChecksum);
    if (out) *out = info;
    return true;
}

QVariantMap pickBestManifest(const QVariantList& manifests) {
    QVariantMap best;
    for (const QVariant& item : manifests) {
        const QVariantMap m = item.toMap();
        const QString ver = m.value(QStringLiteral("version")).toString();
        if (!itsl3::AppVersion::isValid(ver.toStdString())) continue;
        if (best.isEmpty()
            || itsl3::AppVersion::compareCore(ver.toStdString(), best.value(QStringLiteral("version")).toString().toStdString()) > 0) {
            best = m;
        }
    }
    return best;
}

QVariantMap selectPackage(const QVariantMap& info, bool preferExe, bool allowInsecure) {
    static const QRegularExpression hex64(QStringLiteral("^[0-9a-f]{64}$"));
    const QString exeUrl = info.value(QStringLiteral("exeDownloadUrl")).toString().trimmed();
    const QString exeSha = info.value(QStringLiteral("exeSha256")).toString().trimmed().toLower();
    if (preferExe && validWebUrl(exeUrl, allowInsecure) && hex64.match(exeSha).hasMatch()) {
        return QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("exe")},
            {QStringLiteral("url"), exeUrl},
            {QStringLiteral("sha256"), exeSha},
            {QStringLiteral("size"), info.value(QStringLiteral("exeSize")).toLongLong()},
            {QStringLiteral("signature"), info.value(QStringLiteral("exeSignature")).toString().trimmed()},
            {QStringLiteral("ok"), true},
        };
    }
    const QString zipUrl = info.value(QStringLiteral("downloadUrl")).toString().trimmed();
    const QString zipSha = info.value(QStringLiteral("sha256")).toString().trimmed().toLower();
    const bool ok = validWebUrl(zipUrl, allowInsecure) && hex64.match(zipSha).hasMatch();
    return QVariantMap{
        {QStringLiteral("kind"), QStringLiteral("zip")},
        {QStringLiteral("url"), zipUrl},
        {QStringLiteral("sha256"), zipSha},
        {QStringLiteral("size"), info.value(QStringLiteral("size")).toLongLong()},
        {QStringLiteral("signature"), info.value(QStringLiteral("signature")).toString().trimmed()},
        {QStringLiteral("ok"), ok},
    };
}

QVariantList parseAnnouncements(const QByteArray& data, const QString& currentVersion, QString* error) {
    setError(error, {});
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        setError(error, "公告不是有效的 JSON");
        return {};
    }
    QJsonArray array;
    if (document.isArray()) {
        array = document.array();
    } else if (document.isObject()) {
        const QJsonValue value = document.object().value("announcements");
        if (!value.isArray()) {
            setError(error, "公告缺少 announcements 数组");
            return {};
        }
        array = value.toArray();
    } else {
        setError(error, "公告格式不正确");
        return {};
    }

    const bool haveCurrent = itsl3::AppVersion::isValid(currentVersion.toStdString());
    QVector<AnnouncementEntry> entries;
    QSet<QString> seenIds;
    int order = 0;
    for (const QJsonValue& value : array) {
        const QJsonObject item = value.toObject();
        if (item.isEmpty()) continue;
        if (item.contains("enabled") && !item.value("enabled").toBool(true)) continue;
        const QString id = item.value("id").toString().trimmed();
        const QString title = item.value("title").toString().trimmed();
        if (id.isEmpty() || title.isEmpty() || seenIds.contains(id)) continue;
        if (haveCurrent) {
            const QString minVersion = item.value("minVersion").toString().trimmed();
            const QString maxVersion = item.value("maxVersion").toString().trimmed();
            if (itsl3::AppVersion::isValid(minVersion.toStdString()) &&
                itsl3::AppVersion::compare(currentVersion.toStdString(), minVersion.toStdString()) < 0) {
                continue;
            }
            if (itsl3::AppVersion::isValid(maxVersion.toStdString()) &&
                itsl3::AppVersion::compare(currentVersion.toStdString(), maxVersion.toStdString()) > 0) {
                continue;
            }
        }
        QString link = item.value("link").toString().trimmed();
        if (!validWebUrl(link, false)) link.clear();
        QString linkText = item.value("linkText").toString().trimmed();
        if (linkText.isEmpty()) linkText = "查看详情";

        QVariantMap announcement;
        announcement.insert("id", id);
        announcement.insert("title", title);
        announcement.insert("content", item.value("content").toString());
        announcement.insert("date", item.value("date").toString().trimmed());
        announcement.insert("level", normalizedLevel(item.value("level").toString()));
        announcement.insert("link", link);
        announcement.insert("linkText", linkText);
        announcement.insert("pinned", item.value("pinned").toBool(false));
        seenIds.insert(id);
        entries.push_back({announcement, item.value("pinned").toBool(false),
                           item.value("date").toString().trimmed(), order++});
    }

    std::stable_sort(entries.begin(), entries.end(), [](const AnnouncementEntry& a, const AnnouncementEntry& b) {
        if (a.pinned != b.pinned) return a.pinned;
        if (a.date != b.date) return a.date > b.date;
        return a.order < b.order;
    });

    QVariantList result;
    result.reserve(entries.size());
    for (const auto& entry : entries) result.push_back(entry.data);
    return result;
}

} // namespace UpdateFeed

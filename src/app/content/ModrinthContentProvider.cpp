#include "ModrinthContentProvider.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>
#include <QUrlQuery>

void ModrinthContentProvider::search(const QString& kind, const QString& query,
                                    std::function<void(const QVariantList&, const QString&)> done) {
    QUrl url("https://api.modrinth.com/v2/search");
    QUrlQuery parameters;
    if (!query.trimmed().isEmpty()) parameters.addQueryItem("query", query.trimmed());
    parameters.addQueryItem("limit", "24");
    parameters.addQueryItem("facets", "[[\"project_type:" + kind + "\"]]");
    url.setQuery(parameters);
    m_services.getMirroredJson(url.toString(), [kind, done](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty() || !document.isObject()) {
            done({}, error.isEmpty() ? QStringLiteral("搜索返回格式错误") : error);
            return;
        }
        QVariantList results;
        for (const auto& value : document.object().value("hits").toArray()) {
            const auto hit = value.toObject();
            results.push_back(QVariantMap{
                {"id", hit.value("project_id").toString()},
                {"slug", hit.value("slug").toString()},
                {"title", hit.value("title").toString()},
                {"description", hit.value("description").toString()},
                {"downloads", hit.value("downloads").toInt()},
                {"icon", hit.value("icon_url").toString()},
                {"author", hit.value("author").toString()},
                {"source", "modrinth"},
                {"categories", hit.value("categories").toArray().toVariantList()}
            });
        }
        done(results, {});
    });
}

void ModrinthContentProvider::fetchProject(
    const QString& kind, const QString& projectId,
    std::function<void(const QVariantMap&, const QString&)> done) {
    Q_UNUSED(kind)
    const QString safeId = QString::fromLatin1(QUrl::toPercentEncoding(projectId.trimmed()));
    m_services.getMirroredJson("https://api.modrinth.com/v2/project/" + safeId,
                              [done](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty() || !document.isObject()) {
            done({}, error.isEmpty() ? QStringLiteral("项目信息格式错误") : error);
            return;
        }
        const auto project = document.object();
        QVariantMap detail;
        detail.insert("id", project.value("id").toString());
        detail.insert("slug", project.value("slug").toString());
        detail.insert("title", project.value("title").toString());
        detail.insert("description", project.value("description").toString());
        QString body = project.value("body").toString();
        if (body.size() > 1200) body = body.left(1200) + "…";
        detail.insert("body", body);
        detail.insert("icon", project.value("icon_url").toString());
        detail.insert("author", project.value("author").toString());
        detail.insert("downloads", project.value("downloads").toDouble());
        detail.insert("categories", project.value("categories").toArray().toVariantList());
        detail.insert("loaders", project.value("loaders").toArray().toVariantList());
        detail.insert("gameVersions", project.value("game_versions").toArray().toVariantList());
        detail.insert("updated", project.value("updated").toString());
        detail.insert("published", project.value("published").toString());
        detail.insert("sourceUrl", project.value("source_url").toString());
        detail.insert("issuesUrl", project.value("issues_url").toString());
        detail.insert("wikiUrl", project.value("wiki_url").toString());
        detail.insert("projectType", project.value("project_type").toString());
        detail.insert("license", project.value("license").toObject().value("name").toString());
        detail.insert("source", "modrinth");
        done(detail, {});
    });
}

void ModrinthContentProvider::fetchVersions(
    const QString& kind, const QString& projectId,
    std::function<void(const QVariantList&, const QString&)> done) {
    Q_UNUSED(kind)
    const QString safeId = QString::fromLatin1(QUrl::toPercentEncoding(projectId.trimmed()));
    m_services.getMirroredJson("https://api.modrinth.com/v2/project/" + safeId + "/version",
                              [done](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty() || !document.isArray()) {
            done({}, error.isEmpty() ? QStringLiteral("版本列表格式错误") : error);
            return;
        }
        QVariantList versions;
        for (const auto& value : document.array()) {
            const auto version = value.toObject();
            QVariantMap entry;
            entry.insert("id", version.value("id").toString());
            entry.insert("name", version.value("version_number").toString());
            entry.insert("versionName", version.value("name").toString());
            entry.insert("type", version.value("version_type").toString());
            entry.insert("gameVersions", version.value("game_versions").toArray().toVariantList());
            entry.insert("loaders", version.value("loaders").toArray().toVariantList());
            entry.insert("date", version.value("date_published").toString());
            entry.insert("downloads", version.value("downloads").toDouble());
            QJsonObject file;
            for (const auto& f : version.value("files").toArray()) {
                const auto obj = f.toObject();
                if (file.isEmpty() || obj.value("primary").toBool(false)) file = obj;
                if (obj.value("primary").toBool(false)) break;
            }
            entry.insert("filename", file.value("filename").toString());
            entry.insert("size", file.value("size").toDouble());
            entry.insert("url", file.value("url").toString());
            entry.insert("sha1", file.value("hashes").toObject().value("sha1").toString());
            versions.push_back(entry);
        }
        done(versions, {});
    });
}

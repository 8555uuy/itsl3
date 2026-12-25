#include "ModrinthContentProvider.h"
#include <algorithm>
#include "ModZhIndex.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace {
QVariantMap mapHit(const QJsonObject& hit) {
    const QString id = hit.value("project_id").toString(hit.value("id").toString());
    return QVariantMap{
        {"id", id},
        {"slug", hit.value("slug").toString()},
        {"title", hit.value("title").toString()},
        {"description", hit.value("description").toString()},
        {"downloads", hit.value("downloads").toInt()},
        {"icon", hit.value("icon_url").toString()},
        {"author", hit.value("author").toString()},
        {"source", "modrinth"},
        {"categories", hit.value("categories").toArray().toVariantList()}
    };
}

bool containsCjk(const QString& text) {
    for (const QChar c : text) if (c.unicode() >= 0x4e00 && c.unicode() <= 0x9fff) return true;
    return false;
}
} // namespace

void ModrinthContentProvider::search(const QString& kind, const QString& query,
                                    std::function<void(const QVariantList&, const QString&)> done) {
    // 普通关键词直接搜 Modrinth
    if (!containsCjk(query)) {
        QUrl url("https://api.modrinth.com/v2/search");
        QUrlQuery parameters;
        if (!query.trimmed().isEmpty()) parameters.addQueryItem("query", query.trimmed());
        parameters.addQueryItem("limit", "24");
        parameters.addQueryItem("facets", "[[\"project_type:" + kind + "\"]]");
        url.setQuery(parameters);
        m_services.getMirroredJson(url.toString(), [done](const QJsonDocument& document, const QString& error) {
            if (!error.isEmpty() || !document.isObject()) {
                done({}, error.isEmpty() ? QStringLiteral("搜索返回格式错误") : error);
                return;
            }
            QVariantList results;
            for (const auto& value : document.object().value("hits").toArray()) {
                results.push_back(mapHit(value.toObject()));
            }
            done(results, {});
        });
        return;
    }

    // 中文 Mod 名：参考 PCL2 的 Wiki 词库映射，把中文译名映射为英文 slug 直接拉项目 + 英文关键词搜索合并
    const auto matches = modzh::searchChinese(query, 8);
    QStringList slugs;
    QString keyword;
    for (const auto& m : matches) {
        if (!m.mrSlug.isEmpty() && !slugs.contains(m.mrSlug)) slugs.append(m.mrSlug);
        if (keyword.isEmpty() && !m.englishWords.isEmpty()) keyword = m.englishWords.first();
        if (keyword.isEmpty() && !m.mrSlug.isEmpty()) keyword = m.mrSlug.section('-', 0, 0);
    }
    if (slugs.isEmpty() && keyword.isEmpty()) {
        // 词库未收录时退回原词直搜 Modrinth
        QUrl url("https://api.modrinth.com/v2/search");
        QUrlQuery parameters;
        parameters.addQueryItem("query", query.trimmed());
        parameters.addQueryItem("limit", "24");
        parameters.addQueryItem("facets", "[[\"project_type:" + kind + "\"]]");
        url.setQuery(parameters);
        m_services.getMirroredJson(url.toString(), [done](const QJsonDocument& document, const QString& error) {
            if (!error.isEmpty() || !document.isObject()) {
                done({}, error.isEmpty() ? QStringLiteral("搜索返回格式错误") : error);
                return;
            }
            QVariantList results;
            for (const auto& value : document.object().value("hits").toArray()) results.push_back(mapHit(value.toObject()));
            done(results, {});
        });
        return;
    }

    struct MergeState {
        int pending = 0;
        bool directOk = false;
        bool searchOk = false;
        QString directError;
        QString searchError;
        QStringList preferredSlugs;
        QVariantList directItems;
        QVariantList searchItems;
        std::function<void(const QVariantList&, const QString&)> done;
    };
    auto state = std::make_shared<MergeState>();
    state->done = done;
    state->preferredSlugs = slugs;
    auto finishOne = [state]() {
        if (--state->pending > 0) return;
        if (!state->directOk && !state->searchOk) {
            state->done({}, state->searchError.isEmpty() ? state->directError : state->searchError);
            return;
        }
            // Modrinth 批量接口不保证按请求顺序返回，按词库命中的 slug 顺序重排
            std::stable_sort(state->directItems.begin(), state->directItems.end(), [state](const QVariant& a, const QVariant& b) {
                const int ia = state->preferredSlugs.indexOf(a.toMap().value("slug").toString());
                const int ib = state->preferredSlugs.indexOf(b.toMap().value("slug").toString());
                return (ia < 0 ? 9999 : ia) < (ib < 0 ? 9999 : ib);
            });
            QVariantList merged = state->directItems;
            QSet<QString> seen;
        for (const auto& v : merged) seen.insert(v.toMap().value("id").toString());
        for (const auto& v : state->searchItems) {
            const QString id = v.toMap().value("id").toString();
            if (id.isEmpty() || seen.contains(id)) continue;
            seen.insert(id);
            merged.append(v);
            if (merged.size() >= 24) break;
        }
        state->done(merged, {});
    };

    // 先把待完成总数定好再发起请求，兼容同步返回的 mock / 缓存实现
    state->pending = (!slugs.isEmpty() ? 1 : 0) + (!keyword.isEmpty() ? 1 : 0);
    if (!slugs.isEmpty()) {
        QJsonArray idsArray;
        for (const auto& s : slugs) idsArray.append(s);
        QUrl url("https://api.modrinth.com/v2/projects");
        QUrlQuery params;
        params.addQueryItem("ids", QString::fromUtf8(QJsonDocument(idsArray).toJson(QJsonDocument::Compact)));
        url.setQuery(params);
        m_services.getMirroredJson(url.toString(), [state, finishOne](const QJsonDocument& doc, const QString& err) {
            state->directOk = err.isEmpty() && doc.isArray();
            state->directError = err.isEmpty() ? QStringLiteral("项目批量查询格式错误") : err;
            if (state->directOk) {
                for (const auto& v : doc.array()) state->directItems.append(mapHit(v.toObject()));
            }
            finishOne();
        });
    }
    if (!keyword.isEmpty()) {
        QUrl url("https://api.modrinth.com/v2/search");
        QUrlQuery parameters;
        parameters.addQueryItem("query", keyword);
        parameters.addQueryItem("limit", "24");
        parameters.addQueryItem("facets", "[[\"project_type:" + kind + "\"]]");
        url.setQuery(parameters);
        m_services.getMirroredJson(url.toString(), [state, finishOne](const QJsonDocument& doc, const QString& err) {
            state->searchOk = err.isEmpty() && doc.isObject();
            state->searchError = err.isEmpty() ? QStringLiteral("搜索返回格式错误") : err;
            if (state->searchOk) {
                for (const auto& v : doc.object().value("hits").toArray()) state->searchItems.append(mapHit(v.toObject()));
            }
            finishOne();
        });
    }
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

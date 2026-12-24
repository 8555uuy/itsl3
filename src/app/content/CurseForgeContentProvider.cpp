#include "CurseForgeContentProvider.h"
#include "CurseForgeSupport.h"
#include <QJsonArray>

bool CurseForgeContentProvider::handlesDirectQuery(const QString& kind, const QString& query) const {
    return supportsKind(kind) && !curseforge::extractProjectRef(query.trimmed()).isEmpty();
}

QString CurseForgeContentProvider::searchStatusText(const QString& kind, const QString& query) const {
    Q_UNUSED(kind)
    return "正在解析 CurseForge 项目 " + curseforge::extractProjectRef(query) + "…";
}

void CurseForgeContentProvider::search(const QString& kind, const QString& query,
                                       std::function<void(const QVariantList&, const QString&)> done) {
    const QString ref = curseforge::extractProjectRef(query.trimmed());
    if (ref.isEmpty()) {
        done({}, QStringLiteral("无效的 CurseForge 项目引用"));
        return;
    }
    m_services.getCfWidget(kind, ref, [ref, done](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty() || !document.isObject()) {
            done({}, error.isEmpty() ? QStringLiteral("返回格式异常") : error);
            return;
        }
        const auto project = document.object();
        if (project.isEmpty() || (project.contains("error") && project.value("error").toBool())) {
            done({}, QStringLiteral("返回格式异常"));
            return;
        }
        QVariantList results;
        results.push_back(QVariantMap{
            {"id", project.value("id").toDouble() > 0 ? QString::number(static_cast<qint64>(project.value("id").toDouble()))
                                                      : ref},
            {"slug", project.value("urls").toObject().value("cf").toString().section('/', -1)},
            {"title", project.value("title").toString()},
            {"description", project.value("summary").toString()},
            {"downloads", static_cast<int>(curseforge::downloadsTotal(project.value("downloads")))},
            {"icon", project.value("thumbnail").toString()},
            {"author", project.value("members").toArray().isEmpty()
                           ? QString()
                           : project.value("members").toArray().first().toObject().value("title").toString()},
            {"source", "curseforge"},
            {"categories", QVariantList()}
        });
        done(results, {});
    });
}

void CurseForgeContentProvider::requestProjectData(const QString& kind, const QString& projectId,
                                                   ProjectCallback done) {
    const QString key = kind + QChar('\n') + projectId;
    auto it = m_inflight.find(key);
    if (it != m_inflight.end()) {
        it.value().push_back(done);
        return;
    }
    m_inflight.insert(key, QVector<ProjectCallback>{done});
    m_services.getCfWidget(kind, projectId,
                           [this, key](const QJsonDocument& document, const QString& error) {
        const auto callbacks = m_inflight.take(key);
        const auto project = document.object();
        QString effectiveError = error;
        if (effectiveError.isEmpty()
            && (project.isEmpty() || (project.contains("error") && project.value("error").toBool()))) {
            effectiveError = QStringLiteral("项目信息格式错误");
        }
        for (const auto& cb : callbacks) cb(project, effectiveError);
    });
}

void CurseForgeContentProvider::fetchProject(
    const QString& kind, const QString& projectId,
    std::function<void(const QVariantMap&, const QString&)> done) {
    requestProjectData(kind, projectId.trimmed(), [projectId, done](const QJsonObject& project, const QString& error) {
        if (!error.isEmpty()) {
            done({}, error);
            return;
        }
        QVariantMap detail;
        detail.insert("id", project.value("id").toDouble() > 0
                                ? QString::number(static_cast<qint64>(project.value("id").toDouble())) : projectId.trimmed());
        detail.insert("slug", project.value("urls").toObject().value("cf").toString().section('/', -1));
        detail.insert("title", project.value("title").toString());
        detail.insert("description", project.value("summary").toString());
        QString body = curseforge::htmlToPlainText(project.value("description").toString());
        if (body.size() > 1200) body = body.left(1200) + "…";
        detail.insert("body", body);
        detail.insert("icon", project.value("thumbnail").toString());
        detail.insert("author", project.value("members").toArray().isEmpty()
                                    ? QString()
                                    : project.value("members").toArray().first().toObject().value("title").toString());
        detail.insert("downloads", curseforge::downloadsTotal(project.value("downloads")));
        QVariantList categories;
        for (const auto& c : project.value("categories").toArray()) categories.push_back(c.toObject().value("name").toString());
        detail.insert("categories", categories);
        detail.insert("published", project.value("created_at").toString());
        detail.insert("wikiUrl", project.value("urls").toObject().value("cf").toString());
        detail.insert("source", "curseforge");
        done(detail, {});
    });
}

void CurseForgeContentProvider::fetchVersions(
    const QString& kind, const QString& projectId,
    std::function<void(const QVariantList&, const QString&)> done) {
    requestProjectData(kind, projectId.trimmed(), [done](const QJsonObject& project, const QString& error) {
        if (!error.isEmpty()) {
            done({}, error);
            return;
        }
        QVariantList versions;
        for (const auto& value : project.value("files").toArray()) {
            const auto entry = curseforge::normalizeFile(value.toObject());
            if (entry.value("filename").toString().isEmpty()) continue;
            versions.push_back(entry.toVariantMap());
        }
        done(versions, {});
    });
}

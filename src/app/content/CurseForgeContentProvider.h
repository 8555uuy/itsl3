#pragma once
#include "IContentProvider.h"
#include <QHash>

// CurseForge 免 Key 内容源（cfwidget 一次返回项目详情 + 文件列表）
// fetchProject 与 fetchVersions 并发调用时合并为一次 cfwidget 请求
class CurseForgeContentProvider : public IContentProvider {
public:
    explicit CurseForgeContentProvider(ContentHostServices services) : m_services(std::move(services)) {}

    QString id() const override { return QStringLiteral("curseforge"); }
    QString displayName() const override { return QStringLiteral("CurseForge"); }

    bool handlesDirectQuery(const QString& kind, const QString& query) const override;
    QString searchStatusText(const QString& kind, const QString& query) const override;

    void search(const QString& kind, const QString& query,
                std::function<void(const QVariantList& results, const QString& error)> done) override;
    void fetchProject(const QString& kind, const QString& projectId,
                      std::function<void(const QVariantMap& detail, const QString& error)> done) override;
    void fetchVersions(const QString& kind, const QString& projectId,
                       std::function<void(const QVariantList& versions, const QString& error)> done) override;

private:
    using ProjectCallback = std::function<void(const QJsonObject& project, const QString& error)>;
    void requestProjectData(const QString& kind, const QString& projectId, ProjectCallback done);

    ContentHostServices m_services;
    QHash<QString, QVector<ProjectCallback>> m_inflight;
};

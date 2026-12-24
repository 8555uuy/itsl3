#pragma once
#include "IContentProvider.h"

class ModrinthContentProvider : public IContentProvider {
public:
    explicit ModrinthContentProvider(ContentHostServices services) : m_services(std::move(services)) {}

    QString id() const override { return QStringLiteral("modrinth"); }
    QString displayName() const override { return QStringLiteral("Modrinth"); }

    void search(const QString& kind, const QString& query,
                std::function<void(const QVariantList& results, const QString& error)> done) override;
    void fetchProject(const QString& kind, const QString& projectId,
                      std::function<void(const QVariantMap& detail, const QString& error)> done) override;
    void fetchVersions(const QString& kind, const QString& projectId,
                       std::function<void(const QVariantList& versions, const QString& error)> done) override;

private:
    ContentHostServices m_services;
};

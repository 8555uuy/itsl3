#include "ContentProviderRegistry.h"

void ContentProviderRegistry::registerProvider(std::unique_ptr<IContentProvider> provider) {
    if (!provider) return;
    for (auto& item : m_providers) {
        if (item->id() == provider->id()) {
            item = std::move(provider);
            return;
        }
    }
    m_providers.push_back(std::move(provider));
}

IContentProvider* ContentProviderRegistry::find(const QString& id) const {
    for (const auto& item : m_providers) {
        if (item->id() == id) return item.get();
    }
    return defaultProvider();
}

IContentProvider* ContentProviderRegistry::defaultProvider() const {
    return find(QStringLiteral("modrinth"));
}

IContentProvider* ContentProviderRegistry::providerForQuery(const QString& kind, const QString& query) const {
    for (const auto& item : m_providers) {
        if (item->supportsKind(kind) && item->handlesDirectQuery(kind, query)) return item.get();
    }
    return find(QStringLiteral("modrinth"));
}

QStringList ContentProviderRegistry::ids() const {
    QStringList out;
    for (const auto& item : m_providers) out << item->id();
    return out;
}

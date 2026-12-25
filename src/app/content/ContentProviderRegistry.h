#pragma once
#include "IContentProvider.h"
#include <memory>
#include <vector>

// 内容源注册表：后续外部插件注册的内容源也走这里登记
class ContentProviderRegistry {
public:
    void registerProvider(std::unique_ptr<IContentProvider> provider);

    // 按 source id 查找；未知 id 回退到默认源（与旧行为一致）
    IContentProvider* find(const QString& id) const;
    IContentProvider* defaultProvider() const;
    // 优先选择能直接接管该搜索词的 provider，否则返回默认源
    IContentProvider* providerForQuery(const QString& kind, const QString& query) const;
    // 与 providerForQuery 类似，但普通关键词优先使用 preferredSource 指定的源
    IContentProvider* providerForSearch(const QString& kind, const QString& query,
                                        const QString& preferredSource) const;
    QStringList ids() const;

private:
    std::vector<std::unique_ptr<IContentProvider>> m_providers;
};

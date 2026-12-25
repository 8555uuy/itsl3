#pragma once
#include <QJsonDocument>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

using ContentJsonCallback = std::function<void(const QJsonDocument&, const QString&)>;

// 宿主向内容源提供的网络能力：provider 只关心 JSON 解析与数据归一化，不直接持有网络对象。
// getMirroredJson：官方 URL + 宿主下载源镜像回退（Modrinth 用）
// getCfWidget：cfwidget 公共接口（CurseForge 免 Key，含 processing 自动重试）
struct ContentHostServices {
    std::function<void(const QString& officialUrl, ContentJsonCallback)> getMirroredJson;
    std::function<void(const QString& kind, const QString& projectRef, ContentJsonCallback)> getCfWidget;
    // CurseForge 官方 API schema（api.curseforge.com/v1/...）请求，由宿主注入镜像与重试策略（免 Key 走 MCIM 镜像）
    std::function<void(const QString& officialUrl, ContentJsonCallback)> getCfApiJson;
};

// 内容源统一接口（当前覆盖查询侧：搜索、项目详情、版本列表；安装与整合包解包仍由宿主执行）。
// 返回的数据结构保持原有 QML 字段约定，错误通过 error 字符串返回。
class IContentProvider {
public:
    virtual ~IContentProvider() = default;

    virtual QString id() const = 0;          // "modrinth" | "curseforge"
    virtual QString displayName() const = 0; // "Modrinth" | "CurseForge"

    virtual bool supportsKind(const QString& kind) const {
        return kind == "mod" || kind == "shader" || kind == "modpack";
    }

    // 是否能直接接管该搜索词（如 CurseForge 链接 / slug / 数字 ID 直链解析）；普通关键词由默认源处理
    virtual bool handlesDirectQuery(const QString& kind, const QString& query) const {
        Q_UNUSED(kind)
        Q_UNUSED(query)
        return false;
    }

    virtual QString searchStatusText(const QString& kind, const QString& query) const {
        Q_UNUSED(query)
        return QString("正在搜索 %1（%2）…").arg(displayName(), kind);
    }

    // results 元素字段：id/slug/title/description/downloads/icon/author/source/categories
    virtual void search(const QString& kind, const QString& query,
                        std::function<void(const QVariantList& results, const QString& error)> done) = 0;

    // 项目详情 map（字段与原 contentDetail 一致，含 source）
    virtual void fetchProject(const QString& kind, const QString& projectId,
                              std::function<void(const QVariantMap& detail, const QString& error)> done) = 0;

    // 版本列表（字段与原 contentVersions 一致：id 或 fileId、filename、versionName/name、url 等）
    virtual void fetchVersions(const QString& kind, const QString& projectId,
                               std::function<void(const QVariantList& versions, const QString& error)> done) = 0;
};

#pragma once
#include <QByteArray>
#include <QVariantList>
#include <QVariantMap>

/// GitHub 更新清单与公告的解析（仅依赖 Qt Core，便于单元测试）。
/// update.json 与 announcements.json 由仓库 main 分支或 Releases 提供。
namespace UpdateFeed {

/// 解析 update.json。allowInsecure 仅用于本地测试源的 http://127.0.0.1。
/// 返回 false 时 error 给出原因；成功时 out 包含 version、notes、downloadUrl、
/// sha256、size、hasChecksum、manualOnly、mandatory 等字段。
bool parseUpdateManifest(const QByteArray& data, bool allowInsecure,
                         QVariantMap* out, QString* error = nullptr);

/// 解析 announcements.json，按 pinned 优先、日期倒序排序，并按 currentVersion 过滤
/// minVersion / maxVersion 范围。无效条目直接跳过。
/// 根据当前运行形态选择更新包：便携单 EXE 优先选 exeDownloadUrl/exeSha256，
/// 缺失时回退 zip（downloadUrl/sha256）。返回 {kind, url, sha256, size, signature, ok}。
/// 从多个镜像源返回的合法清单中挑选版本号最高的一份（忽略预发布后缀比较），
/// 防止某个 CDN 缓存旧版本导致客户端误判「已是最新」。空列表返回空 QVariantMap。
QVariantMap pickBestManifest(const QVariantList& manifests);

QVariantMap selectPackage(const QVariantMap& info, bool preferExe, bool allowInsecure = false);

QVariantList parseAnnouncements(const QByteArray& data, const QString& currentVersion,
                               QString* error = nullptr);

} // namespace UpdateFeed

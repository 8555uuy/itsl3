#include "PluginMarketplace.h"

#include "PluginPackage.h"
#include "itsl3/AppVersion.h"

#include <algorithm>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

namespace {

const char* kBuiltinOfficialUrl = "https://raw.githubusercontent.com/8555uuy/itsl3/main/plugins.json";
const char* kBuiltinOfficialMirrorUrl = "https://github.com/8555uuy/itsl3/raw/main/plugins.json";

bool isAllowedUrl(const QUrl& url) {
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https") && !url.host().isEmpty()) return true;
    if (scheme == QLatin1String("http")
        && (url.host() == QLatin1String("127.0.0.1") || url.host() == QLatin1String("localhost")))
        return true;
    return false;
}

QStringList categoryOrder() {
    return {QStringLiteral("server"), QStringLiteral("gameplay"), QStringLiteral("tools"),
            QStringLiteral("ui"), QStringLiteral("ai"), QStringLiteral("dev"), QStringLiteral("other")};
}

QMap<QString, QString> categoryLabels() {
    return {
        {QStringLiteral("server"), QStringLiteral("开服联机")},
        {QStringLiteral("gameplay"), QStringLiteral("游戏增强")},
        {QStringLiteral("tools"), QStringLiteral("实用工具")},
        {QStringLiteral("ui"), QStringLiteral("界面美化")},
        {QStringLiteral("ai"), QStringLiteral("AI 扩展")},
        {QStringLiteral("dev"), QStringLiteral("开发者")},
        {QStringLiteral("other"), QStringLiteral("其他")},
    };
}

} // namespace

PluginMarketplace::PluginMarketplace(const QString& rootDir, const QString& appVersion,
                                     std::function<QVariantList()> installedProvider,
                                     QObject* parent)
    : QObject(parent), m_rootDir(QDir::cleanPath(rootDir)), m_appVersion(appVersion),
      m_installedProvider(std::move(installedProvider)) {
    loadSources();
    loadCache();
}

QVariantList PluginMarketplace::officialRawEntries() const {
    QVariantList out;
    for (const QVariantMap& e : m_rawMerged) {
        if (e.value(QStringLiteral("sourceBuiltin")).toBool()) out.append(e);
    }
    return out;
}

QString PluginMarketplace::publicKeyForEntry(const QString& id) const {
    for (const QVariant& v : m_entries) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
            return m.value(QStringLiteral("sourcePublicKey")).toString();
    }
    return {};
}

QVariantMap PluginMarketplace::entryById(const QString& id) const {
    for (const QVariant& v : m_entries) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) return m;
    }
    return {};
}

void PluginMarketplace::loadSources() {
    QVariantMap builtin{
        {QStringLiteral("name"), QStringLiteral("itsl3 官方源")},
        {QStringLiteral("url"), QString::fromLatin1(kBuiltinOfficialUrl)},
        {QStringLiteral("enabled"), true},
        {QStringLiteral("builtin"), true},
        {QStringLiteral("publicKey"), QString()},
    };
    m_sources = {builtin};

    QFile f(m_rootDir + QStringLiteral("/market-sources.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonObject rootObj = doc.object();
    const QJsonArray arr = rootObj.value(QStringLiteral("sources")).toArray();
    for (const QJsonValue& v : arr) {
        const QVariantMap m = v.toObject().toVariantMap();
        if (m.value(QStringLiteral("builtin")).toBool()
            && m.value(QStringLiteral("url")).toString() == QLatin1String(kBuiltinOfficialUrl)) {
            QVariantMap builtinState = m_sources.first().toMap();
            builtinState.insert(QStringLiteral("enabled"), m.value(QStringLiteral("enabled"), true).toBool());
            m_sources[0] = builtinState;
        }
    }
    for (const QJsonValue& v : arr) {
        QVariantMap m = v.toObject().toVariantMap();
        if (m.value(QStringLiteral("builtin")).toBool()) continue;
        if (!isAllowedUrl(QUrl(m.value(QStringLiteral("url")).toString()))) continue;
        m.insert(QStringLiteral("enabled"), m.value(QStringLiteral("enabled"), true).toBool());
        m_sources.append(m);
    }
}

void PluginMarketplace::saveSources() const {
    QVariantList custom;
    for (const QVariant& v : m_sources) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("builtin")).toBool()) continue;
        custom.append(m);
    }
    custom.prepend(QVariantMap{{QStringLiteral("name"), QStringLiteral("itsl3 官方源")},
                               {QStringLiteral("builtin"), true},
                               {QStringLiteral("url"), QString::fromLatin1(kBuiltinOfficialUrl)},
                               {QStringLiteral("enabled"), m_sources.value(0).toMap().value(QStringLiteral("enabled"), true)}});
    QSaveFile f(m_rootDir + QStringLiteral("/market-sources.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1},
                                      {QStringLiteral("sources"), QJsonArray::fromVariantList(custom)}})
                .toJson(QJsonDocument::Indented));
    f.commit();
}

void PluginMarketplace::loadCache() {
    QFile f(m_rootDir + QStringLiteral("/market-cache.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QVariantMap root = doc.object().toVariantMap();
    QVector<QVariantMap> items;
    for (const QVariant& v : root.value(QStringLiteral("entries")).toList()) {
        const QVariantMap m = v.toMap();
        if (itsl3::PluginPackage::isValidPluginId(m.value(QStringLiteral("id")).toString())) items.append(m);
    }
    m_rawMerged = items;
    m_lastUpdatedText = root.value(QStringLiteral("savedAtText")).toString();
    rebuildEntries();
    emit officialEntriesChanged();
}

void PluginMarketplace::saveCache() const {
    QJsonArray raw;
    for (const QVariantMap& m : m_rawMerged) raw.append(QJsonObject::fromVariantMap(m));
    const QString text = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    QSaveFile f(m_rootDir + QStringLiteral("/market-cache.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1},
                                      {QStringLiteral("savedAtText"), text},
                                      {QStringLiteral("entries"), raw}}).toJson());
    f.commit();
}

void PluginMarketplace::refresh() {
    if (m_busy) {
        m_refreshAgain = true;
        return;
    }
    QVector<QVariantMap> activeSources;
    for (const QVariant& v : m_sources) {
        const QVariantMap s = v.toMap();
        if (s.value(QStringLiteral("enabled"), true).toBool()) activeSources.append(s);
    }
    if (activeSources.isEmpty()) return;

    m_busy = true;
    m_status = QStringLiteral("正在连接插件源（0/%1）…").arg(activeSources.size());
    m_roundResults.clear();
    m_roundExpected = static_cast<int>(activeSources.size());
    m_activeRoundSeq = ++m_roundSeq;
    emit busyChanged();

    for (int i = 0; i < activeSources.size(); ++i) fetchSource(i, activeSources, 0);
}

void PluginMarketplace::fetchSource(int index, const QVector<QVariantMap>& sources, int attemptIndex) {
    if (index < 0 || index >= sources.size()) return;
    const QVariantMap source = sources.at(index);
    QString url = source.value(QStringLiteral("url")).toString();
    if (source.value(QStringLiteral("builtin")).toBool() && attemptIndex == 1)
        url = QString::fromLatin1(kBuiltinOfficialMirrorUrl);

    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(12000);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setRawHeader("User-Agent", "itsl3-plugin-market/1.2.0");
    QNetworkReply* reply = m_network.get(req);

    // 捕获所需的源配置快照（值拷贝），回调只依赖 reply 与快照
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, source, index, sources, attemptIndex]() {
                reply->deleteLater();
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const QByteArray data = reply->readAll();
                if (reply->error() != QNetworkReply::NoError || status != 200) {
                    if (source.value(QStringLiteral("builtin")).toBool() && attemptIndex == 0) {
                        fetchSource(index, sources, 1); // 官方源失败后重试镜像地址
                        return;
                    }
                    SourceFetchResult fail;
                    fail.sourceName = source.value(QStringLiteral("name")).toString();
                    fail.sourceUrl = source.value(QStringLiteral("url")).toString();
                    fail.publicKey = source.value(QStringLiteral("publicKey")).toString();
                    fail.builtin = source.value(QStringLiteral("builtin")).toBool();
                    fail.ok = false;
                    finishOneSource(fail);
                    return;
                }
                const QJsonDocument doc = QJsonDocument::fromJson(data);
                if (!doc.isObject() || !doc.object().value(QStringLiteral("plugins")).isArray()) {
                    SourceFetchResult fail;
                    fail.sourceName = source.value(QStringLiteral("name")).toString();
                    fail.sourceUrl = source.value(QStringLiteral("url")).toString();
                    fail.publicKey = source.value(QStringLiteral("publicKey")).toString();
                    fail.builtin = source.value(QStringLiteral("builtin")).toBool();
                    fail.ok = false;
                    finishOneSource(fail);
                    return;
                }
                SourceFetchResult res;
                res.sourceName = source.value(QStringLiteral("name")).toString();
                res.sourceUrl = source.value(QStringLiteral("url")).toString();
                res.publicKey = source.value(QStringLiteral("publicKey")).toString();
                if (res.publicKey.isEmpty())
                    res.publicKey = doc.object().value(QStringLiteral("publicKey")).toString().trimmed();
                res.builtin = source.value(QStringLiteral("builtin")).toBool();
                res.ok = true;
                for (const QJsonValue& v : doc.object().value(QStringLiteral("plugins")).toArray()) {
                    if (!v.isObject()) continue;
                    QVariantMap item = v.toObject().toVariantMap();
                    QVariantMap info{{QStringLiteral("name"), res.sourceName},
                                     {QStringLiteral("url"), res.sourceUrl},
                                     {QStringLiteral("publicKey"), res.publicKey},
                                     {QStringLiteral("builtin"), res.builtin}};
                    if (validateEntry(item, info)) res.items.append(item);
                }
                finishOneSource(res);
            });
}

bool PluginMarketplace::validateEntry(QVariantMap& item, const QVariantMap& sourceInfo) const {
    const QString id = item.value(QStringLiteral("id")).toString().trimmed();
    const QString name = item.value(QStringLiteral("name")).toString().trimmed();
    const QUrl downloadUrl(item.value(QStringLiteral("downloadUrl")).toString().trimmed());
    const QString sha = item.value(QStringLiteral("sha256")).toString().trimmed();
    static const QRegularExpression shaRe(QStringLiteral("^[0-9a-fA-F]{64}$"));
    static const QRegularExpression pubRe(QStringLiteral("^[0-9a-fA-F]{64}$"));
    if (!itsl3::PluginPackage::isValidPluginId(id) || name.isEmpty()) return false;
    if (!isAllowedUrl(downloadUrl) || !shaRe.match(sha).hasMatch()) return false;
    if (!item.value(QStringLiteral("minAppVersion")).toString().isEmpty()) {
        const QString mv = item.value(QStringLiteral("minAppVersion")).toString();
        if (!itsl3::AppVersion::isValid(mv.toStdString())) return false;
    }
    item.insert(QStringLiteral("id"), id);
    item.insert(QStringLiteral("sha256"), sha.toLower());
    item.insert(QStringLiteral("sourceName"), sourceInfo.value(QStringLiteral("name")).toString());
    item.insert(QStringLiteral("sourceUrl"), sourceInfo.value(QStringLiteral("url")).toString());
    item.insert(QStringLiteral("sourceBuiltin"), sourceInfo.value(QStringLiteral("builtin")).toBool());
    QString pub = sourceInfo.value(QStringLiteral("publicKey")).toString().trimmed().toLower();
    if (!pubRe.match(pub).hasMatch()) pub.clear();
    item.insert(QStringLiteral("sourcePublicKey"), pub);
    return true;
}

void PluginMarketplace::finishOneSource(const SourceFetchResult& result) {
    m_roundResults.append(result);
    const int done = m_roundResults.size();
    m_status = QStringLiteral("正在连接插件源（%1/%2）…").arg(done).arg(m_roundExpected);
    emit busyChanged();
    if (done < m_roundExpected) return;

    int okCount = 0;
    // 合并策略：官方源条目优先占位（防第三方源冒充官方插件 id），第三方独有 id 依次补充
    QVector<QVariantMap> merged;
    QSet<QString> seenIds;
    for (const SourceFetchResult& r : m_roundResults) {
        if (!r.ok) continue;
        ++okCount;
        if (!r.builtin) continue;
        for (const QVariant& itemVar : r.items) {
            const QVariantMap item = itemVar.toMap();
            const QString id = item.value(QStringLiteral("id")).toString();
            if (seenIds.contains(id)) continue;
            seenIds.insert(id);
            merged.append(item);
        }
    }
    for (const SourceFetchResult& r : m_roundResults) {
        if (!r.ok || r.builtin) continue;
        for (const QVariant& itemVar : r.items) {
            const QVariantMap item = itemVar.toMap();
            const QString id = item.value(QStringLiteral("id")).toString();
            if (seenIds.contains(id)) continue;
            seenIds.insert(id);
            merged.append(item);
        }
    }

    m_busy = false;
    if (okCount > 0) {
        m_rawMerged = merged;
        m_lastUpdatedText = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        saveCache();
        rebuildEntries();
        emit officialEntriesChanged();
        m_status = m_rawMerged.isEmpty()
            ? QStringLiteral("源已连接，暂无上架插件")
            : QStringLiteral("已连接 %1 个源 · 共 %2 个插件").arg(okCount).arg(m_rawMerged.size());
    } else {
        m_status = m_rawMerged.isEmpty()
            ? QStringLiteral("暂时无法连接插件源（可稍后刷新或导入本地插件包）")
            : QStringLiteral("网络连接失败，当前展示离线缓存（%1 个插件）").arg(m_rawMerged.size());
    }
    emit busyChanged();
    if (m_refreshAgain) {
        m_refreshAgain = false;
        refresh();
    }
}

void PluginMarketplace::rebuildEntries() {
    QHash<QString, QVariantMap> installedMap;
    if (m_installedProvider) {
        const QVariantList list = m_installedProvider();
        for (const QVariant& v : list) {
            const QVariantMap m = v.toMap();
            installedMap.insert(m.value(QStringLiteral("id")).toString(), m);
        }
    }

    // 权限 id -> 详情 map，便于详情弹窗直接展示权限风险等级
    QHash<QString, QVariantMap> permCatalogMap;
    for (const QVariant& v : itsl3::PluginPackage::permissionCatalog()) {
        const QVariantMap pm = v.toMap();
        permCatalogMap.insert(pm.value(QStringLiteral("id")).toString(), pm);
    }

    const QMap<QString, QString> labels = categoryLabels();
    QVariantList list;
    QHash<QString, int> counts;

    for (QVariantMap item : m_rawMerged) {
        const QString id = item.value(QStringLiteral("id")).toString();
        const QString version = item.value(QStringLiteral("version")).toString();
        const QString minApp = item.value(QStringLiteral("minAppVersion")).toString();
        const QString category = item.value(QStringLiteral("category")).toString().trimmed().isEmpty()
            ? QStringLiteral("tools") : item.value(QStringLiteral("category")).toString().trimmed();
        item.insert(QStringLiteral("category"), category);
        item.insert(QStringLiteral("categoryLabel"), labels.value(category, category));
        item.insert(QStringLiteral("featured"), item.value(QStringLiteral("featured"), false).toBool());
        item.insert(QStringLiteral("official"), item.value(QStringLiteral("sourceBuiltin")).toBool());

        const QVariantMap inst = installedMap.value(id);
        const bool isInstalled = !inst.isEmpty();
        const QString instVer = inst.value(QStringLiteral("version")).toString();
        bool updateAvailable = false;
        bool compatible = true;
        if (!minApp.isEmpty() && itsl3::AppVersion::isValid(minApp.toStdString())
            && itsl3::AppVersion::isValid(m_appVersion.toStdString()))
            compatible = itsl3::AppVersion::compareCore(m_appVersion.toStdString(), minApp.toStdString()) >= 0;
        if (isInstalled && itsl3::AppVersion::isValid(version.toStdString())
            && itsl3::AppVersion::isValid(instVer.toStdString()))
            updateAvailable = itsl3::AppVersion::compare(version.toStdString(), instVer.toStdString()) > 0;

        item.insert(QStringLiteral("installed"), isInstalled);
        item.insert(QStringLiteral("installedVersion"), instVer);
        item.insert(QStringLiteral("hasUpdate"), updateAvailable);
        item.insert(QStringLiteral("compatible"), compatible);

        QVariantList permDetails;
        for (const QVariant& pv : item.value(QStringLiteral("permissions")).toList()) {
            const QString pid = pv.toString();
            permDetails.append(permCatalogMap.value(pid, QVariantMap{
                {QStringLiteral("id"), pid}, {QStringLiteral("title"), pid},
                {QStringLiteral("description"), QString()}, {QStringLiteral("riskLevel"), QStringLiteral("normal")}
            }));
        }
        item.insert(QStringLiteral("permissionDetails"), permDetails);
        list.append(item);

        counts[QStringLiteral("all")] = counts.value(QStringLiteral("all")) + 1;
        counts[QStringLiteral("featured")] = counts.value(QStringLiteral("featured")) + (item.value(QStringLiteral("featured")).toBool() ? 1 : 0);
        counts[category] = counts.value(category) + 1;
    }

    // 按官方优先 + 精选优先 + 名称排序
    std::sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        if (ma.value(QStringLiteral("official")).toBool() != mb.value(QStringLiteral("official")).toBool())
            return ma.value(QStringLiteral("official")).toBool();
        if (ma.value(QStringLiteral("featured")).toBool() != mb.value(QStringLiteral("featured")).toBool())
            return ma.value(QStringLiteral("featured")).toBool();
        return ma.value(QStringLiteral("name")).toString().localeAwareCompare(mb.value(QStringLiteral("name")).toString()) < 0;
    });

    QVariantList cats;
    cats.append(QVariantMap{{QStringLiteral("key"), QStringLiteral("all")},
                            {QStringLiteral("label"), QStringLiteral("全部")},
                            {QStringLiteral("count"), counts.value(QStringLiteral("all"))}});
    cats.append(QVariantMap{{QStringLiteral("key"), QStringLiteral("featured")},
                            {QStringLiteral("label"), QStringLiteral("精选")},
                            {QStringLiteral("count"), counts.value(QStringLiteral("featured"))}});
    const QStringList order = categoryOrder();
    QStringList extraKeys = counts.keys();
    extraKeys.sort();
    for (const QString& key : order + extraKeys) {
        if (key == QLatin1String("all") || key == QLatin1String("featured") || counts.value(key) == 0) continue;
        if (std::any_of(cats.begin(), cats.end(), [&key](const QVariant& c) {
                return c.toMap().value(QStringLiteral("key")).toString() == key;
            })) continue;
        cats.append(QVariantMap{{QStringLiteral("key"), key},
                                {QStringLiteral("label"), labels.value(key, key)},
                                {QStringLiteral("count"), counts.value(key)}});
    }

    m_entries = list;
    m_categoryItems = cats;
    emit entriesChanged();
}

void PluginMarketplace::installPlugin(const QString& id) {
    const QVariantMap e = entryById(id);
    if (e.isEmpty()) {
        emit noticeRequested(QStringLiteral("插件市场中未找到该插件，请先刷新市场"), true);
        return;
    }
    if (!e.value(QStringLiteral("compatible"), true).toBool()) {
        emit noticeRequested(QStringLiteral("该插件要求更高版本的 itsl3（最低 ") + e.value(QStringLiteral("minAppVersion")).toString() + QStringLiteral("）"), true);
        return;
    }
    emit downloadRequested(e);
}

bool PluginMarketplace::hasUpdate(const QString& id) const {
    return entryById(id).value(QStringLiteral("hasUpdate")).toBool();
}

void PluginMarketplace::installUpdates() {
    if (m_updateRunning) {
        emit noticeRequested(QStringLiteral("批量更新正在进行中"), false);
        return;
    }
    m_updateQueue.clear();
    for (const QVariant& v : m_entries) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("hasUpdate")).toBool() && m.value(QStringLiteral("compatible"), true).toBool())
            m_updateQueue.append(m.value(QStringLiteral("id")).toString());
    }
    if (m_updateQueue.isEmpty()) {
        emit noticeRequested(QStringLiteral("当前所有已安装插件都是最新版本"), false);
        return;
    }
    m_updateRunning = true;
    advanceUpdateQueue();
}

void PluginMarketplace::advanceUpdateQueue() {
    if (!m_updateRunning) return;
    if (m_updateQueue.isEmpty()) {
        m_updateRunning = false;
        emit noticeRequested(QStringLiteral("插件批量更新流程已结束"), false);
        return;
    }
    const QString nextId = m_updateQueue.takeFirst();
    installPlugin(nextId);
}

bool PluginMarketplace::setSourceEnabled(const QString& url, bool enabled) {
    for (int i = 0; i < m_sources.size(); ++i) {
        if (QUrl(m_sources.at(i).toMap().value(QStringLiteral("url")).toString()).toString() == QUrl(url).toString()) {
            QVariantMap m = m_sources.at(i).toMap();
            m.insert(QStringLiteral("enabled"), enabled);
            m_sources[i] = m;
            saveSources();
            emit sourcesChanged();
            refresh();
            return true;
        }
    }
    return false;
}

QVariantMap PluginMarketplace::addSource(const QString& name, const QString& url, const QString& publicKey) {
    const QString cleanName = name.trimmed();
    const QUrl parsed(url.trimmed());
    if (cleanName.isEmpty() || cleanName.size() > 60)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("请输入有效的源名称（不超过 60 字符）")}};
    if (!isAllowedUrl(parsed))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("源地址必须是 https:// 地址（本地调试可用 127.0.0.1 / localhost）")}};
    const QString normUrl = parsed.toString();
    for (const QVariant& v : m_sources) {
        if (QUrl(v.toMap().value(QStringLiteral("url")).toString()).toString() == normUrl)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("该插件源已经添加过了")}};
    }
    QString pub = publicKey.trimmed().toLower();
    static const QRegularExpression pubRe(QStringLiteral("^[0-9a-fA-F]{64}$"));
    if (!pub.isEmpty() && !pubRe.match(pub).hasMatch())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("源公钥必须是 64 位 hex 的 Ed25519 公钥（可留空）")}};

    m_sources.append(QVariantMap{
        {QStringLiteral("name"), cleanName}, {QStringLiteral("url"), normUrl},
        {QStringLiteral("enabled"), true}, {QStringLiteral("builtin"), false},
        {QStringLiteral("publicKey"), pub},
    });
    saveSources();
    emit sourcesChanged();
    refresh();
    return {{QStringLiteral("ok"), true}};
}

bool PluginMarketplace::removeSource(const QString& url) {
    for (int i = 0; i < m_sources.size(); ++i) {
        const QVariantMap m = m_sources.at(i).toMap();
        if (m.value(QStringLiteral("builtin")).toBool()) continue;
        if (QUrl(m.value(QStringLiteral("url")).toString()).toString() == QUrl(url).toString()) {
            m_sources.removeAt(i);
            saveSources();
            emit sourcesChanged();
            // 移除该源独有的缓存条目（保留官方源与其他仍存在的源条目，下次 refresh 全量对齐）
            const QStringList remainingUrls = [this]() {
                QStringList u;
                for (const QVariant& v : m_sources) u.append(v.toMap().value(QStringLiteral("url")).toString());
                return u;
            }();
            m_rawMerged.erase(std::remove_if(m_rawMerged.begin(), m_rawMerged.end(), [&](const QVariantMap& e) {
                return !e.value(QStringLiteral("sourceBuiltin")).toBool()
                       && !remainingUrls.contains(e.value(QStringLiteral("sourceUrl")).toString());
            }), m_rawMerged.end());
            rebuildEntries();
            saveCache();
            return true;
        }
    }
    return false;
}

void PluginMarketplace::fetchReadme(const QString& id) {
    const QVariantMap e = entryById(id);
    if (e.isEmpty()) { emit readmeReady(id, QString()); return; }

    const QString readmeField = e.value(QStringLiteral("readme")).toString();
    const QString readmeUrl = e.value(QStringLiteral("readmeUrl")).toString().trimmed();
    QString urlStr = readmeUrl.isEmpty() ? readmeField : readmeUrl;
    if (urlStr.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
        || urlStr.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)) {
        const QUrl url(urlStr);
        if (!isAllowedUrl(url)) { emit readmeReady(id, QString()); return; }
        QNetworkRequest req{url};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(10000);
        req.setRawHeader("User-Agent", "itsl3-plugin-market/1.2.0");
        QNetworkReply* reply = m_network.get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
            reply->deleteLater();
            QString md;
            if (reply->error() == QNetworkReply::NoError
                && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200) {
                md = QString::fromUtf8(reply->read(512 * 1024));
            }
            emit readmeReady(id, md);
        });
        return;
    }

    if (!readmeField.trimmed().isEmpty()) {
        emit readmeReady(id, readmeField.left(256 * 1024)); // 内联 Markdown 文本
        return;
    }
    // 无 README 字段时生成简洁的说明页，保证详情弹窗始终有内容可读
    QString md = QStringLiteral("# %1\n\n%2\n\n- 版本：%3\n- 作者：%4\n- 来源：%5\n")
        .arg(e.value(QStringLiteral("name")).toString(), e.value(QStringLiteral("description")).toString(),
             e.value(QStringLiteral("version")).toString(), (e.value(QStringLiteral("author")).toString().isEmpty() ? QStringLiteral("未知") : e.value(QStringLiteral("author")).toString()),
             e.value(QStringLiteral("sourceName")).toString());
    const QString changelog = e.value(QStringLiteral("changelog")).toString().trimmed();
    if (!changelog.isEmpty()) md += QStringLiteral("\n## 更新日志\n\n") + changelog + QLatin1Char('\n');
    emit readmeReady(id, md);
}

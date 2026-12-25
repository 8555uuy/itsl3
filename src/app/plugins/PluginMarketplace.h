#pragma once

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <functional>

class QNetworkReply;

/// 插件市场后端：聚合官方源与自定义第三方插件源（plugins.json 协议），
/// 提供离线缓存、搜索/分类/排序所需富化字段、README 拉取、自定义源增删与批量更新队列。
/// 实际下载、SHA-256 与权限确认弹窗复用 PluginManager 的安装管线。
class PluginMarketplace : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(QVariantList categoryItems READ categoryItems NOTIFY entriesChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY busyChanged)
    Q_PROPERTY(QString lastUpdatedText READ lastUpdatedText NOTIFY entriesChanged)

public:
    explicit PluginMarketplace(const QString& rootDir, const QString& appVersion,
                               std::function<QVariantList()> installedProvider,
                               QObject* parent = nullptr);

    QVariantList entries() const { return m_entries; }
    QVariantList categoryItems() const { return m_categoryItems; }
    QVariantList sources() const { return m_sources; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QString lastUpdatedText() const { return m_lastUpdatedText; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void installPlugin(const QString& id);
    Q_INVOKABLE void installUpdates();
    Q_INVOKABLE bool hasUpdate(const QString& id) const;
    void refreshInstalledState() { rebuildEntries(); }
    void notifyInstallFlowFinished(bool installed) { if (m_updateRunning) advanceUpdateQueue(); }

    Q_INVOKABLE QVariantMap addSource(const QString& name, const QString& url, const QString& publicKey = QString());
    Q_INVOKABLE bool removeSource(const QString& url);
    Q_INVOKABLE bool setSourceEnabled(const QString& url, bool enabled);

    Q_INVOKABLE void fetchReadme(const QString& id);
    Q_INVOKABLE QVariantMap entryById(const QString& id) const;

    // 供 PluginManager 在安装管线中查询来源公钥/官方条目做签名校验
    QVariantList officialRawEntries() const;
    QString publicKeyForEntry(const QString& id) const;

signals:
    void entriesChanged();
    void sourcesChanged();
    void busyChanged();
    void downloadRequested(const QVariantMap& entry);
    void officialEntriesChanged();
    void readmeReady(const QString& id, const QString& markdown);
    void noticeRequested(const QString& message, bool error);

private:
    struct SourceFetchResult {
        QString sourceName;
        QString sourceUrl;
        QString publicKey;
        bool builtin = false;
        bool ok = false;
        QVariantList items;
    };

    void loadSources();
    void saveSources() const;
    void loadCache();
    void saveCache() const;
    void fetchSource(int index, const QVector<QVariantMap>& sources, int attemptIndex = 0);
    void finishOneSource(const SourceFetchResult& result);
    void rebuildEntries();
    bool validateEntry(QVariantMap& item, const QVariantMap& sourceInfo) const;
    void advanceUpdateQueue();

    QString m_rootDir;
    QString m_appVersion;
    std::function<QVariantList()> m_installedProvider;
    QNetworkAccessManager m_network;

    QVariantList m_entries;
    QVariantList m_categoryItems;
    QVariantList m_sources;
    QVector<QVariantMap> m_rawMerged;
    QString m_status = QStringLiteral("正在准备插件市场…");
    QString m_lastUpdatedText;
    bool m_busy = false;
    bool m_refreshAgain = false;

    QVector<SourceFetchResult> m_roundResults;
    int m_roundExpected = 0;
    quint64 m_roundSeq = 0;
    quint64 m_activeRoundSeq = 0;

    QStringList m_updateQueue;
    bool m_updateRunning = false;
    bool m_updatePreviewOpened = false;
};

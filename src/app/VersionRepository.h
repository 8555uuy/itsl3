#pragma once
#include "itsl3/DownloadSource.h"
#include "itsl3/DownloadScheduler.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSharedPointer>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <functional>

class QFile;
class QNetworkReply;
class QProcess;

class VersionRepository : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList versions READ versions NOTIFY versionsChanged)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool canPause READ canPause NOTIFY canPauseChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(int completedFiles READ completedFiles NOTIFY statsChanged)
    Q_PROPERTY(int totalFiles READ totalFiles NOTIFY statsChanged)
    Q_PROPERTY(int parallelFiles READ parallelFiles NOTIFY optionsChanged)
    Q_PROPERTY(int shardCount READ shardCount NOTIFY optionsChanged)
    Q_PROPERTY(QString sourceRanking READ sourceRanking NOTIFY sourceRankingChanged)
    Q_PROPERTY(QVariantMap loaderAvailability READ loaderAvailability NOTIFY loaderAvailabilityChanged)
    Q_PROPERTY(bool loaderProbeBusy READ loaderProbeBusy NOTIFY loaderAvailabilityChanged)
public:
    explicit VersionRepository(QObject* parent = nullptr);
    QVariantList versions() const { return m_versions; }
    QVariantList installed() const { return m_installed; }
    bool busy() const { return m_busy; }
    bool paused() const { return m_paused; }
    bool canPause() const;
    int progress() const { return m_progress; }
    QString status() const { return m_status; }
    QString speed() const { return m_speed; }
    int completedFiles() const { return m_completedFiles; }
    int totalFiles() const { return m_totalFiles; }
    int parallelFiles() const { return m_parallelFiles; }
    int shardCount() const { return m_shardCount; }
    QString sourceRanking() const { return m_sourceRanking; }
    QVariantMap loaderAvailability() const { return m_loaderAvailability; }
    bool loaderProbeBusy() const { return m_loaderProbeBusy; }
    itsl3::SourceMode sourceMode() const { return m_sourceMode; }
    void setSourceMode(itsl3::SourceMode mode);
    QJsonObject versionJson(const QString& id) const;
    QString lastInstalledId() const { return m_lastInstalledId; }

    Q_INVOKABLE void refreshVersions();
    Q_INVOKABLE void refreshInstalled();
    // 设置实例图标：key 为 "auto" / 内置图标 key / "customFile"（配合 filePath）；结果经 status 反馈
    Q_INVOKABLE bool setInstanceIcon(const QString& id, const QString& key, const QString& filePath = QString());
    Q_INVOKABLE void installVersion(const QString& id, const QString& url, const QString& type);
    Q_INVOKABLE void installLoader(const QString& gameVersion, const QString& loader, const QString& loaderVersion = QString());
    // 重试最近一次失败的安装（版本或加载器），无可重试项返回 false
    Q_INVOKABLE bool retryLastInstall();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void setDownloadOptions(int parallelFiles, int shardCount);
    Q_INVOKABLE void probeLoaders(const QString& gameVersion);

signals:
    void versionsChanged();
    void installedChanged();
    void busyChanged();
    void pausedChanged();
    void canPauseChanged();
    void progressChanged();
    void statusChanged();
    void speedChanged();
    void statsChanged();
    void optionsChanged();
    void sourceRankingChanged();
    void loaderAvailabilityChanged();
    void installFinished(bool success, const QString& message);

private:
    enum class Stage { Idle, Preparing, Downloading, Extracting };

    struct DownloadItem {
        QStringList urls;
        QString path;
        QString sha1;
        bool native = false;
        bool done = false;
        bool resumeFromPart = false;
        qint64 size = 0;
        int attempts = 0; // 失败轮次，用于重试退避与多线程降级
        int nextUrl = 0;  // 下一个待尝试的下载源下标
        int renameRetries = 0; // 目标文件被占用的替换重试次数
        QString lastError; // 最近一次失败原因（分类后），供最终错误提示使用
    };

    struct ShardContext {
        struct State {
            qint64 start = 0;
            qint64 end = 0;
            qint64 written = 0;
        };
        int generation = 0;
        int fileIndex = -1;
        QString partPath;
        QFile* file = nullptr;
        int remaining = 0;
        bool allOk = true;
        bool aborted = false;
        bool settled = false;
        bool writeFailed = false;
        QVector<QNetworkReply*> replies;
        QVector<State> states;
    };

    using DataCallback = std::function<void(const QByteArray&, const QString&)>;

    void probeRequest(const QStringList& urls, int index,
                      const std::function<void(const QByteArray&, const QString&)>& done);

    QNetworkReply* track(QNetworkReply* reply);
    void release(QNetworkReply* reply);
    void abortInflight();
    void probeSources(std::function<void()> done);
    QStringList orderedCandidates(const QString& officialUrl) const;
    QStringList orderedManifestCandidates() const;

    void fetch(const QStringList& urls, int index, DataCallback callback, int round = 0);
    void fetchVersionJson(const QString& url);
    void prepareDownloads(const QJsonObject& json);
    void prepareAssets(const QJsonObject& indexJson);
    void fetchLoaderProfile();
    void fetchForgePromotions();
    void fetchNeoForgeMetadata();
    void prepareNeoForgeInstall();
    void runForgeInstaller();
    void appendForgeOutput();
    QString resolveJavaPath() const;
    void beginDownloadQueue();

    // PCL2 式下载调度：文件级并发 -> 大文件分片并发 -> 失败换源/降级单线程 -> 断点续传
    void pump();
    void startSharded(int index, int generation);
    void startSingle(int index, int generation);
    void commitPart(int index, const QString& partPath, int generation);
    void completeFile(int index);
    void finalizeInstall();
    void failInstall(const QString& message);
    void cleanupCancel();

    void addTraffic(qint64 bytes);
    void refreshSpeed();
    void updateProgress();
    void setStats(int completed, int total);

    void finishInstall(bool success, const QString& message);
    void setBusy(bool value);
    void setPaused(bool value);
    void setStage(Stage stage);
    void setProgress(int value);
    void setStatus(const QString& value);
    void setSpeed(const QString& value);
    void setSourceRanking(const QString& value);
    void resetTaskState();
    bool isInstalledOnDisk(const QString& id) const;
    static bool rulesAllow(const QJsonArray& rules);
    static bool verifyFile(const QString& path, const QString& sha1);

    QNetworkAccessManager m_network;
    QVariantList m_versions;
    QVariantList m_installed;
    itsl3::SourceMode m_sourceMode = itsl3::SourceMode::Auto;
    bool m_busy = false;
    bool m_paused = false;
    bool m_cancelling = false;
    Stage m_stage = Stage::Idle;
    int m_progress = 0;
    QString m_status = "就绪";
    QString m_speed = "0 B/s";
    QString m_installId;
    QString m_installType;
    bool m_replaceExisting = false;
    // 最近一次安装请求（用于失败后一键重试）
    QString m_lastInstallKind; // "version" / "loader"
    QString m_lastInstallId;
    QString m_lastInstallUrl;
    QString m_lastInstallType;
    QString m_lastLoaderKind;
    QString m_lastLoaderVersion;
    QString m_loaderKind;
    QString m_loaderGame;
    QString m_loaderVersion;
    QString m_lastInstalledId;
    QProcess* m_forgeProcess = nullptr;
    QString m_forgeInstallerPath;
    QString m_forgeMetaDir;
    QString m_forgeExpectedId;
    QString m_forgeVersion;
    bool m_forgeFresh = false;
    QByteArray m_forgeBuffer;
    QStringList m_forgeTail;

    QVector<DownloadItem> m_queue;
    int m_nextIndex = 0;
    int m_activeFiles = 0;
    int m_completedFiles = 0;
    int m_totalFiles = 0;
    int m_generation = 0;
    bool m_pumping = false;
    int m_resumeWaits = 0;
    int m_parallelFiles = itsl3::DownloadScheduler::kDefaultParallelFiles;
    int m_shardCount = itsl3::DownloadScheduler::kDefaultShardCount;

    QVector<QNetworkReply*> m_inflight;
    bool m_preferMirror = false;
    bool m_probeValid = false;
    QElapsedTimer m_probeClock;
    QString m_sourceRanking;
    QVariantMap m_loaderAvailability;
    bool m_loaderProbeBusy = false;
    int m_probeGeneration = 0;
    int m_probePending = 0;

    qint64 m_sessionBytes = 0;
    qint64 m_speedMark = 0;
    QElapsedTimer m_speedClock;
    QTimer m_speedTimer;
};

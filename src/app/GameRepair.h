#pragma once
#include "itsl3/DownloadSource.h"
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

class QFile;
class QNetworkReply;

/// 实例文件校验与修复：按合并后的版本 JSON 检查客户端 jar、全部库与 natives 分类器、
/// 资源索引与资源对象；缺失或 SHA-1 不匹配的文件从官方 / 镜像源重新下载并校验，
/// 最后重新解压旧版 natives。校验与下载在事件循环中分步执行，不阻塞界面。
class GameRepair : public QObject {
    Q_OBJECT
public:
    explicit GameRepair(QObject* parent = nullptr);
    bool running() const { return m_running; }
    int progress() const { return m_progress; }
    QString status() const { return m_status; }
    QVariantMap report() const { return m_report; }

    void start(const QString& versionId, itsl3::SourceMode mode);
    void dismiss();

signals:
    void runningChanged();
    void progressChanged();
    void statusChanged();
    void reportChanged();
    void finished(bool success, const QString& message);

private:
    struct Task {
        enum Kind { File, AssetIndex };
        QStringList urls;
        QString path;
        QString sha1;
        qint64 size = 0;
        QString label;
        Kind kind = File;
    };

    void buildTasks(const QString& versionId, QString* error);
    void appendAssetObjects(const QString& indexPath);
    void step();
    void startDownload(int taskIndex, int urlIndex);
    void onReplyFinished();
    void commitRepaired(int taskIndex);
    void finalize();
    void finish(bool success, const QString& message);
    void extractNatives();
    void recordFailure(const QString& detail);
    void scheduleNext();
    void updateStatus();
    void setStatus(const QString& value);
    void abortActive();
    void cleanupDownload();
    QStringList urlsFor(const QString& official) const;

    static bool fileMatches(const QString& path, const QString& sha1, qint64 size);
    static QString fileSha1(const QString& path);

    QNetworkAccessManager m_network;
    QVector<Task> m_tasks;
    QSet<QString> m_seenPaths;
    QJsonObject m_resolved;
    QString m_jarId;
    QString m_target;
    itsl3::SourceMode m_mode = itsl3::SourceMode::Auto;

    bool m_running = false;
    int m_index = 0;
    int m_completed = 0;
    int m_repaired = 0;
    int m_failed = 0;
    int m_progress = 0;
    QStringList m_failures;
    QString m_status;
    QVariantMap m_report;
    int m_generation = 0;
    bool m_indexExpanded = false;

    QNetworkReply* m_reply = nullptr;
    QFile* m_part = nullptr;
    QString m_partPath;
    int m_activeIndex = -1;
    int m_activeUrl = 0;
    int m_activeGeneration = 0;
    bool m_writeFailed = false;
    int m_commitRetries = 0; // 修复文件落盘时目标被占用的重试次数
    QString m_lastDownloadError;
};

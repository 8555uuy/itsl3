#pragma once
#include "JavaCatalog.h"
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantList>
#include <QVector>

class QFile;
class QNetworkReply;

/// 本机 Java 探测、多版本管理与 Temurin 运行时自动下载。
class JavaManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadingChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    explicit JavaManager(QObject* parent = nullptr);
    QVariantList list() const;
    bool scanning() const { return m_scanning; }
    bool downloading() const { return m_downloading; }
    int progress() const { return m_progress; }
    QString status() const { return m_status; }

    void scan();
    void download(int feature);
    QString bestPathFor(int feature) const;
    QString bestPathForRange(int minMajor, int maxMajor, int preferredMajor) const;
    int majorOf(const QString& path) const;
    bool isManaged(const QString& path) const;
    QString runtimeDir(int feature) const;
    QString runtimeExecutable(int feature) const;
    int probeMajorSync(const QString& path, QString* version = nullptr, QString* vendor = nullptr, bool* is64Bit = nullptr) const;
    bool is64BitOf(const QString& path) const;

signals:
    void changed();
    void scanningChanged();
    void downloadingChanged();
    void progressChanged();
    void statusChanged();
    void scanFinished();
    void downloadFinished(bool ok, const QString& path, const QString& error);

private:
    struct Candidate {
        QString path;
        QString source;
        bool is64Bit = true;
    };
    struct Entry {
        QString path;
        QString version;
        int major = 0;
        QString vendor;
        QString source;
        bool is64Bit = true;
    };

    void probeNext();
    void addEntry(const Entry& entry);
    void sortEntries();
    void setScanning(bool value);
    void setDownloading(bool value);
    void setProgress(int value);
    void setStatus(const QString& value);
    void failDownload(const QString& message);
    void startPackageDownload();
    void extractAndInstall();
    void finishDownload(const QString& path);
    void cancelReply();

    static QString normalizePath(const QString& path);

    QNetworkAccessManager m_network;
    QVector<Entry> m_entries;
    QVector<Candidate> m_candidates;
    int m_candidateIndex = 0;
    bool m_scanning = false;
    bool m_rescanQueued = false;

    bool m_downloading = false;
    int m_progress = 0;
    QString m_status;
    int m_downloadFeature = 0;
    JavaCatalogAsset m_asset;
    QString m_archivePath;
    QString m_partPath;
    QStringList m_packageCandidates;
    int m_packageCandidateIndex = 0;
    QNetworkReply* m_reply = nullptr;
    QFile* m_downloadFile = nullptr;
};

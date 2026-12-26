#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

class QNetworkReply;
class QTimer;

/// 陶瓦联机（Terracotta）核心管理：
/// 自动下载并解压官方核心 -> 以 `--hmcl <portFile>` 集成模式启动 -> 通过本机 HTTP API 创建/加入房间并轮询状态。
/// 核心与接口版权归 Terracotta 作者（burningtnt）所有，本项目仅通过其公开 HTTP API 集成。
class TerracottaManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool coreReady READ coreReady NOTIFY coreChanged)
    Q_PROPERTY(QString coreVersion READ coreVersion NOTIFY coreChanged)
    Q_PROPERTY(bool installing READ installing NOTIFY installChanged)
    Q_PROPERTY(int progress READ progress NOTIFY installChanged)
    Q_PROPERTY(QString status READ status NOTIFY installChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap meta READ meta NOTIFY metaChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(bool supported READ supported CONSTANT)
public:
    explicit TerracottaManager(QObject* parent = nullptr);
    ~TerracottaManager() override;

    bool coreReady() const;
    QString coreVersion() const { return m_coreVersion; }
    bool installing() const { return m_installing; }
    int progress() const { return m_progress; }
    QString status() const { return m_status; }
    bool running() const { return m_running; }
    QVariantMap state() const { return m_state; }
    QVariantMap meta() const { return m_meta; }
    QString logText() const { return m_logText; }
    bool supported() const;

    /// 页面打开时刷新本地核心检测结果
    Q_INVOKABLE void refresh();
    /// 一键：核心缺失时自动下载解压，然后启动核心
    Q_INVOKABLE void ensureAndStart();
    /// 启动已下载的核心（不触发下载）
    Q_INVOKABLE void start();
    /// 停止核心（先请求优雅退出，超时后强制结束）
    Q_INVOKABLE void stop();
    /// 以房主身份创建房间（先进入存档并对局域网开放，核心会自动扫描本机端口）
    Q_INVOKABLE void hostRoom(const QString& room, const QString& player, const QString& publicNode = QString());
    /// 以加入方身份加入房间
    Q_INVOKABLE void joinRoom(const QString& room, const QString& player, const QString& publicNode = QString());
    /// 返回待机状态（关闭/离开房间、取消扫描或连接）
    Q_INVOKABLE void leaveRoom();
    Q_INVOKABLE void refreshState();
    Q_INVOKABLE void fetchLog();
    Q_INVOKABLE void openCoreFolder();
    /// 失败后重试（等同 ensureAndStart）
    Q_INVOKABLE void retry();

signals:
    void coreChanged();
    void installChanged();
    void runningChanged();
    void stateChanged();
    void metaChanged();
    void logChanged();
    void errorOccurred(const QString& message);

private:
    void setStatus(const QString& value);
    void setState(const QVariantMap& value);

    QString toolsDir() const;
    QString platformTag() const;
    QString exeSuffix() const;
    QString executableInDir(const QString& dir) const;
    QString coreExecutablePath() const;
    void detectInstalled();

    void beginResolve();
    void startDownload(const QString& version, const QStringList& urls);
    void requestNextMirror();
    void finishDownload(qint64 bytes);
    void abortDownload();
    void failInstall(const QString& message);

    void launchProcess();
    void pollPortFile();
    void onPortReady(quint16 port);
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void clearRunningState();

    QUrl apiUrl(const QString& path, const QUrlQuery& query = {}) const;
    void getStateNow();
    void sendControl(const QString& path, const QUrlQuery& query, const QString& failureMessage);
    void fetchMeta();
    QString readLocalLog() const;
    int readPortFile() const;
    void shutdownProcess();

    QNetworkAccessManager m_network;
    QNetworkReply* m_resolveReply = nullptr;
    QNetworkReply* m_downloadReply = nullptr;
    QNetworkReply* m_stateReply = nullptr;
    QNetworkReply* m_logReply = nullptr;
    QProcess* m_process = nullptr;
    QTimer* m_pollTimer = nullptr;
    QTimer* m_portTimer = nullptr;

    bool m_installing = false;
    int m_progress = 0;
    QString m_status;
    QString m_coreVersion;
    bool m_running = false;
    bool m_stopping = false;
    bool m_attached = false;
    bool m_startAfterInstall = false;
    quint16 m_port = 0;
    int m_portTicks = 0;
    int m_pollFailures = 0;
    int m_lastIndex = -1;
    QVariantMap m_state;
    QVariantMap m_meta;
    QString m_logText;

    QString m_targetVersion;
    QStringList m_attemptUrls;
    int m_attemptIndex = 0;
    QString m_downloadPath;
    QString m_portFile;
    QString m_lastDownloadError;
};

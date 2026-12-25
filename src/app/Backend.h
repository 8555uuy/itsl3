#pragma once
#include "AccountStore.h"
#include "AppPaths.h"
#include "GameLauncher.h"
#include "GameRepair.h"
#include "JavaManager.h"
#include "launch/LaunchHookRegistry.h"
#include "plugins/PluginManager.h"
#include "TerracottaManager.h"
#include "VersionRepository.h"
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSet>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QMap>
#include <functional>
#include <memory>

class QFile;
class QTimer;
class ContentProviderRegistry;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(VersionRepository* repository READ repository CONSTANT)
    Q_PROPERTY(TerracottaManager* terracotta READ terracotta CONSTANT)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountsChanged)
    Q_PROPERTY(QString currentAccountId READ currentAccountId NOTIFY accountsChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString dataRoot READ dataRoot CONSTANT)
    Q_PROPERTY(QVariantList modResults READ modResults NOTIFY modResultsChanged)
    Q_PROPERTY(QVariantMap contentResults READ contentResults NOTIFY contentResultsChanged)
    Q_PROPERTY(bool contentBusy READ contentBusy NOTIFY contentBusyChanged)
    Q_PROPERTY(QString contentStatus READ contentStatus NOTIFY contentStatusChanged)
    Q_PROPERTY(QVariantList contentQueue READ contentQueue NOTIFY contentQueueChanged)
    Q_PROPERTY(QVariantMap contentDetail READ contentDetail NOTIFY contentDetailChanged)
    Q_PROPERTY(QVariantList contentVersions READ contentVersions NOTIFY contentDetailChanged)
    Q_PROPERTY(bool contentDetailBusy READ contentDetailBusy NOTIFY contentDetailChanged)
    Q_PROPERTY(QString contentSource READ contentSource NOTIFY contentSourceChanged)
    Q_PROPERTY(QVariantMap microsoftLogin READ microsoftLogin NOTIFY microsoftLoginChanged)
    Q_PROPERTY(QVariantList javaList READ javaList NOTIFY javaListChanged)
    Q_PROPERTY(bool javaScanning READ javaScanning NOTIFY javaScanningChanged)
    Q_PROPERTY(bool javaDownloading READ javaDownloading NOTIFY javaDownloadingChanged)
    Q_PROPERTY(int javaProgress READ javaProgress NOTIFY javaProgressChanged)
    Q_PROPERTY(QString javaStatus READ javaStatus NOTIFY javaStatusChanged)
    Q_PROPERTY(QString javaSelected READ javaSelected NOTIFY javaListChanged)
    Q_PROPERTY(bool repairRunning READ repairRunning NOTIFY repairChanged)
    Q_PROPERTY(int repairProgress READ repairProgress NOTIFY repairChanged)
    Q_PROPERTY(QString repairStatus READ repairStatus NOTIFY repairChanged)
    Q_PROPERTY(QVariantMap repairReport READ repairReport NOTIFY repairChanged)
    Q_PROPERTY(bool exportRunning READ exportRunning NOTIFY exportChanged)
    Q_PROPERTY(bool backupRunning READ backupRunning NOTIFY backupChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QVariantMap updateInfo READ updateInfo NOTIFY updateChanged)
    Q_PROPERTY(bool updateBusy READ updateBusy NOTIFY updateChanged)
    Q_PROPERTY(bool updateDownloading READ updateDownloading NOTIFY updateChanged)
    Q_PROPERTY(int updateProgress READ updateProgress NOTIFY updateChanged)
    Q_PROPERTY(QString updateStatus READ updateStatus NOTIFY updateChanged)
    Q_PROPERTY(bool updateReady READ updateReady NOTIFY updateChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY updateChanged)
    Q_PROPERTY(bool installSupported READ installSupported CONSTANT)
    Q_PROPERTY(QVariantList announcements READ announcements NOTIFY announcementsChanged)
    Q_PROPERTY(bool announcementsBusy READ announcementsBusy NOTIFY announcementsChanged)
    Q_PROPERTY(bool hasUnreadAnnouncements READ hasUnreadAnnouncements NOTIFY announcementsChanged)
    Q_PROPERTY(QString announcementsStatus READ announcementsStatus NOTIFY announcementsChanged)
    Q_PROPERTY(PluginManager* pluginManager READ pluginManager CONSTANT)
    Q_PROPERTY(QVariantList runningInstanceIds READ runningInstanceIds NOTIFY runningInstancesChanged)
    Q_PROPERTY(bool modUpdatesChecking READ modUpdatesChecking NOTIFY modUpdatesStateChanged)
    Q_PROPERTY(int modUpdatesProgress READ modUpdatesProgress NOTIFY modUpdatesStateChanged)
public:
    PluginManager* pluginManager() { return m_plugins.get(); }
    QVariantList runningInstanceIds() const;
    bool modUpdatesChecking() const { return m_modUpdatesChecking; }
    int modUpdatesProgress() const { return m_modUpdatesProgress; }
    explicit Backend(QObject* parent = nullptr);
    ~Backend() override;
    VersionRepository* repository() { return &m_repository; }
    TerracottaManager* terracotta() { return &m_terracotta; }
    QVariantList accounts() const { return m_accounts.accounts(); }
    QString currentAccountId() const { return m_accounts.currentId(); }
    QString status() const { return m_status; }
    QString dataRoot() const { return AppPaths::dataRoot(); }
    QVariantList modResults() const { return m_modResults; }
    QVariantMap contentResults() const { return m_contentResults; }
    bool contentBusy() const { return m_contentBusy; }
    QString contentStatus() const { return m_contentStatus; }
    QVariantList contentQueue() const { return contentQueueForUi(); }
    Q_INVOKABLE void cancelQueuedContent(int index);
    QVariantMap contentDetail() const { return m_contentDetail; }
    QVariantList contentVersions() const { return m_contentVersions; }
    bool contentDetailBusy() const { return m_contentDetailBusy; }
    QString contentSource() const { return m_contentSource; }
    QVariantMap microsoftLogin() const { return m_msState; }
    QVariantList javaList() const { return m_java.list(); }
    bool javaScanning() const { return m_java.scanning(); }
    bool javaDownloading() const { return m_java.downloading(); }
    int javaProgress() const { return m_java.progress(); }
    QString javaStatus() const { return m_java.status(); }
    QString javaSelected() const { return setting("launch/javaPath", QString()).toString().trimmed(); }
    bool repairRunning() const { return m_repair.running(); }
    int repairProgress() const { return m_repair.progress(); }
    QString repairStatus() const { return m_repair.status(); }
    QVariantMap repairReport() const { return m_repair.report(); }
    bool exportRunning() const { return m_exportRunning; }
    bool backupRunning() const { return m_backupRunning; }
    QString appVersion() const;
    QVariantMap updateInfo() const { return m_updateInfo; }
    bool updateBusy() const { return m_updateBusy; }
    bool updateDownloading() const { return m_updateDownloading; }
    int updateProgress() const { return m_updateProgress; }
    QString updateStatus() const { return m_updateStatus; }
    bool updateReady() const { return m_updateReady; }
    bool updateAvailable() const { return m_updateInfo.value("available", false).toBool(); }
    bool installSupported() const;
    QVariantList announcements() const { return m_announcements; }
    bool announcementsBusy() const { return m_announcementsBusy; }
    bool hasUnreadAnnouncements() const;
    QString announcementsStatus() const { return m_announcementsStatus; }

    Q_INVOKABLE QVariant setting(const QString& key, const QVariant& fallback = {}) const;
    Q_INVOKABLE void setSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE bool setWallpaper(const QString& path);
    Q_INVOKABLE void clearWallpaper();
    Q_INVOKABLE QVariantList instanceMods(const QString& id);
    Q_INVOKABLE bool setModEnabled(const QString& id, const QString& fileName, bool enabled);
    Q_INVOKABLE bool deleteInstanceMod(const QString& id, const QString& fileName);
    Q_INVOKABLE bool openInstanceModsDir(const QString& id);
    Q_INVOKABLE QVariantList instanceWorlds(const QString& id);
    Q_INVOKABLE bool deleteWorld(const QString& id, const QString& worldName);
    Q_INVOKABLE QVariantList instanceScreenshots(const QString& id);
    Q_INVOKABLE bool deleteScreenshot(const QString& id, const QString& fileName);
    Q_INVOKABLE bool openInstanceSubDir(const QString& id, const QString& sub);
    Q_INVOKABLE bool openScreenshotFile(const QString& id, const QString& fileName);
    Q_INVOKABLE QVariantMap instanceGameOptions(const QString& id);
    Q_INVOKABLE bool saveInstanceGameOptions(const QString& id, const QVariantMap& options);
    Q_INVOKABLE void addOfflineAccount(const QString& name);
    Q_INVOKABLE void selectAccount(const QString& id);
    Q_INVOKABLE void removeAccount(const QString& id);
    Q_INVOKABLE void authenticateExternal(const QString& server, const QString& username,
                                          const QString& password, const QString& authlibPath);
    // 微软正版登录（OAuth 设备码流程）
    Q_INVOKABLE void startMicrosoftLogin();
    Q_INVOKABLE void cancelMicrosoftLogin();
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void notify(const QString& message, bool error);
    // 错误通知上的操作按钮：openLogs=打开日志文件夹，retryInstall/retryRepair/retryBackup=重试对应任务
    Q_INVOKABLE void runNoticeAction(const QString& actionId);
    // 任务中心：聚合安装下载 / 修复 / 备份 / Java / 更新任务的统一视图
    Q_PROPERTY(QVariantList tasksCenter READ tasksCenter NOTIFY tasksCenterChanged)
    Q_INVOKABLE QVariantList tasksCenter();
    Q_INVOKABLE QString instanceDir(const QString& id) const;
    // 实例图标（规则与资源对齐 PCL2）
    Q_INVOKABLE QVariantList instanceIconOptions() const;
    Q_INVOKABLE bool setInstanceIcon(const QString& id, const QString& key, const QString& filePath);
    Q_INVOKABLE void launch(const QString& versionId);
    Q_INVOKABLE int recommendedJava(const QString& version) const;
    Q_INVOKABLE QString scanJava() const;
    // Java 运行时管理
    Q_INVOKABLE void rescanJava();
    Q_INVOKABLE void downloadJava(int feature);
    Q_INVOKABLE void selectJava(const QString& path);
    Q_INVOKABLE QVariantList diagnose(const QString& log) const;
    Q_INVOKABLE void searchMods(const QString& query);
    Q_INVOKABLE void openFeedback(const QString& title, const QString& type,
                                  const QString& description, const QString& steps, bool includeEnvironment);
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void openDataFolder();
    Q_INVOKABLE QString readTextFile(const QString& path) const;
    Q_INVOKABLE QString readLatestLog() const;

    // 实例设置（覆盖全局 Java / 内存 / 分辨率 / 启动账户及高级启动参数）
    Q_INVOKABLE QVariantMap instanceConfig(const QString& id) const;
    Q_INVOKABLE bool saveInstanceConfig(const QString& id, const QString& name, const QString& javaPath,
                                        int memoryMb, int width, int height, const QString& accountId = {});
    Q_INVOKABLE bool saveInstanceExtras(const QString& id, const QVariantMap& values);
    Q_INVOKABLE QVariantMap previewLaunchCommand(const QString& versionId);
    Q_INVOKABLE bool exportLaunchScript(const QString& versionId, const QString& outputDir);
    Q_INVOKABLE bool isInstanceRunning(const QString& id) const;
    Q_INVOKABLE void terminateInstance(const QString& id);
    Q_INVOKABLE void openLocalFile(const QString& path);
    // 导入本地整合包文件（.mrpack / CurseForge zip / HMCL / MultiMC / MCBBS）
    Q_INVOKABLE void importModpackFile(const QString& localPath);
    Q_INVOKABLE QVariantList exportPackItems(const QString& id) const;
    Q_INVOKABLE bool exportModpack(const QString& id, const QString& outputDir, const QString& packName,
                                   const QString& packVersion, const QVariantMap& options);
    // 实例备份与恢复（存档 / 配置 / Mod；zip 可拷到其他电脑迁移）
    Q_INVOKABLE QVariantList instanceBackups(const QString& id) const;
    Q_INVOKABLE bool createInstanceBackup(const QString& id, const QString& label = {});
    Q_INVOKABLE bool restoreInstanceBackup(const QString& id, const QString& zipPath);
    Q_INVOKABLE bool deleteInstanceBackup(const QString& id, const QString& fileName);
    // 导入已有游戏实例（官方启动器 / 其他启动器的 .minecraft 目录）
    // link=true 时仅登记版本、不复制游戏内容，存档 / Mod 等直接使用原目录（PCL2 "添加已有文件夹"式）
    Q_INVOKABLE QVariantList scanExternalGames(const QString& gameRoot) const;
    Q_INVOKABLE bool importExternalGame(const QString& versionDir, const QString& gameRoot, bool link = false);
    Q_INVOKABLE bool isExternalInstance(const QString& id) const;
    Q_INVOKABLE QString externalRunDir(const QString& id) const;
    // 版本管理（重命名 / 复制 / 删除 / 收藏）与文件修复
    Q_INVOKABLE QString renameInstance(const QString& id, const QString& newId);
    Q_INVOKABLE QString copyInstance(const QString& id);
    Q_INVOKABLE bool deleteInstance(const QString& id);
    Q_INVOKABLE void toggleFavorite(const QString& id);
    // Mod 管理增强
    Q_INVOKABLE void scanInstanceMods(const QString& id);
    Q_INVOKABLE QVariantList cachedInstanceMods(const QString& id) const;
    Q_INVOKABLE void checkModUpdates(const QString& id);
    Q_INVOKABLE void updateInstanceMods(const QString& id, const QStringList& files = QStringList());
    Q_INVOKABLE QVariantMap modUpdatesFor(const QString& id) const;
    Q_INVOKABLE bool setModsEnabledBatch(const QString& id, const QStringList& files, bool enabled);
    Q_INVOKABLE int deleteInstanceModsBatch(const QString& id, const QStringList& files);
    Q_INVOKABLE int installLocalModFiles(const QString& id, const QStringList& paths);
    Q_INVOKABLE void repairInstance(const QString& id);
    Q_INVOKABLE void dismissRepair();

    // 数据目录
    Q_INVOKABLE QString instanceSummary(const QString& id) const;
    Q_INVOKABLE void setCustomDataRoot(const QString& path);
    Q_INVOKABLE QString customDataRoot() const;
    Q_INVOKABLE QString defaultDataRoot() const;

    // 下载中心（Mod / 光影 / 整合包）
    Q_INVOKABLE void searchContent(const QString& kind, const QString& query);
    // source 指定优先搜索源（"modrinth" / "curseforge"）；若 query 是 CF 链接/cf:/数字ID 则仍自动走 CF 直链解析
    Q_INVOKABLE void searchContentFrom(const QString& kind, const QString& query, const QString& source);
    // 供后续插件管理器注册的启动钩子入口（生命周期与 Backend 一致）
    LaunchHookRegistry* launchHooks() { return &m_launchHooks; }
    Q_INVOKABLE void installMod(const QString& projectId, const QString& title, const QString& instanceId,
                                const QString& source);
    Q_INVOKABLE void installShader(const QString& projectId, const QString& title, const QString& instanceId,
                                   const QString& source);
    Q_INVOKABLE void installModpack(const QString& projectId, const QString& title, const QString& slug,
                                    const QString& source);
    Q_INVOKABLE void openContentDetail(const QString& kind, const QString& projectId, const QString& source);
    Q_INVOKABLE void closeContentDetail();
    Q_INVOKABLE void installContentVersion(const QString& kind, const QString& projectId,
                                           const QString& versionId, const QString& title,
                                           const QString& instanceId, const QString& source);
    Q_INVOKABLE QString instanceGameVersion(const QString& id) const;
    Q_INVOKABLE QString instanceLoader(const QString& id) const;

    // 自动更新与公告
    Q_INVOKABLE void checkForUpdates(bool manual);
    Q_INVOKABLE void downloadUpdate();
    Q_INVOKABLE void cancelUpdateDownload();
    Q_INVOKABLE void installUpdate();
    Q_INVOKABLE void dismissUpdate();
    Q_INVOKABLE void openReleasePage();
    Q_INVOKABLE void showUpdateDialog();
    Q_INVOKABLE void checkAnnouncements(bool manual, bool openAfter);
    Q_INVOKABLE void showAnnouncements();
    Q_INVOKABLE void markAnnouncementsSeen();
    Q_INVOKABLE void hideAnnouncement(const QString& id);

signals:
    void accountsChanged();
    void statusChanged();
    void settingsChanged();
    void modResultsChanged();
    void contentResultsChanged();
    void contentSourceChanged();
    void contentBusyChanged();
    void contentStatusChanged();
    void contentQueueChanged();
    void contentDetailChanged();
    void microsoftLoginChanged();
    void javaListChanged();
    void javaScanningChanged();
    void javaDownloadingChanged();
    void javaProgressChanged();
    void javaStatusChanged();
    void repairChanged();
    void updateChanged();
    void announcementsChanged();
    void updateDialogRequested();
    void announcementDialogRequested();
    void notice(const QString& message, bool error);
    // 可操作错误通知：actions 为 [{id, label}]，QML toast 显示按钮并回调 runNoticeAction
    void actionNotice(const QString& message, bool error, const QVariantList& actions);
    // 任务中心聚合列表变化（节流后发射）
    void tasksCenterChanged();
    void exportChanged();
    void backupChanged();
    void runningInstancesChanged();
    void gameCrashReported(const QVariantMap& report);
    void minimizeWindowRequested();
    void instanceModsChanged(const QString& instanceId);
    void modUpdatesChanged(const QString& instanceId);
    void modUpdatesStateChanged();

private:
    struct ContentTarget {
        QString kind;       // "mod" | "shader"
        QString source;     // "modrinth" | "curseforge"
        QString instanceId;
        QString gameVersion;
        QString loader;
        QString title;
    };
    struct QueuedContent {
        QString kind;       // "mod" | "shader" | "contentVersion" | "modpack"
        QString projectId;
        QString versionId;
        QString title;
        QString instanceId;
        QString slug;
        QString source;     // "modrinth" | "curseforge"
    };
    struct InstanceInfo {
        QString gameVersion;
        QString loader;
    };
    struct PackTask {
        bool active = false;
        QString stage;
        QString projectId;
        QString title;
        QString slug;
        QString packId;
        QString displayName;
        QString gameVersion;
        QString loaderKind;
        QString loaderVersion;
        QString packSource;    // "modrinth" | "curseforge"
        QString mrpackPath;
        QString extractDir;
        QString overridesDir;
        QString clientOverridesDir;
        QString iconCachePath;
        QString iconUrl;
        QJsonArray files;
        bool manifestResolved = false;
        QString packRootDir;
        QString jvmArgsFromPack;
        int fileIndex = 0;
        int downloadedFiles = 0;
    };

    using MsAuthDone = std::function<void(bool, const QString&, const QJsonObject&)>;
    void setStatus(const QString& value);
    void prefetchAvatars();
    void requestAuth(const QByteArray& method, const QUrl& url, const QByteArray& body,
                     const QList<QPair<QByteArray, QByteArray>>& headers,
                     std::function<void(const QJsonObject&, int, const QString&)> done);
    void setMicrosoftState(const QVariantMap& state);
    void finishMicrosoftError(const QString& message);
    void pollMicrosoftToken();
    void refreshMicrosoftAccount(const QString& accountId, MsAuthDone done);
    void msStepXbox(const QString& msAccess, const QString& msRefresh, const QString& existingId,
                    int generation, bool interactive, MsAuthDone done);
    void msStepXsts(const QString& xblToken, const QString& uhs, const QString& msRefresh,
                    const QString& existingId, int generation, bool interactive, MsAuthDone done);
    void msStepMcLogin(const QString& xstsToken, const QString& uhs, const QString& msRefresh,
                       const QString& existingId, int generation, bool interactive, MsAuthDone done);
    void msStepProfile(const QString& mcToken, const QString& msRefresh, qint64 expiresIn,
                       const QString& existingId, int generation, bool interactive, MsAuthDone done);
    void launchWithAccount(const QString& versionId, const QJsonObject& account);
    void onPreLaunchCheckFinished(bool success, const QString& message);
    bool instanceExists(const QString& id) const;
    // 实例的游戏运行目录：外部引用实例返回原目录，普通实例返回数据目录下的实例目录
    QString instanceRunDir(const QString& id) const;
    // 记录最近失败任务，供错误通知上的"重试"按钮回调
    QString m_lastFailedKind;   // install / repair / backup / launch
    QString m_lastFailedId;
    QString m_lastFailedLabel;
    QString m_lastFailedMessage;
    QTimer* m_tasksTimer = nullptr; // 任务中心刷新节流
    void markTasksCenterDirty();
    void emitErrorWithActions(const QString& message, const QString& kind,
                              const QString& id = QString(), const QString& label = QString());
    QStringList dependentInstances(const QString& id) const;
    InstanceInfo instanceInfo(const QString& instanceId) const;
    void searchContentInternal(const QString& kind, const QString& query);
    // CurseForge 免 Key 通道（cfwidget 解析项目链接 / slug / 数字 ID；供安装侧与查询 provider 共用）
    void cfWidgetRequest(const QString& kind, const QString& projectRef,
                         std::function<void(const QJsonDocument&, const QString&)> done, int attempt = 0);
    void requestCurseforgeApi(const QString& officialUrl,
                              std::function<void(const QJsonDocument&, const QString&)> done);
    void installCurseforgeViaWidget(const QString& projectId, const QString& forcedVersionId,
                                    const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                    std::function<void(bool, const QString&)> done);
    void installCurseforgeDependencies(const QStringList& depIds, int index,
                                       const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                       std::function<void(bool, const QString&)> done);
    void installContentProjectCurseforge(const QString& projectId, const QString& forcedVersionId,
                                         const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                         std::function<void(bool, const QString&)> done);
    void downloadContentFileCurseforge(const QJsonObject& file, const ContentTarget& target,
                                       std::function<void(bool, const QString&)> done);
    void installModpackCurseforge(const QString& projectId, const QString& title, const QString& slug);
    void setupPackFromManifest(const QString& title, const QString& projectId);
    void resolvePackManifestFiles();
    void setContentBusy(bool value);
    void setContentStatus(const QString& value);
    void startContentTask(const QString& status);
    void finishContentTask(bool ok, const QString& message);
    void enqueueContent(const QueuedContent& item);
    void startQueuedContent();
    void dispatchContent(const QueuedContent& item);
    QVariantList contentQueueForUi() const;
    void requestJson(const QString& url, std::function<void(const QJsonDocument&, const QString&)> done);
    QStringList urlCandidates(const QString& officialUrl) const;
    void requestJsonUrls(const QStringList& urls, int index,
                         std::function<void(const QJsonDocument&, const QString&)> done);
    void downloadFile(const QString& url, const QString& target, const QString& sha1,
                      std::function<void(bool, const QString&)> done);
    void downloadFileUrls(const QStringList& urls, int index, const QString& target, const QString& sha1,
                          std::function<void(bool, const QString&)> done);
    void installContentProject(const QString& projectId, const QString& forcedVersionId,
                               const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                               std::function<void(bool, const QString&)> done);
    void installContentDependencies(const QVector<QPair<QString, QString>>& deps, int index,
                                    const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                    std::function<void(bool, const QString&)> done);
    void downloadContentFile(const QJsonObject& version, const ContentTarget& target,
                             std::function<void(bool, const QString&)> done);
    void resolveVersionUrl(const QString& gameVersion,
                           std::function<void(const QString&, const QString&)> done);
    void onRepositoryInstallFinished(bool success, const QString& message);
    void setupPackFromIndex(const QString& title, const QString& projectId);
    void createPackVersionAndFiles();
    void downloadNextPackFile();
    void finishPack(bool success, const QString& message);
    void capturePackIcon(const QString& packRoot);
    void applyPackIcon(const QString& instanceId, const QString& iconCachePath, const QString& iconUrl);
    QStringList feedUrls(const QString& file) const;
    bool feedAllowsInsecure() const;
    bool extractUpdatePackage(const QString& zipPath, const QString& version, QString* error);
    void fetchFeedUrl(const QStringList& urls, int index, const QString& firstError,
                      std::function<void(bool, const QByteArray&, const QString&)> done);
    QStringList settingIdList(const QString& key) const;
    void saveSettingIdList(const QString& key, const QStringList& ids);
    QString loaderVersionFor(const QString& instanceId, const QString& loader) const;
    LaunchBuildSpec buildLaunchSpec(const QString& versionId, const QJsonObject& account,
                                    const QString& javaPath, int javaMajor) const;
    void resolveJavaRequirement(const QString& versionId, int* minMajor, int* maxMajor,
                                int* preferredMajor, int* downloadFeature, QString* desc) const;
    void startPreLaunchCommandThen(const QString& versionId, const QString& command, bool wait, std::function<void()> next);
    void handleGameExited(const QString& versionId, int exitCode, bool crashed, const QString& logPath);
    void loadLocalModpackFromZip();
    bool exportLegacyMcbbsPack(const QString& id, const QString& outputDir, const QString& packName,
                               const QString& packVersion, const QVariantMap& options);
    bool m_modUpdatesChecking = false;
    int m_modUpdatesProgress = 0;
    QHash<QString, QVariantMap> m_modUpdatesByInstance; // instanceId -> (fileName -> updateInfo map)
    QMap<QString, QVariantList> m_modListCache;
    QHash<QString, int> m_modScanGenerations;

    AccountStore m_accounts;
    VersionRepository m_repository;
    LaunchHookRegistry m_launchHooks;
    GameLauncher m_launcher;
    JavaManager m_java;
    TerracottaManager m_terracotta;
    GameRepair m_repair;
    bool m_exportRunning = false;
    bool m_backupRunning = false;
    QNetworkAccessManager m_network;
    std::unique_ptr<ContentProviderRegistry> m_contentProviders;
    QString m_status = "itsl3 已就绪";
    QVariantList m_modResults;
    QVariantMap m_contentResults;
    QString m_contentSource = "modrinth";
    bool m_contentBusy = false;
    QString m_contentStatus;
    QVector<QueuedContent> m_contentQueue;
    PackTask m_pack;
    QVariantMap m_contentDetail;
    QVariantList m_contentVersions;
    bool m_contentDetailBusy = false;
    int m_contentDetailGeneration = 0;
    int m_searchGeneration = 0;
    int m_contentDetailPending = 0;
    QSet<QString> m_avatarFetched;
    QSet<QString> m_avatarPending;
    QVariantMap m_msState;
    QString m_msDeviceCode;
    int m_msInterval = 5;
    qint64 m_msExpiresAt = 0;
    int m_msGeneration = 0;
    QTimer* m_msTimer = nullptr;
    QString m_pendingLaunchVersionId;
    QString m_lastAttemptedLaunchId;
    QString m_waitScanVersionId;
    // 启动前自动文件完整性检查（PCL2 式）：检查完成后自动继续启动
    bool m_fileCheckPending = false;
    bool m_skipFileCheck = false;
    QString m_fileCheckVersion;

    // 自动更新
    QVariantMap m_updateInfo;
    bool m_updateBusy = false;
    bool m_updateDownloading = false;
    bool m_updateCancelRequested = false;
    int m_updateProgress = 0;
    QString m_updateStatus;
    bool m_updateReady = false;
    int m_updateGeneration = 0;
    int m_announcementsGeneration = 0;
    QString m_updateStagingRoot;
    QString m_updateZipPath;
    QFile* m_updateFile = nullptr;
    QObject* m_updateReply = nullptr;
    QString m_promptedUpdateVersion;
    QTimer* m_updateTimer = nullptr;
    std::unique_ptr<PluginManager> m_plugins;

    // 公告
    QVariantList m_announcements;
    bool m_announcementsBusy = false;
    QString m_announcementsStatus;
};

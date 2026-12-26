#include "Backend.h"
#include "content/ContentProviderRegistry.h"
#include "content/CurseForgeContentProvider.h"
#include "content/CurseForgeSupport.h"
#include "content/ModrinthContentProvider.h"
#include "InstanceFiles.h"
#include "InstanceIcon.h"
#include "plugins/PluginManager.h"
#include "UpdateFeed.h"
#include "VersionJson.h"
#include "mods/ModMetadata.h"
#include "itsl3/JavaRequirement.h"
#include "itsl3/LevelDat.h"
#include "itsl3/AppVersion.h"
#include "itsl3/CrashDoctor.h"
#include "itsl3/DownloadSource.h"
#include "itsl3/JavaRecommendation.h"
#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include <QCoreApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QImage>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QStringList>
#include <QTextDocument>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

QString cachedProjectIconUrl(const QVariantMap& resultsByKind, const QString& projectId);

} // namespace

namespace {
const char* kUserAgent = "itsl3/1.2.2 (https://github.com/8555uuy/itsl3)";
const char* kRepoReleasesUrl = "https://github.com/8555uuy/itsl3/releases";

QString sanitizeFileName(const QString& raw) {
    QString name = QFileInfo(raw).fileName();
    name.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_");
    name = name.trimmed();
    if (name.isEmpty() || name == "." || name == "..") return "file";
    return name;
}

QString sanitizeInstanceId(const QString& raw) {
    QString out;
    for (const QChar ch : raw.trimmed().toLower()) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') out += ch;
        else if (!out.endsWith('-')) out += '-';
    }
    while (out.startsWith('-')) out.remove(0, 1);
    while (out.endsWith('-')) out.chop(1);
    if (out.isEmpty()) out = "modpack";
    return out.left(48);
}

QString fileErrorText(const QString& action, const QString& path, const QString& detail) {
    const QStorageInfo info(QFileInfo(path).absolutePath());
    const QString space = info.isValid() ? QString("，该磁盘剩余 %1 MiB").arg(info.bytesAvailable() / (1024 * 1024)) : QString();
    return action + "：" + path + (detail.isEmpty() ? QString() : "（" + detail + "）") + space;
}

QJsonObject pickContentVersion(const QJsonArray& versions, const QString& game, const QString& loader, bool requireLoader) {
    // NeoForge 1.20.1 就是 Forge 47.x，可用 Forge Mod；其余 NeoForge 版本用 neoforge 标签
    const QString effectiveLoader = (loader == "neoforge" && game == "1.20.1") ? "forge" : loader;
    QJsonObject fallback;
    for (const auto& value : versions) {
        const auto version = value.toObject();
        bool gameOk = false;
        for (const auto& g : version.value("game_versions").toArray()) {
            if (g.toString() == game) {
                gameOk = true;
                break;
            }
        }
        if (!gameOk) continue;
        if (requireLoader) {
            bool loaderOk = false;
            for (const auto& l : version.value("loaders").toArray()) {
                const QString name = l.toString().toLower();
                if (name == effectiveLoader || (effectiveLoader == "quilt" && name == "fabric")) {
                    loaderOk = true;
                    break;
                }
            }
            if (!loaderOk) continue;
        }
        if (version.value("version_type").toString() == "release") return version;
        if (fallback.isEmpty()) fallback = version;
    }
    return fallback;
}

// CurseForge 数据归一化辅助函数已移至 content/CurseForgeSupport.cpp，供安装侧与查询 provider 共用。

const char* kMsClientId = "c36a9fb6-4f2a-41ff-90bd-ae7cc92031eb";
const char* kMsScope = "XboxLive.signin offline_access";
const char* kMsDeviceCodeUrl = "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode";
const char* kMsTokenUrl = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";

QList<QPair<QByteArray, QByteArray>> formHeaders() {
    return {{"Content-Type", "application/x-www-form-urlencoded"}, {"Accept", "application/json"}};
}

QList<QPair<QByteArray, QByteArray>> jsonHeaders() {
    return {{"Content-Type", "application/json"}, {"Accept", "application/json"}};
}

QByteArray formEncode(const QList<QPair<QByteArray, QByteArray>>& pairs) {
    QByteArray out;
    for (const auto& pair : pairs) {
        if (!out.isEmpty()) out += '&';
        // application/x-www-form-urlencoded：空格编码为 +
        out += pair.first.toPercentEncoding() + '=' + pair.second.toPercentEncoding().replace("%20", "+");
    }
    return out;
}

QString xuiUhs(const QJsonObject& json) {
    const auto xui = json.value("DisplayClaims").toObject().value("xui").toArray();
    return xui.isEmpty() ? QString() : xui.first().toObject().value("uhs").toString();
}

QString xboxErrorText(qint64 xerr) {
    switch (xerr) {
    case 2148916233LL: return "该微软账号还没有 Xbox 档案，请先登录 xbox.com 创建";
    case 2148916235LL: return "该微软账号所在地区无法使用 Xbox Live";
    case 2148916236LL:
    case 2148916237LL: return "该微软账号需要完成成人验证后才能登录";
    case 2148916238LL: return "该微软账号是未成年人账号，需要加入微软家庭组后才能登录";
    default: return {};
    }
}

int copyDirectory(const QString& from, const QString& to) {
    if (from.isEmpty() || !QDir(from).exists()) return 0;
    int count = 0;
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString source = it.next();
        const QString relative = QDir(from).relativeFilePath(source);
        const QString target = to + "/" + relative;
        QDir().mkpath(QFileInfo(target).absolutePath());
        QFile::remove(target);
        if (QFile::copy(source, target)) ++count;
    }
    return count;
}

qint64 availablePhysicalMemoryMb() {
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status)) return static_cast<qint64>(status.ullAvailPhys / (1024 * 1024));
    return -1;
#else
    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (meminfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!meminfo.atEnd()) {
            const QString line = QString::fromLatin1(meminfo.readLine());
            if (line.startsWith(QStringLiteral("MemAvailable:"))) {
                const auto parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
                if (parts.size() >= 2) return parts[1].toLongLong() / 1024;
            }
        }
    }
    return -1;
#endif
}

QString fileHashHex(const QString& path, QCryptographicHash::Algorithm algo) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(algo);
    while (!file.atEnd()) hash.addData(file.read(1024 * 1024));
    return QString::fromLatin1(hash.result().toHex());
}

// 在 zip 解压根目录（或单层子目录）中寻找包含指定标志文件的根目录
QString locateModpackRoot(const QString& extractDir, const QStringList& markers) {
    auto hasMarker = [](const QString& dir, const QStringList& names) {
        for (const QString& n : names) {
            if (QFileInfo::exists(dir + QLatin1Char('/') + n)) return true;
        }
        return false;
    };
    if (hasMarker(extractDir, markers)) return extractDir;
    const QDir top(extractDir);
    const auto subDirs = top.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& sub : subDirs) {
        if (hasMarker(extractDir + QLatin1Char('/') + sub, markers))
            return extractDir + QLatin1Char('/') + sub;
    }
    return extractDir;
}

bool hasAnyOf(const QString& text, const QString& chars) {
    for (const QChar c : text) if (chars.contains(c) || c.isSpace()) return true;
    return false;
}

QString quoteBatArg(const QString& arg) {
    if (hasAnyOf(arg, QStringLiteral("&|<>^\"()")))
        return QLatin1Char('"') + QString(arg).replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"');
    return arg;
}

QString quoteShArg(const QString& arg) {
    if (hasAnyOf(arg, QStringLiteral("\"'$`\\"))) {
        QString out = QStringLiteral("'");
        for (const QChar c : arg) out += (c == QLatin1Char('\'')) ? QStringLiteral("'\\''") : QString(c);
        return out + QLatin1Char('\'');
    }
    return arg;
}

QString readLogTail(const QString& path, qint64 maxBytes) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (file.size() > maxBytes) file.seek(file.size() - maxBytes);
    return QString::fromUtf8(file.readAll());
}
} // namespace

Backend::~Backend() {
    m_launcher.detachAll();
}

Backend::Backend(QObject* parent) : QObject(parent) {
    AppPaths::ensureDirectories();
    m_contentSource = setting("download/contentSource", QString("modrinth")).toString() == "curseforge"
                          ? QStringLiteral("curseforge") : QStringLiteral("modrinth");
    // 注册内置内容源；后续外部插件通过同一注册表扩展
    m_contentProviders = std::make_unique<ContentProviderRegistry>();
    ContentHostServices providerServices;
    providerServices.getMirroredJson = [this](const QString& url, ContentJsonCallback done) {
        requestJsonUrls(urlCandidates(url), 0, done);
    };
    providerServices.getCfWidget = [this](const QString& kind, const QString& ref, ContentJsonCallback done) {
        cfWidgetRequest(kind, ref, done);
    };
    providerServices.getCfApiJson = [this](const QString& url, ContentJsonCallback done) {
        requestCurseforgeApi(url, done);
    };
    m_launcher.setHookRegistry(&m_launchHooks);
    m_contentProviders->registerProvider(std::make_unique<ModrinthContentProvider>(providerServices));
    m_contentProviders->registerProvider(std::make_unique<CurseForgeContentProvider>(providerServices));
    connect(&m_repository, &VersionRepository::statusChanged, this, [this]() { setStatus(m_repository.status()); });
    connect(&m_repository, &VersionRepository::installFinished, this, [this](bool success, const QString& message) {
        if (success) {
            if (m_lastFailedKind == "install") { m_lastFailedKind.clear(); m_lastFailedMessage.clear(); }
            emit notice(message, false);
        } else {
            emitErrorWithActions(message, "install");
        }
        markTasksCenterDirty();
        onRepositoryInstallFinished(success, message);
    });
    connect(&m_repository, &VersionRepository::busyChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_repository, &VersionRepository::progressChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_repository, &VersionRepository::statusChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_java, &JavaManager::downloadingChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_java, &JavaManager::progressChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_java, &JavaManager::statusChanged, this, &Backend::markTasksCenterDirty);
    connect(this, &Backend::updateChanged, this, &Backend::markTasksCenterDirty);
    connect(this, &Backend::backupChanged, this, &Backend::markTasksCenterDirty);
    connect(this, &Backend::repairChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_terracotta, &TerracottaManager::errorOccurred, this, [this](const QString& message) {
        emitErrorWithActions(message, "terracotta");
    });
    connect(&m_terracotta, &TerracottaManager::installChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_terracotta, &TerracottaManager::runningChanged, this, [this]() {
        markTasksCenterDirty();
        if (m_terracotta.running()) {
            if (m_lastFailedKind == "terracotta") { m_lastFailedKind.clear(); m_lastFailedMessage.clear(); }
            emit notice("陶瓦联机核心已启动，可以创建房间或输入房间码加入了", false);
        }
    });
    connect(&m_launcher, &GameLauncher::gameStarted, this, [this](const QString& id, const QString& log) {
        setStatus(id + " 运行中");
        emit runningInstancesChanged();
        markTasksCenterDirty();
        const QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
        const bool minimize = ini.contains("launch/minimizeOnStart")
                                  ? ini.value("launch/minimizeOnStart").toBool()
                                  : setting("launch/minimizeOnStart", false).toBool();
        if (minimize) emit minimizeWindowRequested();
        if (m_plugins) {
            m_plugins->publishEvent(QStringLiteral("instance.launched"), QVariantMap{
                {QStringLiteral("instanceId"), id}, {QStringLiteral("logPath"), log},
            });
        }
    });
    connect(&m_launcher, &GameLauncher::gameExited, this, &Backend::handleGameExited);
    connect(&m_launcher, &GameLauncher::runningChanged, this, [this]() {
        emit runningInstancesChanged();
        markTasksCenterDirty();
    });
    connect(&m_launcher, &GameLauncher::startFailed, this, [this](const QString& message) {
        setStatus(message);
        emitErrorWithActions(message, "launch", m_lastAttemptedLaunchId);
    });
    PluginHostServices pluginServices;
    pluginServices.appVersion = appVersion();
    pluginServices.settingsFilePath = AppPaths::settingsFile();
    pluginServices.listInstances = [this]() -> QVariantList {
        QVariantList result;
        const QVariantList installed = m_repository.installed();
        for (const QVariant& item : installed) {
            const QVariantMap map = item.toMap();
            const QString id = map.value(QStringLiteral("id")).toString();
            result.append(QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("name"), map.value(QStringLiteral("name"), id)},
                {QStringLiteral("gameVersion"), instanceGameVersion(id)},
                {QStringLiteral("loader"), instanceLoader(id)},
                {QStringLiteral("favorite"), map.value(QStringLiteral("favorite"), false)},
            });
        }
        return result;
    };
    pluginServices.instanceRunDir = [this](const QString& id) -> QString {
        return instanceRunDir(id);
    };
    pluginServices.javaForGameVersion = [this](const QString& gameVersion) -> QString {
        const int feature = gameVersion.isEmpty() ? recommendedJava({})
                                                  : itsl3::JavaRecommendation::featureForGameVersion(gameVersion.toStdString());
        const QString best = m_java.bestPathFor(feature);
        return best.isEmpty() ? QStandardPaths::findExecutable("java") : best;
    };
    pluginServices.launchInstance = [this](const QString& id) {
        launch(id);
        return true;
    };
    pluginServices.currentAccountName = [this]() {
        const QString currentId = currentAccountId();
        const QVariantList list = m_accounts.accounts();
        for (const QVariant& v : list) {
            const QVariantMap map = v.toMap();
            if (map.value(QStringLiteral("id")).toString() == currentId)
                return map.value(QStringLiteral("name")).toString();
        }
        return list.isEmpty() ? QString() : list.first().toMap().value(QStringLiteral("name")).toString();
    };
    pluginServices.launchHooks = &m_launchHooks;
    pluginServices.isInstanceRunning = [this](const QString& id) { return isInstanceRunning(id); };
    pluginServices.terminateInstance = [this](const QString& id) { terminateInstance(id); };
    pluginServices.openInstanceDir = [this](const QString& id, const QString& sub) -> bool {
        if (!instanceExists(id)) return false;
        if (!sub.trimmed().isEmpty()) return openInstanceSubDir(id, sub.trimmed());
        const QString dir = instanceRunDir(id);
        QDir().mkpath(dir);
        return QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    };
    pluginServices.listMods = [this](const QString& id) { return instanceMods(id); };
    pluginServices.setModEnabled = [this](const QString& id, const QString& fileName, bool enabled) {
        return setModEnabled(id, fileName, enabled);
    };
    pluginServices.openModsDir = [this](const QString& id) { return openInstanceModsDir(id); };
    pluginServices.listAccounts = [this]() -> QVariantList {
        QVariantList out;
        const QVariantList list = m_accounts.accounts();
        const QString cur = currentAccountId();
        for (const QVariant& v : list) {
            const QVariantMap m = v.toMap();
            const QString id = m.value(QStringLiteral("id")).toString();
            out.append(QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("name"), m.value(QStringLiteral("name")).toString()},
                {QStringLiteral("type"), m.value(QStringLiteral("type")).toString()},
                {QStringLiteral("current"), id == cur},
            });
        }
        return out;
    };
    pluginServices.selectAccount = [this](const QString& id) -> bool {
        const QVariantList list = m_accounts.accounts();
        for (const QVariant& v : list) {
            if (v.toMap().value(QStringLiteral("id")).toString() == id) {
                selectAccount(id);
                return true;
            }
        }
        return false;
    };
    m_plugins = std::make_unique<PluginManager>(AppPaths::dataRoot() + QStringLiteral("/plugins"), pluginServices, this);
    connect(&m_launcher, &GameLauncher::gameExited, this,
            [this](const QString& id, int exitCode, bool crashed, const QString& logPath) {
                m_plugins->publishEvent(QStringLiteral("instance.exited"), QVariantMap{
                    {QStringLiteral("instanceId"), id}, {QStringLiteral("exitCode"), exitCode},
                    {QStringLiteral("crashed"), crashed}, {QStringLiteral("logPath"), logPath},
                });
            });
    connect(this, &Backend::gameCrashReported, this, [this](const QVariantMap& report) {
        m_plugins->publishEvent(QStringLiteral("game.crashed"), report);
    });
    connect(this, &Backend::accountsChanged, this, [this]() {
        m_plugins->publishEvent(QStringLiteral("account.changed"),
                                QVariantMap{{QStringLiteral("currentId"), currentAccountId()}});
    });
    connect(this, &Backend::runningInstancesChanged, this, [this]() {
        m_plugins->publishEvent(QStringLiteral("instance.runningChanged"),
                                QVariantMap{{QStringLiteral("runningIds"), runningInstanceIds()}});
    });
    connect(this, &Backend::contentBusyChanged, this, [this]() {
        m_plugins->publishEvent(QStringLiteral("content.stateChanged"), QVariantMap{
            {QStringLiteral("busy"), contentBusy()}, {QStringLiteral("status"), contentStatus()},
        });
    });
    m_repository.setDownloadOptions(setting("download/parallelFiles", itsl3::DownloadScheduler::kDefaultParallelFiles).toInt(),
                                    setting("download/shardCount", itsl3::DownloadScheduler::kDefaultShardCount).toInt());
    connect(this, &Backend::accountsChanged, this, &Backend::prefetchAvatars);
    prefetchAvatars();
    m_msState = {{"active", false}, {"userCode", ""}, {"verificationUri", ""}, {"message", ""}, {"error", ""}};
    m_msTimer = new QTimer(this);
    m_msTimer->setSingleShot(true);
    connect(m_msTimer, &QTimer::timeout, this, &Backend::pollMicrosoftToken);

    connect(&m_java, &JavaManager::changed, this, &Backend::javaListChanged);
    connect(&m_java, &JavaManager::scanningChanged, this, &Backend::javaScanningChanged);
    connect(&m_java, &JavaManager::downloadingChanged, this, &Backend::javaDownloadingChanged);
    connect(&m_java, &JavaManager::progressChanged, this, &Backend::javaProgressChanged);
    connect(&m_java, &JavaManager::statusChanged, this, &Backend::javaStatusChanged);
    connect(&m_java, &JavaManager::scanFinished, this, [this]() {
        if (m_waitScanVersionId.isEmpty()) return;
        const QString id = m_waitScanVersionId;
        m_waitScanVersionId.clear();
        launch(id);
    });
    connect(&m_java, &JavaManager::downloadFinished, this, [this](bool ok, const QString& path, const QString& error) {
        if (!ok) {
            m_pendingLaunchVersionId.clear();
            const QString message = "Java 运行时下载失败：" + error;
            setStatus(message);
            emit notice(message, true);
            return;
        }
        emit notice("Java 运行时已就绪：" + path, false);
        if (m_pendingLaunchVersionId.isEmpty()) {
            setStatus("Java 运行时已就绪，启动时将自动使用");
            return;
        }
        const QString id = m_pendingLaunchVersionId;
        m_pendingLaunchVersionId.clear();
        launch(id);
    });
    connect(&m_repair, &GameRepair::runningChanged, this, &Backend::repairChanged);
    connect(&m_repair, &GameRepair::runningChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_repair, &GameRepair::statusChanged, this, &Backend::markTasksCenterDirty);
    connect(&m_repair, &GameRepair::progressChanged, this, &Backend::repairChanged);
    connect(&m_repair, &GameRepair::statusChanged, this, &Backend::repairChanged);
    connect(&m_repair, &GameRepair::reportChanged, this, &Backend::repairChanged);
    connect(&m_repair, &GameRepair::finished, this, [this](bool ok, const QString& message) {
        setStatus(message);
        const int failed = m_repair.report().value("failed").toInt();
        // 启动前自动检查的完成提示由 onPreLaunchCheckFinished 处理（m_fileCheckPending 尚未清除）
        markTasksCenterDirty();
        if (ok && failed == 0 && m_lastFailedKind == "repair") { m_lastFailedKind.clear(); m_lastFailedMessage.clear(); markTasksCenterDirty(); }
        if (m_fileCheckPending) {
            emit notice(message, !ok || failed > 0);
            return;
        }
        // 手动修复失败：给可操作通知（重试 / 打开日志）
        emitErrorWithActions(message, "repair", m_repair.report().value("target").toString());
    });
    QTimer::singleShot(0, this, [this]() { m_java.scan(); });

    m_updateInfo = {{"currentVersion", appVersion()}, {"available", false}, {"ready", false}};
    m_updateTimer = new QTimer(this);
    m_updateTimer->setInterval(6 * 60 * 60 * 1000);
    connect(m_updateTimer, &QTimer::timeout, this, [this]() {
        if (setting("update/autoCheck", true).toBool()) checkForUpdates(false);
        checkAnnouncements(false, false);
    });
    // 启动后稍等界面首帧再拉取更新与公告，避免阻塞首屏
    QTimer::singleShot(1200, this, [this]() {
        m_updateTimer->start();
        if (setting("update/autoCheck", true).toBool()) checkForUpdates(false);
        checkAnnouncements(false, false);
    });
}

void Backend::prefetchAvatars() {
    for (const auto& value : m_accounts.accounts()) {
        const auto account = value.toMap();
        const QString url = account.value("avatarUrl").toString();
        const QString kind = account.value("avatarKind", QStringLiteral("circle")).toString();
        if (url.isEmpty() || m_avatarFetched.contains(url) || m_avatarPending.contains(url)) continue;
        m_avatarPending.insert(url);
        QNetworkRequest request{QUrl(url)};
        request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.2.0");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        auto* reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, url, kind]() {
            m_avatarPending.remove(url);
            m_avatarFetched.insert(url);
            const auto data = reply->readAll();
            const bool ok = reply->error() == QNetworkReply::NoError;
            reply->deleteLater();
            if (!ok) return;
            QImage source;
            if (!source.loadFromData(data)) return;
            // 裁成 128px 圆形 PNG，供 QML Image 直接显示：正版皮肤取 8×8 头部区域，皮肤站头像居中裁切
            constexpr int kSize = 128;
            QImage canvas(kSize, kSize, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);
            QPainter painter(&canvas);
            painter.setRenderHint(QPainter::Antialiasing, true);
            QPainterPath clip;
            clip.addEllipse(QRectF(0, 0, kSize, kSize));
            painter.setClipPath(clip);
            if (kind == "skin-head" && source.width() >= 16 && source.height() >= 16) {
                const QImage head = source.copy(8, 8, 8, 8).scaled(kSize, kSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                painter.drawImage(0, 0, head);
            } else {
                const QImage scaled = source.scaled(kSize, kSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                painter.drawImage(QPoint((kSize - scaled.width()) / 2, (kSize - scaled.height()) / 2), scaled);
            }
            painter.end();
            const QString path = AccountStore::avatarCachePath(url);
            QDir().mkpath(QFileInfo(path).absolutePath());
            if (canvas.save(path, "PNG")) emit accountsChanged();
        });
    }
}

QVariant Backend::setting(const QString& key, const QVariant& fallback) const {
    const QVariant value = QSettings(AppPaths::settingsFile(), QSettings::IniFormat).value(key, fallback);
    // INI 文件里的布尔值读出后可能是字符串 "true"/"false"，
    // 直接绑定到 QML bool 属性时非空字符串会被当成 true，这里统一按 fallback 类型归一化。
    if (fallback.typeId() == QMetaType::Bool) {
        const QString text = value.toString().trimmed().toLower();
        return text == "true" || text == "1" || text == "yes";
    }
    if (fallback.typeId() == QMetaType::Int) {
        bool ok = false;
        const int parsed = value.toInt(&ok);
        return ok ? QVariant(parsed) : fallback;
    }
    return value;
}

void Backend::setSetting(const QString& key, const QVariant& value) {
    QSettings settings(AppPaths::settingsFile(), QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
    if (key == "download/source") {
        m_repository.setSourceMode(static_cast<itsl3::SourceMode>(value.toInt()));
    }
    if (key == "download/parallelFiles" || key == "download/shardCount") {
        m_repository.setDownloadOptions(
            setting("download/parallelFiles", itsl3::DownloadScheduler::kDefaultParallelFiles).toInt(),
            setting("download/shardCount", itsl3::DownloadScheduler::kDefaultShardCount).toInt());
    }
    emit settingsChanged();
}

void Backend::setStatus(const QString& value) {
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

// ---------------------------------------------------------------------------
// 数据目录
// ---------------------------------------------------------------------------

void Backend::setCustomDataRoot(const QString& path) {
    QString error;
    if (!AppPaths::setCustomDataRoot(path, &error)) {
        emit notice(error, true);
        return;
    }
    emit settingsChanged();
    emit notice(path.trimmed().isEmpty() ? "已恢复默认数据目录，重启启动器后生效"
                                         : "数据目录已设为：" + AppPaths::customDataRoot() + "，重启启动器后生效",
                false);
}

QString Backend::customDataRoot() const {
    return AppPaths::customDataRoot();
}

QString Backend::defaultDataRoot() const {
    return AppPaths::defaultDataRoot();
}

// ---------------------------------------------------------------------------
// 实例设置
// ---------------------------------------------------------------------------

QVariantMap Backend::instanceConfig(const QString& id) const {
    const QSettings settings(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    return QVariantMap{
        {"name", settings.value("instance/name").toString()},
        {"javaPath", settings.value("launch/javaPath").toString()},
        {"memoryMb", settings.value("launch/memoryMb", 0).toInt()},
        {"width", settings.value("launch/width", 0).toInt()},
        {"height", settings.value("launch/height", 0).toInt()},
        {"accountId", settings.value("launch/accountId").toString()},
        {"isolated", settings.value("instance/isolated", true).toBool()},
        {"jvmArgs", settings.value("launch/jvmArgs").toString()},
        {"gameArgs", settings.value("launch/gameArgs").toString()},
        {"gcMode", settings.value("launch/gcMode", QStringLiteral("auto")).toString()},
        {"serverAddress", settings.value("launch/serverAddress").toString()},
        {"preLaunchCommand", settings.value("launch/preLaunchCommand").toString()},
        {"preLaunchCommandWait", settings.value("launch/preLaunchCommandWait", true).toBool()},
        {"postLaunchCommand", settings.value("launch/postLaunchCommand").toString()},
        {"minimizeOnStart", settings.value("launch/minimizeOnStart", false).toBool()},
        {"autoCheckFiles", settings.value("launch/autoCheckFiles", true).toBool()},
        {"preferDiscreteGpu", settings.value("launch/preferDiscreteGpu", true).toBool()},
        {"offlineSkinPath", settings.value("instance/offlineSkinPath").toString()},
        {"offlineSkinSlim", settings.value("instance/offlineSkinSlim", false).toBool()},
        {"external", !settings.value("external/runDir").toString().isEmpty()}
    };
}

bool Backend::saveInstanceExtras(const QString& id, const QVariantMap& values) {
    if (!instanceExists(id)) return false;
    QDir().mkpath(AppPaths::instanceDir(id));
    static const QHash<QString, QString> keys = {
        {QStringLiteral("isolated"), QStringLiteral("instance/isolated")},
        {QStringLiteral("jvmArgs"), QStringLiteral("launch/jvmArgs")},
        {QStringLiteral("gameArgs"), QStringLiteral("launch/gameArgs")},
        {QStringLiteral("gcMode"), QStringLiteral("launch/gcMode")},
        {QStringLiteral("serverAddress"), QStringLiteral("launch/serverAddress")},
        {QStringLiteral("preLaunchCommand"), QStringLiteral("launch/preLaunchCommand")},
        {QStringLiteral("preLaunchCommandWait"), QStringLiteral("launch/preLaunchCommandWait")},
        {QStringLiteral("postLaunchCommand"), QStringLiteral("launch/postLaunchCommand")},
        {QStringLiteral("minimizeOnStart"), QStringLiteral("launch/minimizeOnStart")},
        {QStringLiteral("autoCheckFiles"), QStringLiteral("launch/autoCheckFiles")},
        {QStringLiteral("preferDiscreteGpu"), QStringLiteral("launch/preferDiscreteGpu")},
        {QStringLiteral("offlineSkinPath"), QStringLiteral("instance/offlineSkinPath")},
        {QStringLiteral("offlineSkinSlim"), QStringLiteral("instance/offlineSkinSlim")},
    };
    QSettings settings(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        const QString iniKey = keys.value(it.key());
        if (iniKey.isEmpty()) continue;
        const QVariant v = it.value();
        if (!v.isValid() || (v.typeId() == QMetaType::QString && v.toString().isEmpty())
            || (v.typeId() == QMetaType::QString && v.toString() == QLatin1String("auto") && it.key() == QLatin1String("gcMode"))) {
            if (!(it.key() == QLatin1String("isolated")) && !(it.key() == QLatin1String("autoCheckFiles"))
                && !(it.key() == QLatin1String("preLaunchCommandWait"))) {
                settings.remove(iniKey);
                continue;
            }
        }
        if (v.typeId() == QMetaType::Bool) settings.setValue(iniKey, v.toBool());
        else settings.setValue(iniKey, v.toString().trimmed());
    }
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        emit notice("保存实例高级设置失败", true);
        return false;
    }
    emit settingsChanged();
    return true;
}

bool Backend::saveInstanceConfig(const QString& id, const QString& name, const QString& javaPath,
                                 int memoryMb, int width, int height, const QString& accountId) {
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    if (!QDir().mkpath(AppPaths::instanceDir(id))) {
        emit notice(fileErrorText("无法创建实例目录", AppPaths::instanceDir(id), QString()), true);
        return false;
    }
    QSettings settings(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    const auto putOrRemove = [&settings](const QString& key, const QVariant& value, bool keep) {
        if (keep) settings.setValue(key, value);
        else settings.remove(key);
    };
    putOrRemove("instance/name", name.trimmed(), !name.trimmed().isEmpty());
    putOrRemove("launch/javaPath", javaPath.trimmed(), !javaPath.trimmed().isEmpty());
    putOrRemove("launch/memoryMb", memoryMb, memoryMb > 0);
    putOrRemove("launch/width", width, width > 0);
    putOrRemove("launch/height", height, height > 0);
    putOrRemove("launch/accountId", accountId.trimmed(), !accountId.trimmed().isEmpty());
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        emit notice("无法写入实例设置：" + AppPaths::instanceConfigPath(id), true);
        return false;
    }
    m_repository.refreshInstalled();
    emit notice("实例设置已保存：" + (name.trimmed().isEmpty() ? id : name.trimmed()), false);
    return true;
}

QStringList Backend::dependentInstances(const QString& id) const {
    QStringList dependents;
    for (const auto& value : m_repository.installed()) {
        const QString other = value.toMap().value("id").toString();
        if (other.isEmpty() || other == id) continue;
        QFile file(AppPaths::versionsDir() + "/" + other + "/" + other + ".json");
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto json = QJsonDocument::fromJson(file.readAll()).object();
        if (json.value("inheritsFrom").toString() == id) dependents << other;
    }
    return dependents;
}

QString Backend::renameInstance(const QString& id, const QString& newId) {
    if (m_repository.busy()) {
        emit notice("当前有下载或安装任务进行中，请等待完成后再重命名实例", true);
        return {};
    }
    if (m_repair.running()) {
        emit notice("文件校验进行中，请等待完成后再重命名实例", true);
        return {};
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return {};
    }
    QString error;
    if (!InstanceFiles::renameInstance(dataRoot(), id, newId, &error)) {
        setStatus("重命名失败：" + error);
        emit notice("重命名失败：" + error, true);
        return {};
    }
    const QString renamed = newId.trimmed();
    if (m_pendingLaunchVersionId == id) m_pendingLaunchVersionId = renamed;
    if (m_waitScanVersionId == id) m_waitScanVersionId = renamed;
    m_repository.refreshInstalled();
    const QString message = "实例已重命名为：" + renamed;
    setStatus(message);
    emit notice(message, false);
    return renamed;
}

QString Backend::copyInstance(const QString& id) {
    if (m_repository.busy()) {
        emit notice("当前有下载或安装任务进行中，请等待完成后再复制实例", true);
        return {};
    }
    if (m_repair.running()) {
        emit notice("文件校验进行中，请等待完成后再复制实例", true);
        return {};
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return {};
    }
    QString newId;
    QString error;
    if (!InstanceFiles::copyInstance(dataRoot(), id, &newId, &error)) {
        setStatus("复制实例失败：" + error);
        emit notice("复制实例失败：" + error, true);
        return {};
    }
    m_repository.refreshInstalled();
    const QString message = "已复制实例：" + newId + "（可在“设置”中继续调整）";
    setStatus(message);
    emit notice(message, false);
    return newId;
}

bool Backend::deleteInstance(const QString& id) {
    if (m_repository.busy()) {
        emit notice("当前有下载或安装任务进行中，请等待完成后再删除实例", true);
        return false;
    }
    if (m_repair.running()) {
        emit notice("文件校验进行中，请等待完成后再删除实例", true);
        return false;
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    const QStringList dependents = dependentInstances(id);
    if (!dependents.isEmpty()) {
        emit notice(QString("无法删除 %1：有 %2 个加载器实例继承它（%3），请先删除它们")
                        .arg(id).arg(dependents.size()).arg(dependents.join("、")), true);
        return false;
    }
    QString error;
    if (!InstanceFiles::removeInstance(dataRoot(), id, &error)) {
        setStatus("删除实例失败：" + error);
        emit notice("删除实例失败：" + error, true);
        return false;
    }
    if (m_pendingLaunchVersionId == id) m_pendingLaunchVersionId.clear();
    if (m_waitScanVersionId == id) m_waitScanVersionId.clear();
    m_repository.refreshInstalled();
    const QString message = "实例已删除：" + id;
    setStatus(message);
    emit notice(message, false);
    return true;
}

void Backend::toggleFavorite(const QString& id) {
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return;
    }
    if (!QDir().mkpath(AppPaths::instanceDir(id))) {
        emit notice(fileErrorText("无法创建实例目录", AppPaths::instanceDir(id), QString()), true);
        return;
    }
    QSettings settings(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    const bool favorite = !settings.value("instance/favorite", false).toBool();
    if (favorite) settings.setValue("instance/favorite", true);
    else settings.remove("instance/favorite");
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        emit notice("无法写入实例设置：" + AppPaths::instanceConfigPath(id), true);
        return;
    }
    m_repository.refreshInstalled();
    emit notice(favorite ? "已收藏：" + id : "已取消收藏：" + id, false);
}

void Backend::repairInstance(const QString& id) {
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return;
    }
    if (m_repair.running()) {
        emit notice("已有文件校验任务正在进行，请等待完成", true);
        return;
    }
    if (m_repository.busy()) {
        emit notice("当前有下载或安装任务进行中，请等待完成后再校验文件", true);
        return;
    }
    m_repair.start(id, m_repository.sourceMode());
}

void Backend::dismissRepair() {
    m_repair.dismiss();
}

bool Backend::instanceExists(const QString& id) const {
    for (const auto& value : m_repository.installed()) {
        if (value.toMap().value("id").toString() == id) return true;
    }
    return false;
}

namespace {
QString validModFileName(const QString& fileName) {
    const QString name = fileName.trimmed();
    if (name.isEmpty() || name.startsWith(".") || name.contains('/') || name.contains('\\')) return QString();
    if (!name.endsWith(".jar") && !name.endsWith(".jar.disabled")) return QString();
    if (name.contains("..")) return QString();
    return name;
}

QString modIconCacheDir() {
    return AppPaths::dataRoot() + "/cache/modicons";
}
} // namespace

QVariantList Backend::instanceMods(const QString& id) {
    if (!instanceExists(id)) return {};
    const QVariantList list = modmeta::instanceModsList(instanceRunDir(id), m_modUpdatesByInstance.value(id), modIconCacheDir());
    m_modListCache[id] = list;
    return list;
}

QVariantList Backend::cachedInstanceMods(const QString& id) const {
    return m_modListCache.value(id);
}

void Backend::scanInstanceMods(const QString& id) {
    if (!instanceExists(id)) return;
    const QString runDir = instanceRunDir(id);
    const QVariantMap updates = m_modUpdatesByInstance.value(id);
    const QString icons = modIconCacheDir();
    const int gen = ++m_modScanGenerations[id];
    QThreadPool::globalInstance()->start([this, id, runDir, updates, icons, gen]() {
        const QVariantList list = modmeta::instanceModsList(runDir, updates, icons);
        QMetaObject::invokeMethod(this, [this, id, list, gen]() {
            if (m_modScanGenerations.value(id) != gen) return;
            m_modListCache[id] = list;
            emit instanceModsChanged(id);
        }, Qt::QueuedConnection);
    });
}

namespace {
// 归一化目标文件名与当前实际存在的源文件路径（兼容传入 .jar 或 .jar.disabled）
bool resolveModTogglePaths(const QString& dir, const QString& input, bool enabled, QString& srcPath, QString& dstPath) {
    QString base = validModFileName(input);
    if (base.isEmpty()) return false;
    if (base.endsWith(QLatin1String(".disabled"))) base.chop(9);
    const QString desired = enabled ? base : base + QLatin1String(".disabled");
    dstPath = dir + QLatin1Char('/') + desired;
    if (QFileInfo::exists(dstPath)) { srcPath.clear(); return true; } // 已处于目标状态
    const QString direct = dir + QLatin1Char('/') + input;
    const QString alt1 = dir + QLatin1Char('/') + base;
    const QString alt2 = dir + QLatin1Char('/') + base + QLatin1String(".disabled");
    for (const QString& cand : {direct, alt1, alt2}) {
        if (QFileInfo::exists(cand)) { srcPath = cand; return true; }
    }
    return false;
}
} // namespace

bool Backend::setModEnabled(const QString& id, const QString& fileName, bool enabled) {
    if (!instanceExists(id)) return false;
    const QString dir = instanceRunDir(id) + "/mods";
    QString src, dst;
    if (!resolveModTogglePaths(dir, fileName, enabled, src, dst)) {
        emit notice("找不到 Mod 文件：" + fileName, true);
        return false;
    }
    if (src.isEmpty()) return true; // 已是目标状态
    QFile file(src);
    if (!file.rename(dst)) {
        emit notice("无法修改 Mod 状态：" + file.errorString(), true);
        return false;
    }
    m_modListCache.remove(id);
    scanInstanceMods(id);
    return true;
}

bool Backend::deleteInstanceMod(const QString& id, const QString& fileName) {
    const QString name = validModFileName(fileName);
    if (!instanceExists(id) || name.isEmpty()) return false;
    if (!QFile::remove(instanceRunDir(id) + "/mods/" + name)) {
        emit notice("删除 Mod 失败（文件可能被游戏占用）", true);
        return false;
    }
    auto updates = m_modUpdatesByInstance.value(id);
    updates.remove(name);
    m_modUpdatesByInstance[id] = updates;
    m_modListCache.remove(id);
    scanInstanceMods(id);
    return true;
}

bool Backend::setModsEnabledBatch(const QString& id, const QStringList& files, bool enabled) {
    if (!instanceExists(id)) return false;
    int okCount = 0;
    const QString dir = instanceRunDir(id) + "/mods";
    for (const QString& raw : files) {
        QString src, dst;
        if (!resolveModTogglePaths(dir, raw, enabled, src, dst)) continue;
        if (src.isEmpty() || QFile::rename(src, dst)) ++okCount;
    }
    m_modListCache.remove(id);
    scanInstanceMods(id);
    emit notice(QString("已%1 %2 个 Mod").arg(enabled ? QStringLiteral("启用") : QStringLiteral("禁用")).arg(okCount), okCount == 0);
    return okCount > 0;
}

int Backend::deleteInstanceModsBatch(const QString& id, const QStringList& files) {
    if (!instanceExists(id)) return 0;
    int removed = 0;
    auto updates = m_modUpdatesByInstance.value(id);
    for (const QString& raw : files) {
        const QString name = validModFileName(raw);
        if (name.isEmpty()) continue;
        if (QFile::remove(instanceRunDir(id) + "/mods/" + name)) {
            ++removed;
            updates.remove(name);
        }
    }
    m_modUpdatesByInstance[id] = updates;
    m_modListCache.remove(id);
    emit modUpdatesChanged(id);
    scanInstanceMods(id);
    emit notice(QString("已删除 %1 个 Mod").arg(removed), removed == 0);
    return removed;
}

int Backend::installLocalModFiles(const QString& id, const QStringList& paths) {
    if (!instanceExists(id)) return 0;
    const QString modsDir = instanceRunDir(id) + "/mods";
    QDir().mkpath(modsDir);
    int installed = 0;
    for (const QString& rawPath : paths) {
        QString path = rawPath.trimmed();
        if (path.startsWith(QStringLiteral("file:"))) path = QUrl(path).toLocalFile();
        const QFileInfo info(path);
        if (!info.isFile() || !info.fileName().toLower().endsWith(".jar")) continue;
        const QString target = modsDir + "/" + info.fileName();
        if (info.absoluteFilePath() == QFileInfo(target).absoluteFilePath()) continue;
        QFile::remove(target);
        if (QFile::copy(info.absoluteFilePath(), target)) ++installed;
    }
    if (installed > 0) {
        m_modListCache.remove(id);
        scanInstanceMods(id);
    }
    emit notice(QString("已导入 %1 个本地 Mod（拖入 .jar 文件也可安装）").arg(installed), installed == 0);
    return installed;
}

void Backend::checkModUpdates(const QString& id) {
    if (!instanceExists(id) || m_modUpdatesChecking) {
        if (m_modUpdatesChecking) emit notice("已有 Mod 更新检查正在进行中", false);
        return;
    }
    const QString modsDir = instanceRunDir(id) + "/mods";
    const QStringList files = QDir(modsDir).entryList({QStringLiteral("*.jar")}, QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        emit notice("该实例 mods 目录中没有已启用的 Mod", false);
        return;
    }
    m_modUpdatesChecking = true;
    m_modUpdatesProgress = 0;
    emit modUpdatesStateChanged();
    setContentStatus("正在计算 Mod 哈希以检查更新…");

    QThreadPool::globalInstance()->start([this, id, modsDir, files]() {
        QMap<QString, QString> hashToFile;
        QJsonArray hashes;
        for (int i = 0; i < files.size(); ++i) {
            const QString sha1 = fileHashHex(modsDir + "/" + files[i], QCryptographicHash::Sha1).toLower();
            if (!sha1.isEmpty()) {
                hashToFile[sha1] = files[i];
                hashes.append(sha1);
            }
        }
        QMetaObject::invokeMethod(this, [this, id, hashToFile, hashes]() {
            const InstanceInfo info = instanceInfo(id);
            QJsonObject body;
            body.insert(QStringLiteral("query_index"), QStringLiteral("sha1"));
            body.insert(QStringLiteral("hashes"), hashes);
            QJsonArray gameVersions;
            if (!info.gameVersion.isEmpty()) gameVersions.append(info.gameVersion);
            if (!gameVersions.isEmpty()) body.insert(QStringLiteral("game_versions"), gameVersions);
            if (!info.loader.isEmpty() && info.loader != QLatin1String("vanilla")) {
                body.insert(QStringLiteral("loaders"), QJsonArray{"fabric", "forge", "neoforge", "quilt"});
            }
            QNetworkRequest req(QUrl(QStringLiteral("https://api.modrinth.com/v2/version_files/update")));
            req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
            req.setTransferTimeout(30000);
            auto* reply = m_network.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
            connect(reply, &QNetworkReply::finished, this, [this, reply, id, hashToFile]() {
                reply->deleteLater();
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (reply->error() != QNetworkReply::NoError || status >= 400) {
                    m_modUpdatesChecking = false;
                    m_modUpdatesProgress = 100;
                    emit modUpdatesStateChanged();
                    setContentStatus(QString());
                    emit notice(QStringLiteral("Mod 更新检查失败：Modrinth 接口暂不可用（") + QString::number(status) + QStringLiteral("）"), true);
                    return;
                }
                const auto doc = QJsonDocument::fromJson(reply->readAll());
                QVariantMap byFile;
                if (doc.isObject()) {
                    const auto obj = doc.object();
                    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                        const QString localFile = hashToFile.value(it.key().toLower());
                        if (localFile.isEmpty()) continue;
                        const auto ver = it.value().toObject();
                        // 若返回版本的某个文件哈希等于本地哈希，说明已经是最新（常见于多文件版本）
                        bool alreadyLatest = false;
                        QJsonObject chosenFile;
                        for (const auto& fv : ver.value(QStringLiteral("files")).toArray()) {
                            const auto f = fv.toObject();
                            const QString fsha1 = f.value(QStringLiteral("hashes")).toObject().value(QStringLiteral("sha1")).toString().toLower();
                            if (fsha1 == it.key().toLower()) alreadyLatest = true;
                            if (chosenFile.isEmpty() || f.value(QStringLiteral("primary")).toBool()) chosenFile = f;
                        }
                        if (alreadyLatest || chosenFile.isEmpty()) continue;
                        QVariantMap infoMap;
                        infoMap[QStringLiteral("file")] = localFile;
                        infoMap[QStringLiteral("versionNumber")] = ver.value(QStringLiteral("version_number")).toString();
                        infoMap[QStringLiteral("versionType")] = ver.value(QStringLiteral("version_type")).toString();
                        infoMap[QStringLiteral("url")] = chosenFile.value(QStringLiteral("url")).toString();
                        infoMap[QStringLiteral("filename")] = chosenFile.value(QStringLiteral("filename")).toString();
                        infoMap[QStringLiteral("sha1")] = chosenFile.value(QStringLiteral("hashes")).toObject().value(QStringLiteral("sha1")).toString().toLower();
                        infoMap[QStringLiteral("size")] = static_cast<double>(chosenFile.value(QStringLiteral("size")).toInteger());
                        if (!infoMap.value(QStringLiteral("url")).toString().isEmpty()) byFile[localFile] = infoMap;
                    }
                }
                m_modUpdatesByInstance[id] = byFile;
                m_modUpdatesChecking = false;
                m_modUpdatesProgress = 100;
                emit modUpdatesStateChanged();
                emit modUpdatesChanged(id);
                m_modListCache.remove(id);
                scanInstanceMods(id);
                setContentStatus(QString());
                emit notice(byFile.isEmpty() ? QStringLiteral("Mod 更新检查完成：所有 Mod 均已是最新或暂无 Modrinth 更新")
                                            : QStringLiteral("发现 %1 个 Mod 有可用更新").arg(byFile.size()), false);
            });
        }, Qt::QueuedConnection);
    });
}

void Backend::updateInstanceMods(const QString& id, const QStringList& files) {
    if (!instanceExists(id)) return;
    const QVariantMap all = m_modUpdatesByInstance.value(id);
    QStringList todo;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
        if (files.isEmpty() || files.contains(it.key())) todo << it.key();
    }
    if (todo.isEmpty()) {
        emit notice("没有需要更新的 Mod", false);
        return;
    }
    const QString modsDir = instanceRunDir(id) + "/mods";
    auto queue = QSharedPointer<QStringList>::create(todo);
    auto index = QSharedPointer<int>::create(0);
    auto failed = QSharedPointer<int>::create(0);
    auto remaining = QSharedPointer<QVariantMap>::create(all);
    auto step = QSharedPointer<std::function<void()>>::create();
    *step = [this, id, modsDir, queue, index, failed, remaining, step]() {
        if (*index >= queue->size()) {
            m_modUpdatesByInstance[id] = *remaining;
            emit modUpdatesChanged(id);
            m_modListCache.remove(id);
            scanInstanceMods(id);
            emit notice(QStringLiteral("Mod 更新完成，成功更新 %1 个%2").arg(queue->size() - *failed)
                            .arg(*failed > 0 ? QStringLiteral("，失败 %1 个").arg(*failed) : QString()), *failed == queue->size());
            return;
        }
        const QString oldName = queue->at(*index);
        ++(*index);
        const QVariantMap upd = remaining->value(oldName).toMap();
        QString newName = sanitizeFileName(upd.value(QStringLiteral("filename")).toString());
        if (!newName.toLower().endsWith(".jar")) newName = oldName;
        const QString url = upd.value(QStringLiteral("url")).toString();
        const QString sha1 = upd.value(QStringLiteral("sha1")).toString();
        const QString target = modsDir + "/" + newName;
        downloadFileUrls(urlCandidates(url), 0, target, sha1, [this, oldName, newName, modsDir, remaining, failed, step](bool ok, const QString&) {
            if (ok) {
                if (newName != oldName) QFile::remove(modsDir + "/" + oldName);
                remaining->remove(oldName);
            } else {
                ++(*failed);
            }
            (*step)();
        });
    };
    setStatus("正在更新实例 Mod…");
    (*step)();
}

bool Backend::openInstanceModsDir(const QString& id) {
    if (!instanceExists(id)) return false;
    const QString dir = instanceRunDir(id) + "/mods";
    QDir().mkpath(dir);
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

bool Backend::openInstanceSubDir(const QString& id, const QString& sub) {
    if (!instanceExists(id)) return false;
    // 只允许实例目录下已知的一级子目录，避免任意路径打开
    static const QSet<QString> allowed = {"saves", "screenshots", "resourcepacks", "shaderpacks",
                                          "config", "logs", "crash-reports", "options"};
    if (!allowed.contains(sub)) return false;
    const QString dir = instanceRunDir(id) + "/" + sub;
    QDir().mkpath(dir);
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

QVariantList Backend::instanceWorlds(const QString& id) {
    QVariantList list;
    if (!instanceExists(id)) return list;
    const QString savesDir = instanceRunDir(id) + "/saves";
    QDirIterator it(savesDir, QDir::Dirs | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        // 存档必须包含 level.dat 才有效
        if (!QFile::exists(it.filePath() + "/level.dat")) continue;
        // 目录大小：递归累加文件字节数
        qint64 total = 0;
        QDirIterator sizeIt(info.absoluteFilePath(), QDir::Files, QDirIterator::Subdirectories);
        while (sizeIt.hasNext()) { sizeIt.next(); total += sizeIt.fileInfo().size(); }
        QVariantMap item;
        const auto lv = itsl3::LevelDat::parseFile(it.filePath().toStdString() + "/level.dat");
        item["name"] = info.fileName();
        item["title"] = lv.valid && !lv.levelName.empty() ? QString::fromStdString(lv.levelName) : info.fileName();
        item["versionName"] = lv.valid ? QString::fromStdString(lv.versionName) : QString();
        item["size"] = total;
        item["lastTimePlayed"] = lv.valid ? static_cast<qint64>(lv.lastTimePlayed) : 0;
        item["modified"] = lv.valid && lv.lastTimePlayed > 0 ? static_cast<qint64>(lv.lastTimePlayed)
                                                             : info.lastModified().toMSecsSinceEpoch();
        list.push_back(item);
    }
    std::sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("modified").toLongLong() > b.toMap().value("modified").toLongLong();
    });
    return list;
}

bool Backend::deleteWorld(const QString& id, const QString& worldName) {
    if (!instanceExists(id) || worldName.trimmed().isEmpty() || worldName.contains("..")
        || worldName.contains('/') || worldName.contains('\\')) {
        return false;
    }
    const QString path = instanceRunDir(id) + "/saves/" + worldName;
    if (!QDir(path).exists()) return false;
    if (!QDir(path).removeRecursively()) {
        emit notice("删除存档失败（目录可能被占用）", true);
        return false;
    }
    emit notice("存档已删除：" + worldName, false);
    return true;
}

QVariantList Backend::instanceScreenshots(const QString& id) {
    QVariantList list;
    if (!instanceExists(id)) return list;
    const QString dir = instanceRunDir(id) + "/screenshots";
    QDirIterator it(dir, {"*.png", "*.jpg", "*.jpeg"}, QDir::Files);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        QVariantMap item;
        item["file"] = info.fileName();
        item["size"] = info.size();
        item["modified"] = info.lastModified().toMSecsSinceEpoch();
        list.push_back(item);
    }
    std::sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("modified").toLongLong() > b.toMap().value("modified").toLongLong();
    });
    return list;
}

bool Backend::deleteScreenshot(const QString& id, const QString& fileName) {
    if (!instanceExists(id) || fileName.contains("..") || fileName.contains('/') || fileName.contains('\\')) {
        return false;
    }
    return QFile::remove(instanceRunDir(id) + "/screenshots/" + fileName);
}

bool Backend::openScreenshotFile(const QString& id, const QString& fileName) {
    if (!instanceExists(id) || fileName.contains("..") || fileName.contains('/') || fileName.contains('\\')) {
        return false;
    }
    const QString path = instanceRunDir(id) + "/screenshots/" + fileName;
    if (!QFile::exists(path)) return false;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// options.txt 的常用可调项；其余项保持原样不动
QVariantMap Backend::instanceGameOptions(const QString& id) {
    QVariantMap options;
    if (!instanceExists(id)) return options;
    QFile file(instanceRunDir(id) + "/options.txt");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return options;
    QSet<QString> wanted = {"renderDistance", "simulationDistance", "maxFps", "guiScale",
                            "difficulty", "gamemode", "pauseOnLostFocus", "autoJump"};
    QTextStream in(&file);
    QString line;
    while (in.readLineInto(&line)) {
        const int colon = line.indexOf(':');
        if (colon <= 0) continue;
        const QString key = line.left(colon);
        if (!wanted.contains(key)) continue;
        options[key] = line.mid(colon + 1);
        wanted.remove(key);
    }
    file.close();
    // 未写入的键给出默认值（与原版一致）
    if (options.value("renderDistance").isNull()) options["renderDistance"] = "12";
    if (options.value("simulationDistance").isNull()) options["simulationDistance"] = "10";
    if (options.value("maxFps").isNull()) options["maxFps"] = "120";
    if (options.value("guiScale").isNull()) options["guiScale"] = "0";
    if (options.value("difficulty").isNull()) options["difficulty"] = "normal";
    if (options.value("gamemode").isNull()) options["gamemode"] = "survival";
    if (options.value("pauseOnLostFocus").isNull()) options["pauseOnLostFocus"] = "true";
    if (options.value("autoJump").isNull()) options["autoJump"] = "false";
    return options;
}

bool Backend::saveInstanceGameOptions(const QString& id, const QVariantMap& options) {
    if (!instanceExists(id)) return false;
    const QString path = instanceRunDir(id) + "/options.txt";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QStringList lines;
    QTextStream in(&file);
    QString line;
    QSet<QString> seen;
    while (in.readLineInto(&line)) {
        const int colon = line.indexOf(':');
        if (colon > 0 && options.contains(line.left(colon))) {
            const QString key = line.left(colon);
            lines << key + ":" + options.value(key).toString();
            seen.insert(key);
        } else {
            lines << line;
        }
    }
    file.close();
    for (auto it = options.constBegin(); it != options.constEnd(); ++it) {
        if (!seen.contains(it.key())) lines << it.key() + ":" + it.value().toString();
    }
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        emit notice("无法写入 options.txt：" + file.errorString(), true);
        return false;
    }
    file.write(lines.join('\n').toUtf8());
    if (!lines.isEmpty()) file.write("\n");
    file.close();
    return true;
}

// ---------------------------------------------------------------------------
// 导出整合包（MCBBS 整合包标准，PCL2 / HMCL 可导入）
// ---------------------------------------------------------------------------

QVariantList Backend::exportPackItems(const QString& id) const {
    QVariantList list;
    if (!instanceExists(id)) return list;
    const QString root = instanceRunDir(id);
    auto makeItem = [](const QString& key, const QString& label, qint64 size, int count) {
        return QVariantMap{
            {"key", key}, {"label", label}, {"size", size}, {"count", count},
            {"available", count > 0 || size > 0}
        };
    };
    auto dirStats = [](const QString& dir) -> QPair<qint64, int> {
        QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
        qint64 size = 0;
        int count = 0;
        while (it.hasNext()) { it.next(); size += it.fileInfo().size(); ++count; }
        return {size, count};
    };
    // 游戏本体设置（options.txt）
    {
        const QFileInfo info(root + "/options.txt");
        list.push_back(makeItem("options", "游戏本体设置（画质 / 按键等）", info.exists() ? info.size() : 0, info.exists() ? 1 : 0));
    }
    // Mod（启用的）
    {
        QDirIterator it(root + "/mods", {"*.jar"}, QDir::Files);
        qint64 size = 0; int count = 0;
        while (it.hasNext()) { it.next(); size += it.fileInfo().size(); ++count; }
        list.push_back(makeItem("mods", "Mod（启用的）", size, count));
    }
    // 已禁用的 Mod
    {
        QDirIterator it(root + "/mods", {"*.jar.disabled"}, QDir::Files);
        qint64 size = 0; int count = 0;
        while (it.hasNext()) { it.next(); size += it.fileInfo().size(); ++count; }
        list.push_back(makeItem("modsDisabled", "已禁用的 Mod", size, count));
    }
    // 配置
    {
        const auto stats = dirStats(root + "/config");
        list.push_back(makeItem("config", "配置（config）", stats.first, stats.second));
    }
    // 地图
    {
        const auto stats = dirStats(root + "/saves");
        list.push_back(makeItem("saves", "地图（saves）", stats.first, stats.second));
    }
    // 资源包
    {
        const auto stats = dirStats(root + "/resourcepacks");
        list.push_back(makeItem("resourcepacks", "资源包", stats.first, stats.second));
    }
    // 光影包
    {
        const auto stats = dirStats(root + "/shaderpacks");
        list.push_back(makeItem("shaderpacks", "光影包", stats.first, stats.second));
    }
    // 服务器信息
    {
        qint64 size = 0; int count = 0;
        for (const char* name : {"servers.dat", "servers.dat_old"}) {
            const QFileInfo info(root + "/" + name);
            if (info.exists()) { size += info.size(); ++count; }
        }
        list.push_back(makeItem("servers", "多人联机服务器信息", size, count));
    }
    return list;
}

bool Backend::exportModpack(const QString& id, const QString& outputDir, const QString& packName,
                            const QString& packVersion, const QVariantMap& options) {
    const QString format = options.value(QStringLiteral("format"), QStringLiteral("mrpack")).toString().toLower();
    if (format == QLatin1String("legacy") || format == QLatin1String("mcbbs") || format == QLatin1String("zip")) {
        exportLegacyMcbbsPack(id, outputDir, packName, packVersion, options);
        return true;
    }
    if (m_exportRunning) {
        emit notice("已有导出任务进行中，请等待完成", true);
        return false;
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    const QString name = packName.trimmed();
    if (name.isEmpty()) {
        emit notice("请填写整合包名称", true);
        return false;
    }
    if (!QDir().mkpath(outputDir)) {
        emit notice("导出位置不可用：" + outputDir, true);
        return false;
    }
    const QString instanceRoot = instanceRunDir(id);
    const QString version = packVersion.trimmed().isEmpty() ? QStringLiteral("1.2.2") : packVersion.trimmed();
    const bool wantOptions = options.value("options", false).toBool();
    const bool wantMods = options.value("mods", true).toBool();
    const bool wantModsDisabled = options.value("modsDisabled", false).toBool();
    const bool wantConfig = options.value("config", true).toBool();
    const bool wantSaves = options.value("saves", false).toBool();
    const bool wantResourcepacks = options.value("resourcepacks", true).toBool();
    const bool wantShaderpacks = options.value("shaderpacks", true).toBool();
    const bool wantServers = options.value("servers", true).toBool();

    struct CopyDir { QString from; QString to; };
    QVector<CopyDir> dirs;
    QVector<QPair<QString, QString>> files;
    if (wantOptions && QFile::exists(instanceRoot + "/options.txt"))
        files << qMakePair(instanceRoot + "/options.txt", QString("overrides/options.txt"));
    if (wantConfig) dirs << CopyDir{instanceRoot + "/config", "overrides/config"};
    if (wantSaves) dirs << CopyDir{instanceRoot + "/saves", "overrides/saves"};
    if (wantResourcepacks) dirs << CopyDir{instanceRoot + "/resourcepacks", "overrides/resourcepacks"};
    if (wantShaderpacks) dirs << CopyDir{instanceRoot + "/shaderpacks", "overrides/shaderpacks"};
    if (wantServers) {
        for (const char* fileName : {"servers.dat", "servers.dat_old"}) {
            if (QFile::exists(instanceRoot + "/" + fileName))
                files << qMakePair(instanceRoot + "/" + fileName, "overrides/" + QString(fileName));
        }
    }

    struct ModHash { QString fileName; QString path; QString sha1; QString sha512; qint64 size; };
    QVector<ModHash> enabledMods;
    QVector<QPair<QString, QString>> overrideMods; // {源路径, overrides 内路径}
    if (wantMods) {
        const QDir mdir(instanceRoot + "/mods");
        for (const QFileInfo& fi : mdir.entryInfoList({QStringLiteral("*.jar")}, QDir::Files, QDir::Name)) {
            enabledMods.append({fi.fileName(), fi.absoluteFilePath(),
                                fileHashHex(fi.absoluteFilePath(), QCryptographicHash::Sha1),
                                fileHashHex(fi.absoluteFilePath(), QCryptographicHash::Sha512), fi.size()});
        }
    }
    if (wantModsDisabled) {
        const QDir mdir(instanceRoot + "/mods");
        for (const QFileInfo& fi : mdir.entryInfoList({QStringLiteral("*.jar.disabled")}, QDir::Files, QDir::Name)) {
            overrideMods.append({fi.absoluteFilePath(), "overrides/mods/" + fi.fileName()});
        }
    }

    const auto info = instanceInfo(id);
    QJsonObject dependencies;
    dependencies.insert(QStringLiteral("minecraft"), info.gameVersion);
    if (info.loader != QLatin1String("vanilla") && !info.loader.isEmpty()) {
        QString key = info.loader;
        if (key == QLatin1String("fabric")) key = QStringLiteral("fabric-loader");
        else if (key == QLatin1String("quilt")) key = QStringLiteral("quilt-loader");
        dependencies.insert(key, loaderVersionFor(id, info.loader));
    }
    const QJsonObject indexTemplate{
        {QStringLiteral("formatVersion"), 1},
        {QStringLiteral("game"), QStringLiteral("minecraft")},
        {QStringLiteral("versionId"), version},
        {QStringLiteral("name"), name},
        {QStringLiteral("dependencies"), dependencies}
    };

    QString zipName = sanitizeFileName(name);
    if (!packVersion.trimmed().isEmpty()) zipName += "-" + sanitizeFileName(packVersion.trimmed());
    QString outPath = outputDir + "/" + zipName + ".mrpack";
    if (QFileInfo::exists(outPath))
        outPath = outputDir + "/" + zipName + "-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".mrpack";

    auto runStage = [this, outPath, name, overrideMods, dirs, files](const QJsonObject& indexObj, const QVector<QPair<QString, QString>>& overrideHashMods) {
        QVector<QPair<QString, QString>> allOverrideMods = overrideMods;
        for (const auto& entry : overrideHashMods) allOverrideMods.append({entry.first, entry.second});
        auto indexTemplateCopy = indexObj;
        setStatus("正在导出 Modrinth 整合包：" + name);
        QThreadPool::globalInstance()->start([this, outPath, name, allOverrideMods, dirs, files, indexTemplateCopy]() {
            QString error;
            std::string zipError;
            do {
                QTemporaryDir staging;
                if (!staging.isValid()) { error = "无法创建临时目录"; break; }
                const QString stageRoot = staging.path();
                for (const auto& item : files) {
                    QDir().mkpath(QFileInfo(stageRoot + "/" + item.second).absolutePath());
                    if (!QFile::copy(item.first, stageRoot + "/" + item.second)) {
                        error = "复制文件失败：" + item.first;
                        break;
                    }
                }
                for (const auto& dir : dirs) {
                    if (error.size() > 0) break;
                    if (!QFileInfo(dir.from).isDir()) continue;
                    QDirIterator it(dir.from, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
                    while (it.hasNext()) {
                        it.next();
                        const QString relative = QDir(dir.from).relativeFilePath(it.filePath());
                        const QString target = stageRoot + "/" + dir.to + "/" + relative;
                        QDir().mkpath(QFileInfo(target).absolutePath());
                        if (!QFile::copy(it.filePath(), target)) {
                            error = "复制文件失败：" + it.filePath();
                            break;
                        }
                    }
                }
                for (const auto& mod : allOverrideMods) {
                    const QString target = stageRoot + "/" + mod.second;
                    QDir().mkpath(QFileInfo(target).absolutePath());
                    if (!QFile::copy(mod.first, target)) { error = "复制文件失败：" + mod.first; break; }
                }

                if (!error.isEmpty()) break;
                QFile idx(stageRoot + "/modrinth.index.json");
                if (!idx.open(QIODevice::WriteOnly)) { error = "无法写入 modrinth.index.json"; break; }
                idx.write(QJsonDocument(indexTemplateCopy).toJson(QJsonDocument::Indented));
                idx.close();
                if (!itsl3::ZipArchive::compressDirectory(outPath.toStdString(), stageRoot.toStdString(), &zipError)) {
                    error = "压缩失败：" + QString::fromStdString(zipError);
                    break;
                }
            } while (false);
            const bool success = error.isEmpty();
            m_exportRunning = false;
            emit exportChanged();
            emit notice(success ? "整合包已导出（标准 Modrinth .mrpack，PCL2 / HMCL / Modrinth 均可导入）：" + outPath
                                : "导出整合包失败：" + error, !success);
            setStatus(success ? "itsl3 已就绪" : "导出整合包失败");
        });
    };

    m_exportRunning = true;
    emit exportChanged();

    // 反查 Modrinth 下载地址：能反查到的写入 index files（不占包体积），查不到的全量打入 overrides 保底
    auto finalizeWithMap = [enabledMods, runStage, indexTemplate](const QMap<QString, QJsonObject>& bySha512) {
        QJsonArray indexFiles;
        QVector<QPair<QString, QString>> overrideModsList;
        for (const auto& m : enabledMods) {
            const auto ver = bySha512.value(m.sha512.toLower());
            QJsonObject chosen;
            for (const auto& fv : ver.value(QStringLiteral("files")).toArray()) {
                const auto f = fv.toObject();
                if (chosen.isEmpty() || f.value(QStringLiteral("primary")).toBool()) chosen = f;
            }
            QString url;
            if (!chosen.isEmpty()) {
                const auto urls = chosen.value(QStringLiteral("url")).toString();
                if (!urls.isEmpty()) url = urls;
            }
            if (!url.isEmpty()) {
                QJsonObject hashes;
                hashes.insert(QStringLiteral("sha1"), m.sha1);
                hashes.insert(QStringLiteral("sha512"), m.sha512);
                QJsonObject item;
                item.insert(QStringLiteral("path"), QStringLiteral("mods/") + m.fileName);
                item.insert(QStringLiteral("hashes"), hashes);
                item.insert(QStringLiteral("downloads"), QJsonArray{url});
                item.insert(QStringLiteral("fileSize"), static_cast<double>(m.size));
                item.insert(QStringLiteral("env"), QJsonObject{{QStringLiteral("client"), QStringLiteral("required")},
                                                               {QStringLiteral("server"), QStringLiteral("required")}});
                indexFiles.append(item);
            } else {
                overrideModsList.append({m.path, QStringLiteral("overrides/mods/") + m.fileName});
            }
        }
        QJsonObject idxObj = indexTemplate;
        idxObj.insert(QStringLiteral("files"), indexFiles);
        runStage(idxObj, overrideModsList);
    };

    if (enabledMods.isEmpty()) {
        finalizeWithMap({});
        return true;
    }
    QJsonArray hashList;
    for (const auto& m : enabledMods) hashList.append(m.sha512);
    QNetworkRequest req(QUrl(QStringLiteral("https://api.modrinth.com/v2/version_files")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setTransferTimeout(30000);
    setStatus("正在匹配 Modrinth 在线下载链接…");
    auto* reply = m_network.post(req, QJsonDocument(QJsonObject{
        {QStringLiteral("hashes"), hashList}, {QStringLiteral("algorithm"), QStringLiteral("sha512")}
    }).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, finalizeWithMap]() {
        reply->deleteLater();
        QMap<QString, QJsonObject> byHash;
        if (reply->error() == QNetworkReply::NoError) {
            const auto doc = QJsonDocument::fromJson(reply->readAll());
            if (doc.isObject()) {
                const auto obj = doc.object();
                for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) byHash.insert(it.key().toLower(), it.value().toObject());
            }
        }
        finalizeWithMap(byHash);
    });
    return true;
}

bool Backend::exportLegacyMcbbsPack(const QString& id, const QString& outputDir, const QString& packName,
                            const QString& packVersion, const QVariantMap& options) {
    if (m_exportRunning) {
        emit notice("已有导出任务进行中，请等待完成", true);
        return false;
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    const QString name = packName.trimmed();
    if (name.isEmpty()) {
        emit notice("请填写整合包名称", true);
        return false;
    }
    if (!QFileInfo(outputDir).isDir()) {
        if (!QDir().mkpath(outputDir)) {
            emit notice("导出位置不可用：" + outputDir, true);
            return false;
        }
    }
    const QString instanceRoot = instanceRunDir(id);
    const QString version = packVersion.trimmed();
    const bool wantOptions = options.value("options", false).toBool();
    const bool wantMods = options.value("mods", true).toBool();
    const bool wantModsDisabled = options.value("modsDisabled", false).toBool();
    const bool wantConfig = options.value("config", true).toBool();
    const bool wantSaves = options.value("saves", false).toBool();
    const bool wantResourcepacks = options.value("resourcepacks", true).toBool();
    const bool wantShaderpacks = options.value("shaderpacks", true).toBool();
    const bool wantServers = options.value("servers", true).toBool();

    // 一次性收集任务数据，压缩在后台线程执行，避免 UI 卡顿
    struct CopyDir { QString from; QString to; QStringList filters; };
    QVector<CopyDir> dirs;
    QVector<QPair<QString, QString>> files;   // {源文件, 目标文件}
    if (wantOptions && QFile::exists(instanceRoot + "/options.txt"))
        files << qMakePair(instanceRoot + "/options.txt", QString("overrides/options.txt"));
    if (wantMods) dirs << CopyDir{instanceRoot + "/mods", "overrides/mods", {"*.jar"}};
    if (wantModsDisabled) dirs << CopyDir{instanceRoot + "/mods", "overrides/mods", {"*.jar.disabled"}};
    if (wantConfig) dirs << CopyDir{instanceRoot + "/config", "overrides/config", {}};
    if (wantSaves) dirs << CopyDir{instanceRoot + "/saves", "overrides/saves", {}};
    if (wantResourcepacks) dirs << CopyDir{instanceRoot + "/resourcepacks", "overrides/resourcepacks", {}};
    if (wantShaderpacks) dirs << CopyDir{instanceRoot + "/shaderpacks", "overrides/shaderpacks", {}};
    if (wantServers) {
        for (const char* fileName : {"servers.dat", "servers.dat_old"}) {
            if (QFile::exists(instanceRoot + "/" + fileName))
                files << qMakePair(instanceRoot + "/" + fileName, "overrides/" + QString(fileName));
        }
    }

    const auto info = instanceInfo(id);
    QJsonArray addons;
    addons << QJsonObject{{"id", "minecraft"}, {"version", info.gameVersion}};
    if (info.loader != "vanilla" && !info.loader.isEmpty()) {
        const QString loaderVersion = loaderVersionFor(id, info.loader);
        addons << QJsonObject{{"id", info.loader}, {"version", loaderVersion}};
    }
    const QByteArray packmeta = QJsonDocument(QJsonObject{
        {"formatVersion", 1},
        {"launch", QJsonObject{{"launchInfo", ""}}},
        {"addons", addons},
        {"files", QJsonArray{}}
    }).toJson(QJsonDocument::Indented);

    // 导出文件名：整合包名称[-版本].zip，重名时追加时间戳
    QString zipName = sanitizeFileName(name);
    if (!version.isEmpty()) zipName += "-" + sanitizeFileName(version);
    QString zipPath = outputDir + "/" + zipName + ".zip";
    if (QFileInfo::exists(zipPath)) {
        zipPath = outputDir + "/" + zipName + "-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".zip";
    }

    m_exportRunning = true;
    emit exportChanged();
    const QString message = "正在导出整合包：" + name;
    setStatus(message);

    QThreadPool::globalInstance()->start([this, dirs, files, packmeta, zipPath]() {
        QString error;
        std::string zipError;
        do {
            QTemporaryDir staging;
            if (!staging.isValid()) { error = "无法创建临时目录"; break; }
            const QString stageRoot = staging.path();
            const QString packmetaPath = stageRoot + "/mcbbs.packmeta";
            {
                QFile metaFile(packmetaPath);
                if (!metaFile.open(QIODevice::WriteOnly)) { error = "无法写入 mcbbs.packmeta"; break; }
                metaFile.write(packmeta);
            }
            bool ok = true;
            for (const auto& item : files) {
                QDir().mkpath(QFileInfo(stageRoot + "/" + item.second).absolutePath());
                if (!QFile::copy(item.first, stageRoot + "/" + item.second)) {
                    error = "复制文件失败：" + item.first;
                    ok = false;
                    break;
                }
            }
            if (!ok) break;
            for (const auto& dir : dirs) {
                if (!QFileInfo(dir.from).isDir()) continue;
                QDirIterator it(dir.from, dir.filters.isEmpty() ? QStringList{"*"} : dir.filters,
                                QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    it.next();
                    const QString relative = QDir(dir.from).relativeFilePath(it.filePath());
                    const QString target = stageRoot + "/" + dir.to + "/" + relative;
                    QDir().mkpath(QFileInfo(target).absolutePath());
                    if (!QFile::copy(it.filePath(), target)) {
                        error = "复制文件失败：" + it.filePath();
                        ok = false;
                        break;
                    }
                }
                if (!ok) break;
            }
            if (!ok) break;
            if (!itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), stageRoot.toStdString(), &zipError)) {
                error = "压缩失败：" + QString::fromStdString(zipError);
                break;
            }
        } while (false);
        const bool success = error.isEmpty();
        const QString resultMessage = success
            ? "整合包已导出（经典 zip 格式）：" + zipPath + "（PCL2 / HMCL 可导入）"
            : "导出整合包失败：" + error;
        m_exportRunning = false;
        emit exportChanged();
        emit notice(resultMessage, !success);
        setStatus(success ? "itsl3 已就绪" : "导出整合包失败");
    });
    return true;
}

// ---------------------------------------------------------------------------
// 实例备份与恢复（存档 / 配置 / Mod；zip 可拷到其他电脑迁移）
// ---------------------------------------------------------------------------

namespace {
QString backupsRootFor(const QString& id) {
    return AppPaths::dataRoot() + "/backups/" + id;
}

// 把实例要备份的内容收集到 staging 目录；返回各目录文件数
QJsonObject stageBackupContent(const QString& instanceRoot, const QString& stageRoot, QString* error) {
    QJsonObject counts;
    for (const QString& dirName : {"saves", "config", "mods"}) {
        const QString from = instanceRoot + "/" + dirName;
        if (!QFileInfo(from).isDir()) continue;
        const QString to = stageRoot + "/" + dirName;
        QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
        qint64 files = 0;
        while (it.hasNext()) {
            it.next();
            const QString target = to + "/" + QDir(from).relativeFilePath(it.filePath());
            QDir().mkpath(QFileInfo(target).absolutePath());
            if (!QFile::copy(it.filePath(), target)) {
                *error = "复制文件失败：" + it.filePath();
                return {};
            }
            ++files;
        }
        counts.insert(dirName, static_cast<double>(files));
    }
    for (const QString& fileName : {"options.txt", "servers.dat", "servers.dat_old"}) {
        if (QFileInfo::exists(instanceRoot + "/" + fileName))
            QFile::copy(instanceRoot + "/" + fileName, stageRoot + "/" + fileName);
    }
    return counts;
}
} // namespace

QVariantList Backend::instanceBackups(const QString& id) const {
    QVariantList out;
    const QDir dir(backupsRootFor(id));
    if (!dir.exists()) return out;
    for (const QFileInfo& fi : dir.entryInfoList({"*.zip"}, QDir::Files, QDir::Time)) {
        QVariantMap m;
        m["name"] = fi.fileName();
        m["path"] = fi.absoluteFilePath();
        m["size"] = fi.size();
        m["created"] = fi.lastModified().toString("yyyy-MM-dd HH:mm");
        out << m;
    }
    return out;
}

bool Backend::createInstanceBackup(const QString& id, const QString& label) {
    if (m_backupRunning) {
        emit notice("已有备份任务进行中，请等待完成", true);
        return false;
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    QDir().mkpath(backupsRootFor(id));
    const QString instanceRoot = instanceRunDir(id);
    const auto info = instanceInfo(id);
    const QString base = sanitizeFileName(label.isEmpty() ? id : label);
    const QString zipPath = backupsRootFor(id) + "/" + base + "-" +
                            QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".zip";

    m_backupRunning = true;
    emit backupChanged();
    markTasksCenterDirty();
    setStatus("正在备份实例：" + id);
    QThreadPool::globalInstance()->start([this, instanceRoot, zipPath, info, id, label]() {
        QString error;
        std::string zipError;
        do {
            QTemporaryDir staging;
            if (!staging.isValid()) { error = "无法创建临时目录"; break; }
            const QJsonObject staged = stageBackupContent(instanceRoot, staging.path(), &error);
            if (!error.isEmpty()) break;
            QJsonObject meta{
                {"instance", id},
                {"gameVersion", info.gameVersion},
                {"loader", info.loader},
                {"created", QDateTime::currentDateTime().toString(Qt::ISODate)},
                {"counts", staged},
                {"format", 1}
            };
            {
                QFile metaFile(staging.path() + "/backup.json");
                if (!metaFile.open(QIODevice::WriteOnly)) { error = "无法写入 backup.json"; break; }
                metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
                metaFile.close();
            }
            if (!itsl3::ZipArchive::compressDirectory(zipPath.toStdString(), staging.path().toStdString(), &zipError)) {
                error = QString::fromStdString(zipError);
            }
        } while (false);
        m_backupRunning = false;
        emit backupChanged();
        if (error.isEmpty()) {
            if (m_lastFailedKind == "backup") { m_lastFailedKind.clear(); m_lastFailedMessage.clear(); }
            emit notice("备份完成：" + zipPath, false);
        } else {
            emitErrorWithActions("备份失败：" + error + "（磁盘空间不足或文件被占用时修复后再试）", "backup", id, label);
        }
        markTasksCenterDirty();
        emit backupChanged();
        setStatus(error.isEmpty() ? "itsl3 已就绪" : "备份实例失败");
    });
    return true;
}

bool Backend::restoreInstanceBackup(const QString& id, const QString& zipPath) {
    if (m_backupRunning) {
        emit notice("已有备份任务进行中，请等待完成", true);
        return false;
    }
    if (!instanceExists(id)) {
        emit notice("实例不存在或尚未安装完成：" + id, true);
        return false;
    }
    if (!QFileInfo::exists(zipPath)) {
        emit notice("备份文件不存在：" + zipPath, true);
        return false;
    }
    const QString instanceRoot = instanceRunDir(id);
    m_backupRunning = true;
    emit backupChanged();
    setStatus("正在恢复备份到 " + id + "…");
    QThreadPool::globalInstance()->start([this, instanceRoot, zipPath, id]() {
        QString error;
        do {
            std::string zipError;
            QTemporaryDir extract;
            if (!extract.isValid()) { error = "无法创建临时目录"; break; }
            if (!itsl3::ZipArchive::extractAll(zipPath.toStdString(), extract.path().toStdString(), &zipError)) {
                error = "备份文件无法读取：" + QString::fromStdString(zipError);
                break;
            }
            QFile metaFile(extract.path() + "/backup.json");
            if (!metaFile.open(QIODevice::ReadOnly)) {
                error = "这不是 itsl3 的实例备份（缺少 backup.json）";
                break;
            }
            const auto meta = QJsonDocument::fromJson(metaFile.readAll()).object();
            if (meta.isEmpty()) { error = "备份元数据损坏"; break; }

            // 恢复前自动做一份安全备份，防止误恢复
            {
                QDir().mkpath(backupsRootFor(id));
                const QString safetyZip = backupsRootFor(id) + "/pre-restore-" +
                                          QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".zip";
                QTemporaryDir safetyStage;
                QString stageError;
                stageBackupContent(instanceRoot, safetyStage.path(), &stageError);
                if (stageError.isEmpty()) {
                    itsl3::ZipArchive::compressDirectory(safetyZip.toStdString(),
                                                         safetyStage.path().toStdString(), &zipError);
                }
            }
            // 替换备份中包含的内容目录
            for (const QString& dirName : {"saves", "config", "mods"}) {
                if (!QFileInfo::exists(extract.path() + "/" + dirName)) continue;
                if (QFileInfo(instanceRoot + "/" + dirName).isDir()
                    && !QDir(instanceRoot + "/" + dirName).removeRecursively()) {
                    error = "无法清空旧内容：" + dirName + "（可能被游戏或杀毒软件占用）";
                    break;
                }
                copyDirectory(extract.path() + "/" + dirName, instanceRoot + "/" + dirName);
            }
            if (!error.isEmpty()) break;
            for (const QString& fileName : {"options.txt", "servers.dat", "servers.dat_old"}) {
                if (QFileInfo::exists(extract.path() + "/" + fileName))
                    QFile::remove(instanceRoot + "/" + fileName);
                QFile::copy(extract.path() + "/" + fileName, instanceRoot + "/" + fileName);
            }
        } while (false);
        m_backupRunning = false;
        emit backupChanged();
        if (error.isEmpty()) {
            emit notice("备份已恢复到实例：" + id, false);
        } else {
            emitErrorWithActions("恢复备份失败：" + error, "backup", id);
        }
        setStatus(error.isEmpty() ? "itsl3 已就绪" : "恢复备份失败");
    });
    return true;
}

bool Backend::deleteInstanceBackup(const QString& id, const QString& fileName) {
    const QString path = backupsRootFor(id) + "/" + fileName;
    if (!QFileInfo::exists(path)) {
        emit notice("备份不存在：" + fileName, true);
        return false;
    }
    if (!QFile::remove(path)) {
        emit notice("删除备份失败：" + path, true);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 导入已有游戏实例（官方启动器 / PCL / HMCL 等的 .minecraft 目录）
// ---------------------------------------------------------------------------

namespace {
// 归一化用户选择的目录：FolderDialog 可能返回 file:///D:/... 形式的 URL，
// Qt 在 Windows 上还可能解析成 "/D:/..." 这种多余前导斜杠的路径
QString normalizeLocalPath(const QString& raw) {
    QString path = raw;
    if (path.startsWith("file://", Qt::CaseInsensitive)) path = QUrl(path).toLocalFile();
    path.replace('\\', '/');
    static const QRegularExpression winDrive(QStringLiteral("^/[A-Za-z]:/"));
    const auto m = winDrive.match(path);
    if (m.hasMatch()) path.remove(0, 1); // "/D:/x" -> "D:/x"
    while (path.endsWith('/') && path.size() > 3) path.chop(1);
    return path;
}

// 在所选目录下定位真正的游戏根目录（含 versions/ 的那一层）：
// 依次尝试所选目录本身、.minecraft 子目录、以及一级子目录（PCL2 整合包常见布局）
QString resolveGameRoot(const QString& selected, QStringList* tried = nullptr) {
    const QString sel = normalizeLocalPath(selected);
    if (sel.isEmpty()) return QString();
    const QStringList candidates = {
        sel,
        sel + "/.minecraft",
        sel + "/minecraft",
    };
    for (const QString& c : candidates) {
        if (tried) tried->append(c);
        if (QFileInfo::exists(c + "/versions")) return c;
    }
    const QDir selDir(sel);
    if (!selDir.exists()) return QString();
    for (const QFileInfo& entry : selDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QStringList nested = { entry.absoluteFilePath(), entry.absoluteFilePath() + "/.minecraft" };
        for (const QString& c : nested) {
            if (tried) tried->append(c);
            if (QFileInfo::exists(c + "/versions")) return c;
        }
    }
    return QString();
}
} // namespace

QVariantList Backend::scanExternalGames(const QString& gameRoot) const {
    QVariantList out;
    const QString root = resolveGameRoot(gameRoot);
    if (root.isEmpty()) return out;
    const QDir versionsDir(root + "/versions");
    for (const QFileInfo& entry : versionsDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dirName = entry.fileName();
        const QString jsonPath = entry.absoluteFilePath() + "/" + dirName + ".json";
        if (!QFileInfo::exists(jsonPath)) continue;
        QFile jsonFile(jsonPath);
        if (!jsonFile.open(QIODevice::ReadOnly)) continue;
        const auto json = QJsonDocument::fromJson(jsonFile.readAll()).object();
        if (json.isEmpty()) continue;
        QVariantMap m;
        m["dir"] = entry.absoluteFilePath();
        m["root"] = root;
        m["id"] = json.value("id").toString(dirName);
        m["gameVersion"] = json.value("inheritsFrom").toString(json.value("id").toString(dirName));
        // 加载器识别：与实例页展示一致的启发式
        const QString mainClass = json.value("mainClass").toString();
        const QJsonArray libs = json.value("libraries").toArray();
        QString loader = "vanilla";
        for (const auto& lib : libs) {
            const QString name = lib.toObject().value("name").toString();
            if (name.contains("fabric-loader")) { loader = "fabric"; break; }
            if (name.contains("forge") || name.contains("neoforge")) { loader = name.contains("neoforge") ? "neoforge" : "forge"; break; }
            if (name.contains("quilt-loader")) { loader = "quilt"; break; }
        }
        if (loader == "vanilla" && (mainClass.contains("fabric", Qt::CaseInsensitive) || mainClass.contains("knot"))) loader = "fabric";
        if (loader == "vanilla" && (mainClass.contains("forge", Qt::CaseInsensitive) || mainClass.contains("NeoForge", Qt::CaseInsensitive))) loader = "forge";
        if (loader == "vanilla" && mainClass.contains("quilt", Qt::CaseInsensitive)) loader = "quilt";
        m["loader"] = loader;
        // 内容探测：优先版本隔离目录（PCL/HMCL 默认），否则共享目录
        const bool isolatedSaves = QFileInfo(entry.absoluteFilePath() + "/saves").isDir();
        const bool sharedSaves = QFileInfo(root + "/saves").isDir();
        m["saves"] = isolatedSaves ? QStringLiteral("本版本目录") : (sharedSaves ? QStringLiteral("游戏根目录 saves/") : QString());
        const bool isolatedMods = QFileInfo(entry.absoluteFilePath() + "/mods").isDir();
        const bool sharedMods = QFileInfo(root + "/mods").isDir();
        m["mods"] = isolatedMods ? QStringLiteral("本版本目录") : (sharedMods ? QStringLiteral("游戏根目录 mods/") : QString());
        m["hasJar"] = QFileInfo::exists(entry.absoluteFilePath() + "/" + dirName + ".jar");
        out << m;
    }
    return out;
}

bool Backend::importExternalGame(const QString& versionDir, const QString& gameRoot, bool link) {
    const QString versionPath = normalizeLocalPath(versionDir);
    const QString contentRoot = resolveGameRoot(gameRoot); // 共享 saves/mods/config 所在的游戏根目录
    if (!QFileInfo::exists(versionPath)) {
        emit notice("版本目录不存在：" + versionPath, true);
        return false;
    }
    const QString dirName = QDir(versionPath).dirName();
    const QString jsonPath = versionPath + "/" + dirName + ".json";
    if (!QFileInfo::exists(jsonPath)) {
        emit notice("目录里没有版本 JSON：" + dirName, true);
        return false;
    }
    QFile jsonFile(jsonPath);
    if (!jsonFile.open(QIODevice::ReadOnly)) {
        emit notice("无法读取版本 JSON：" + jsonPath, true);
        return false;
    }
    const auto json = QJsonDocument::fromJson(jsonFile.readAll()).object();
    if (json.isEmpty()) {
        emit notice("版本 JSON 格式错误：" + jsonPath, true);
        return false;
    }
    const QString id = json.value("id").toString(dirName);
    if (QFileInfo::exists(AppPaths::versionsDir() + "/" + id) || instanceExists(id)) {
        emit notice("itsl3 中已存在同名版本：" + id + "，请先重命名旧实例", true);
        return false;
    }
    // 拷贝版本链（inheritsFrom 的父版本一并导入，父版本与所选版本同在 versions/ 目录）
    QDir().mkpath(AppPaths::versionsDir() + "/" + id);
    copyDirectory(versionPath, AppPaths::versionsDir() + "/" + id);
    const QString versionsDirOfVersion = QFileInfo(versionPath).absolutePath();
    QString parent = json.value("inheritsFrom").toString();
    int chainGuard = 0;
    while (!parent.isEmpty() && chainGuard++ < 10) {
        const QString localParent = AppPaths::versionsDir() + "/" + parent;
        const QString externalParent = versionsDirOfVersion + "/" + parent;
        if (QFileInfo::exists(localParent + "/" + parent + ".json")) break; // 本地已有该父版本
        if (!QFileInfo::exists(externalParent)) break;
        QDir().mkpath(localParent);
        copyDirectory(externalParent, localParent);
        QFile parentJson(localParent + "/" + parent + ".json");
        parent = parentJson.open(QIODevice::ReadOnly)
            ? QJsonDocument::fromJson(parentJson.readAll()).object().value("inheritsFrom").toString()
            : QString();
    }
    if (link) {
        // 引用模式：不复制游戏内容，登记运行目录后直接使用原文件夹
        // 运行目录 = 版本目录里已隔离出 saves/mods 则用版本目录，否则用游戏根目录（与扫描探测一致）
        QString runDir = contentRoot.isEmpty() ? versionPath : contentRoot;
        for (const QString& probe : {"saves", "mods", "config", "options.txt"}) {
            if (QFileInfo::exists(versionPath + "/" + probe)) { runDir = versionPath; break; }
        }
        QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
        ini.setValue("external/runDir", runDir);
        ini.setValue("external/versionSource", versionPath);
        ini.sync();
        m_repository.refreshInstalled();
        emit notice("已添加版本：" + id + "（直接使用原目录 " + runDir + "，不复制文件）", false);
        return true;
    }
    // 建实例目录：版本隔离内容优先，其次共享目录
    QDir().mkpath(AppPaths::instanceDir(id));
    const QString instanceRoot = AppPaths::instanceDir(id);
    for (const QString& dirName2 : {"saves", "config", "mods", "resourcepacks", "shaderpacks"}) {
        const QString isolated = versionPath + "/" + dirName2;
        const QString shared = contentRoot + "/" + dirName2;
        if (QFileInfo::exists(isolated)) copyDirectory(isolated, instanceRoot + "/" + dirName2);
        else if (QFileInfo::exists(shared)) copyDirectory(shared, instanceRoot + "/" + dirName2);
    }
    for (const QString& fileName : {"options.txt", "servers.dat", "servers.dat_old"}) {
        const QString src = QFileInfo::exists(versionPath + "/" + fileName)
            ? versionPath + "/" + fileName
            : (!contentRoot.isEmpty() && QFileInfo::exists(contentRoot + "/" + fileName) ? contentRoot + "/" + fileName : QString());
        if (!src.isEmpty() && !QFileInfo::exists(instanceRoot + "/" + fileName)) QFile::copy(src, instanceRoot + "/" + fileName);
    }
    m_repository.refreshInstalled();
    emit notice("已导入版本：" + id + "（Mod、存档与配置已一并导入）", false);
    return true;
}

bool Backend::isExternalInstance(const QString& id) const {
    if (!QFileInfo::exists(AppPaths::instanceConfigPath(id))) return false;
    QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    const QString runDir = ini.value("external/runDir").toString();
    return !runDir.isEmpty();
}

QString Backend::externalRunDir(const QString& id) const {
    if (!QFileInfo::exists(AppPaths::instanceConfigPath(id))) return QString();
    QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    return ini.value("external/runDir").toString();
}

QString Backend::instanceRunDir(const QString& id) const {
    const QString ext = externalRunDir(id);
    if (!ext.isEmpty() && QFileInfo::exists(ext)) return ext;
    const QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
    if (!ini.value("instance/isolated", true).toBool()) return AppPaths::versionsDir() + "/" + id;
    return AppPaths::instanceDir(id);
}

QString Backend::loaderVersionFor(const QString& instanceId, const QString& loader) const {
    const QString path = AppPaths::versionsDir() + "/" + instanceId + "/" + instanceId + ".json";
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
        const auto json = QJsonDocument::fromJson(file.readAll()).object();
        for (const auto& library : json.value("libraries").toArray()) {
            const QString name = library.toObject().value("name").toString();
            if (loader == "fabric" && name.startsWith("net.fabricmc:fabric-loader:")) {
                return name.section(':', 2, 2);
            }
            if (loader == "quilt" && name.startsWith("org.quiltmc:quilt-loader:")) {
                return name.section(':', 2, 2);
            }
            if (loader == "forge" && name.startsWith("net.minecraftforge:forge:")) {
                return name.section(':', 2, 2).section('-', 0, 0);
            }
            if (loader == "neoforge" && name.startsWith("net.neoforged:neoforge:")) {
                return name.section(':', 2, 2);
            }
        }
    }
    // Forge 系版本号通常写在版本 ID 中（如 1.20.1-forge-47.2.0）
    const QStringList parts = instanceId.split('-');
    for (int i = 0; i < parts.size(); ++i) {
        const QString lower = parts[i].toLower();
        if ((lower == loader || (loader == "neoforge" && lower == "neoforge")) && i + 1 < parts.size()) {
            return parts.mid(i + 1).join('-');
        }
    }
    return {};
}

Backend::InstanceInfo Backend::instanceInfo(const QString& instanceId) const {
    InstanceInfo info;
    const QSettings ini(AppPaths::instanceConfigPath(instanceId), QSettings::IniFormat);
    info.gameVersion = ini.value("pack/gameVersion").toString().trimmed();
    info.loader = ini.value("pack/loader").toString().trimmed().toLower();
    if (!info.gameVersion.isEmpty() && !info.loader.isEmpty()) return info;

    QString current = instanceId;
    QString root = instanceId;
    QJsonObject first;
    bool firstSeen = false;
    QSet<QString> seen;
    for (int depth = 0; depth < 10 && !current.isEmpty() && !seen.contains(current); ++depth) {
        seen.insert(current);
        QFile file(AppPaths::versionsDir() + "/" + current + "/" + current + ".json");
        if (!file.open(QIODevice::ReadOnly)) break;
        const auto json = QJsonDocument::fromJson(file.readAll()).object();
        if (!firstSeen) {
            first = json;
            firstSeen = true;
        }
        root = current;
        const QString parent = json.value("inheritsFrom").toString();
        if (parent.isEmpty()) break;
        current = parent;
    }
    if (info.gameVersion.isEmpty()) info.gameVersion = root;
    if (info.loader.isEmpty()) {
        const QString idLower = instanceId.toLower();
        const QString mainClass = first.value("mainClass").toString().toLower();
        bool neoLibrary = false;
        for (const auto& library : first.value("libraries").toArray()) {
            if (library.toObject().value("name").toString().contains("neoforged", Qt::CaseInsensitive)) {
                neoLibrary = true;
                break;
            }
        }
        if (idLower.contains("fabric") || mainClass.contains("fabricmc")) info.loader = "fabric";
        else if (idLower.contains("quilt") || mainClass.contains("quiltmc")) info.loader = "quilt";
        else if (idLower.contains("neoforge") || mainClass.contains("neoforge") || neoLibrary) info.loader = "neoforge";
        else if (idLower.contains("forge") || mainClass.contains("bootstraplauncher")) info.loader = "forge";
        else info.loader = "vanilla";
    }
    return info;
}

QString Backend::instanceSummary(const QString& id) const {
    if (id.isEmpty()) return "尚未选择实例";
    const auto info = instanceInfo(id);
    QString loader = info.loader;
    if (loader == "vanilla") loader = "原版";
    else if (loader == "fabric") loader = "Fabric";
    else if (loader == "quilt") loader = "Quilt";
    else if (loader == "forge") loader = "Forge";
    else if (loader == "neoforge") loader = "NeoForge";
    return QString("MC %1 · %2").arg(info.gameVersion.isEmpty() ? "?" : info.gameVersion, loader);
}

// ---------------------------------------------------------------------------
// 账号与启动
// ---------------------------------------------------------------------------

bool Backend::setWallpaper(const QString& path) {
    const QFileInfo info(path);
    if (!info.exists()) {
        emit notice("所选背景文件不存在", true);
        return false;
    }
    const QStringList allowed = {"png", "jpg", "jpeg", "webp", "bmp"};
    const QString suffix = info.suffix().toLower();
    if (!allowed.contains(suffix)) {
        emit notice("背景仅支持 PNG / JPG / WebP / BMP 图片", true);
        return false;
    }
    QDir cache(AppPaths::dataRoot() + "/cache");
    if (!cache.mkpath(".")) {
        emit notice("无法创建缓存目录：" + cache.absolutePath(), true);
        return false;
    }
    for (const QString& ext : allowed) QFile::remove(cache.filePath("wallpaper." + ext));
    const QString target = cache.filePath("wallpaper." + (suffix == "jpeg" ? "jpg" : suffix));
    if (!QFile::copy(path, target)) {
        emit notice("复制背景图片失败（目标：" + target + "）", true);
        return false;
    }
    setSetting("ui/wallpaper", target);
    emit notice("背景图片已更新", false);
    return true;
}

void Backend::clearWallpaper() {
    const QDir cache(AppPaths::dataRoot() + "/cache");
    for (const QString& ext : {"png", "jpg", "jpeg", "webp", "bmp"}) QFile::remove(cache.filePath("wallpaper." + ext));
    setSetting("ui/wallpaper", "");
}

void Backend::addOfflineAccount(const QString& name) {
    QString error;
    const auto account = m_accounts.addOffline(name.trimmed(), &error);
    if (account.isEmpty()) {
        emit notice(error, true);
        return;
    }
    emit accountsChanged();
    emit notice("离线账号已创建", false);
}

void Backend::selectAccount(const QString& id) {
    m_accounts.setCurrent(id);
    emit accountsChanged();
}

void Backend::removeAccount(const QString& id) {
    m_accounts.remove(id);
    emit accountsChanged();
}

void Backend::authenticateExternal(const QString& server, const QString& username,
                                   const QString& password, const QString& authlibPath) {
    if (server.isEmpty() || username.isEmpty() || password.isEmpty()) {
        emit notice("皮肤站地址、用户名和密码不能为空", true);
        return;
    }
    if (!QFile::exists(authlibPath)) {
        emit notice("请选择有效的 authlib-injector.jar；密码不会写入磁盘", true);
        return;
    }
    QString base = server.trimmed();
    while (base.endsWith('/')) base.chop(1);
    QUrl url(base + "/authserver/authenticate");
    if (!url.isValid() || url.scheme().isEmpty()) {
        emit notice("皮肤站地址格式不正确", true);
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.1.0");
    const QJsonObject body{
        {"agent", QJsonObject{{"name", "Minecraft"}, {"version", 1}}},
        {"username", username}, {"password", password}, {"requestUser", true},
        {"clientToken", QUuid::createUuid().toString(QUuid::WithoutBraces)}
    };
    setStatus("正在登录外置账号…");
    auto* reply = m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, base, authlibPath]() {
        const auto data = reply->readAll();
        const auto error = reply->error();
        const auto errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            const auto apiMessage = QJsonDocument::fromJson(data).object().value("errorMessage").toString();
            emit notice("外置登录失败：" + (apiMessage.isEmpty() ? errorText : apiMessage), true);
            setStatus("外置登录失败");
            return;
        }
        const auto root = QJsonDocument::fromJson(data).object();
        auto profile = root.value("selectedProfile").toObject();
        if (profile.isEmpty()) {
            const auto profiles = root.value("availableProfiles").toArray();
            if (!profiles.isEmpty()) profile = profiles.first().toObject();
        }
        const auto token = root.value("accessToken").toString();
        if (profile.isEmpty() || token.isEmpty()) {
            emit notice("皮肤站未返回角色或访问令牌", true);
            return;
        }
        m_accounts.addExternal(profile.value("name").toString(), profile.value("id").toString(),
                               token, base, authlibPath);
        emit accountsChanged();
        setStatus("外置账号登录成功");
        emit notice("外置账号登录成功，密码未保存", false);
    });
}

// ---------------------------------------------------------------------------
// 微软正版登录（OAuth 2.0 设备码 → Xbox Live → XSTS → Minecraft 服务）
// ---------------------------------------------------------------------------

void Backend::requestAuth(const QByteArray& method, const QUrl& url, const QByteArray& body,
                          const QList<QPair<QByteArray, QByteArray>>& headers,
                          std::function<void(const QJsonObject&, int, const QString&)> done) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.2.0");
    request.setTransferTimeout(20000);
    for (const auto& header : headers) request.setRawHeader(header.first, header.second);
    QNetworkReply* reply = method == "POST" ? m_network.post(request, body) : m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [reply, done]() {
        const auto data = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString transportError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        reply->deleteLater();
        QJsonObject json;
        const auto document = QJsonDocument::fromJson(data);
        if (document.isObject()) json = document.object();
        done(json, status, transportError);
    });
}

void Backend::copyText(const QString& text) {
    if (auto* clipboard = QGuiApplication::clipboard()) clipboard->setText(text);
}

void Backend::notify(const QString& message, bool error) {
    emit notice(message, error);
}

void Backend::emitErrorWithActions(const QString& message, const QString& kind, const QString& id, const QString& label) {
    m_lastFailedKind = kind;
    m_lastFailedId = id;
    m_lastFailedLabel = label;
    m_lastFailedMessage = message;
    markTasksCenterDirty();
    QVariantList actions;
    if (kind == "install" || kind == "repair" || kind == "backup" || kind == "terracotta" || kind == "launch")
        actions << QVariantMap{{"id", "retry"}, {"label", "重试"}};
    actions << QVariantMap{{"id", "openLogs"}, {"label", "打开日志文件夹"}};
    emit actionNotice(message, true, actions);
}

void Backend::runNoticeAction(const QString& actionId) {
    if (actionId == "openLogs") {
        const QString dir = AppPaths::logsDir();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
        return;
    }
    if (actionId != "retry") return;
    const QString kind = m_lastFailedKind;
    if (kind == "install") {
        if (!m_repository.retryLastInstall()) emit notice("没有可重试的安装任务", true);
        return;
    }
    if (kind == "repair") {
        if (m_lastFailedId.isEmpty() || m_repair.running()) return;
        m_repair.start(m_lastFailedId, m_repository.sourceMode());
        emit repairChanged();
        emit notice("正在重新检查并修复 " + m_lastFailedId, false);
        return;
    }
    if (kind == "backup") {
        if (backupRunning()) { emit notice("有备份任务正在进行", true); return; }
        createInstanceBackup(m_lastFailedId, m_lastFailedLabel);
        return;
    }
    if (kind == "terracotta") {
        m_terracotta.retry();
        return;
    }
    if (kind == "launch") {
        if (!m_lastFailedId.isEmpty()) launch(m_lastFailedId);
        return;
    }
}

void Backend::markTasksCenterDirty() {
    if (!m_tasksTimer) {
        m_tasksTimer = new QTimer(this);
        m_tasksTimer->setInterval(300);
        m_tasksTimer->setSingleShot(true);
        connect(m_tasksTimer, &QTimer::timeout, this, &Backend::tasksCenterChanged);
    }
    m_tasksTimer->start();
}

QVariantList Backend::tasksCenter() {
    QVariantList out;
    const auto failedEntry = [&](const QString& title, const QString& gotoPage) {
        out << QVariantMap{
            {"id", "failed-" + m_lastFailedKind}, {"kind", m_lastFailedKind},
            {"title", title}, {"status", "failed"}, {"failed", true},
            {"progress", -1}, {"detail", m_lastFailedMessage}, {"gotoPage", gotoPage}
        };
    };
    // 版本 / 内容安装与下载
    if (m_repository.busy()) {
        out << QVariantMap{
            {"id", "install"}, {"kind", "install"},
            {"title", m_repository.status()},
            {"status", m_repository.paused() ? "paused" : "running"},
            {"progress", m_repository.progress()}, {"detail", m_repository.speed()},
            {"failed", false}, {"gotoPage", "downloads"}
        };
    } else if (m_lastFailedKind == "install" && !m_lastFailedMessage.isEmpty()) {
        failedEntry("上次安装未完成", "downloads");
    }
    // 整合包安装（多阶段）
    if (m_pack.active) {
        out << QVariantMap{
            {"id", "pack"}, {"kind", "pack"},
            {"title", m_contentStatus.isEmpty() ? ("整合包「" + m_pack.displayName + "」安装中") : m_contentStatus},
            {"status", "running"}, {"progress", -1}, {"failed", false}, {"gotoPage", "downloads"}
        };
    }
    // 文件校验与修复
    if (m_repair.running()) {
        out << QVariantMap{
            {"id", "repair"}, {"kind", "repair"},
            {"title", m_repair.status().isEmpty() ? "正在检查游戏文件" : m_repair.status()},
            {"status", "running"}, {"progress", -1},
            {"detail", m_repair.report().value("target").toString()}, {"failed", false}, {"gotoPage", "instances"}
        };
    } else if (m_lastFailedKind == "repair" && !m_lastFailedMessage.isEmpty()) {
        failedEntry("上次文件修复未完成", "instances");
    }
    // 备份 / 恢复
    if (m_backupRunning) {
        out << QVariantMap{
            {"id", "backup"}, {"kind", "backup"},
            {"title", status().contains("恢复") ? "正在恢复备份" : "正在备份实例"},
            {"status", "running"}, {"progress", -1}, {"failed", false}, {"gotoPage", "instances"}
        };
    } else if (m_lastFailedKind == "backup" && !m_lastFailedMessage.isEmpty()) {
        failedEntry("上次备份未完成", "instances");
    }
    // 陶瓦联机核心下载
    if (m_terracotta.installing()) {
        out << QVariantMap{
            {"id", "terracotta"}, {"kind", "terracotta"},
            {"title", m_terracotta.status()},
            {"status", "running"}, {"progress", m_terracotta.progress()},
            {"detail", "陶瓦联机核心"}, {"failed", false}, {"gotoPage", "multiplayer"}
        };
    } else if (m_lastFailedKind == "terracotta" && !m_lastFailedMessage.isEmpty()) {
        failedEntry("陶瓦联机核心准备失败", "multiplayer");
    }
    // Java 运行时下载
    if (m_java.downloading()) {
        out << QVariantMap{
            {"id", "java"}, {"kind", "java"},
            {"title", m_java.status().isEmpty() ? "正在下载 Java 运行时" : m_java.status()},
            {"status", "running"}, {"progress", m_java.progress()}, {"failed", false}, {"gotoPage", "settings"}
        };
    }
    // 启动器更新下载
    if (m_updateDownloading) {
        out << QVariantMap{
            {"id", "update"}, {"kind", "update"},
            {"title", m_updateStatus.isEmpty() ? "正在下载启动器更新" : m_updateStatus},
            {"status", "running"}, {"progress", m_updateProgress}, {"failed", false}, {"gotoPage", "settings"}
        };
    }
    return out;
}

QString Backend::instanceDir(const QString& id) const {
    return instanceRunDir(id);
}

void Backend::finishMicrosoftError(const QString& message) {
    ++m_msGeneration;
    if (m_msTimer) m_msTimer->stop();
    m_msDeviceCode.clear();
    m_msState = {{"active", false}, {"userCode", ""}, {"verificationUri", ""}, {"message", ""}, {"error", message}};
    emit microsoftLoginChanged();
    setStatus("微软登录未完成");
    emit notice(message, true);
}

void Backend::startMicrosoftLogin() {
    if (m_msState.value("active").toBool()) return;
    ++m_msGeneration;
    const int generation = m_msGeneration;
    if (m_msTimer) m_msTimer->stop();
    m_msDeviceCode.clear();
    m_msState = {{"active", true}, {"userCode", ""}, {"verificationUri", ""}, {"message", "正在向微软请求设备码…"}, {"error", ""}};
    emit microsoftLoginChanged();
    setStatus("正在请求微软登录验证码…");
    const QByteArray body = formEncode({{"client_id", kMsClientId}, {"scope", kMsScope}});
    requestAuth("POST", QUrl(kMsDeviceCodeUrl), body, formHeaders(),
        [this, generation](const QJsonObject& json, int status, const QString& transportError) {
            if (generation != m_msGeneration) return;
            const QString code = json.value("user_code").toString();
            if (status < 200 || status >= 300 || code.isEmpty()) {
                QString detail = json.value("error_description").toString();
                if (detail.isEmpty()) detail = json.value("error").toString();
                if (detail.isEmpty()) detail = transportError.isEmpty() ? "HTTP " + QString::number(status) : transportError;
                finishMicrosoftError("获取微软登录验证码失败：" + detail);
                return;
            }
            m_msDeviceCode = json.value("device_code").toString();
            m_msInterval = qMax(1, json.value("interval").toInt(5));
            m_msExpiresAt = QDateTime::currentMSecsSinceEpoch()
                + qMax(60, json.value("expires_in").toInt(900)) * 1000LL;
            m_msState = {
                {"active", true},
                {"userCode", code},
                {"verificationUri", json.value("verification_uri").toString("https://www.microsoft.com/link")},
                {"message", "在浏览器完成微软登录后会自动继续"},
                {"error", ""}
            };
            emit microsoftLoginChanged();
            setStatus("等待完成微软登录验证…");
            if (m_msTimer) m_msTimer->start(m_msInterval * 1000);
        });
}

void Backend::cancelMicrosoftLogin() {
    if (!m_msState.value("active").toBool()) {
        if (!m_msState.value("error").toString().isEmpty()) {
            m_msState["error"] = "";
            emit microsoftLoginChanged();
        }
        return;
    }
    ++m_msGeneration;
    if (m_msTimer) m_msTimer->stop();
    m_msDeviceCode.clear();
    m_msState = {{"active", false}, {"userCode", ""}, {"verificationUri", ""}, {"message", ""}, {"error", ""}};
    emit microsoftLoginChanged();
    setStatus("已取消微软登录");
}

void Backend::pollMicrosoftToken() {
    if (!m_msState.value("active").toBool() || m_msDeviceCode.isEmpty()) return;
    if (QDateTime::currentMSecsSinceEpoch() >= m_msExpiresAt) {
        finishMicrosoftError("微软登录验证码已过期，请重新开始");
        return;
    }
    const int generation = m_msGeneration;
    const QByteArray body = formEncode({
        {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"},
        {"client_id", kMsClientId},
        {"device_code", m_msDeviceCode.toUtf8()}
    });
    requestAuth("POST", QUrl(kMsTokenUrl), body, formHeaders(),
        [this, generation](const QJsonObject& json, int status, const QString& transportError) {
            if (generation != m_msGeneration) return;
            const QString accessToken = json.value("access_token").toString();
            if (status >= 200 && status < 300 && !accessToken.isEmpty()) {
                if (m_msTimer) m_msTimer->stop();
                const QString refreshToken = json.value("refresh_token").toString();
                m_msState["message"] = "登录成功，正在验证 Xbox 与 Minecraft 档案…";
                emit microsoftLoginChanged();
                msStepXbox(accessToken, refreshToken, QString(), generation, true,
                    [this, generation](bool ok, const QString& error, const QJsonObject& account) {
                        if (generation != m_msGeneration) return;
                        if (!ok) {
                            finishMicrosoftError(error);
                            return;
                        }
                        m_msDeviceCode.clear();
                        m_msState = {{"active", false}, {"userCode", ""}, {"verificationUri", ""}, {"message", ""}, {"error", ""}};
                        emit microsoftLoginChanged();
                        setStatus("微软正版账号登录成功");
                        emit notice("微软正版账号登录成功：" + account.value("name").toString(), false);
                    });
                return;
            }
            const QString error = json.value("error").toString();
            if (error == "authorization_pending") {
                if (m_msTimer) m_msTimer->start(m_msInterval * 1000);
                return;
            }
            if (error == "slow_down") {
                m_msInterval += 5;
                if (m_msTimer) m_msTimer->start(m_msInterval * 1000);
                return;
            }
            if (error == "expired_token") {
                finishMicrosoftError("微软登录验证码已过期，请重新开始");
                return;
            }
            if (error == "access_denied" || error == "authorization_declined") {
                finishMicrosoftError("已取消微软登录授权");
                return;
            }
            QString detail = json.value("error_description").toString();
            if (detail.isEmpty()) detail = error.isEmpty() ? transportError : error;
            if (detail.isEmpty()) detail = "HTTP " + QString::number(status);
            finishMicrosoftError("微软登录失败：" + detail);
        });
}

void Backend::refreshMicrosoftAccount(const QString& accountId, MsAuthDone done) {
    const QJsonObject account = m_accounts.byId(accountId);
    const QString refreshToken = account.value("refreshToken").toString();
    if (account.isEmpty() || account.value("type").toString() != "microsoft") {
        done(false, "微软账号不存在", QJsonObject());
        return;
    }
    if (refreshToken.isEmpty()) {
        done(false, "缺少刷新令牌，请重新登录", QJsonObject());
        return;
    }
    const QByteArray body = formEncode({
        {"client_id", kMsClientId},
        {"grant_type", "refresh_token"},
        {"refresh_token", refreshToken.toUtf8()},
        {"scope", kMsScope}
    });
    requestAuth("POST", QUrl(kMsTokenUrl), body, formHeaders(),
        [this, accountId, refreshToken, done](const QJsonObject& json, int status, const QString& transportError) {
            const QString accessToken = json.value("access_token").toString();
            if (status < 200 || status >= 300 || accessToken.isEmpty()) {
                const QString error = json.value("error").toString();
                QString detail = error == "invalid_grant" ? "登录凭据已过期，请重新登录" : error;
                if (detail.isEmpty()) detail = transportError.isEmpty() ? "HTTP " + QString::number(status) : transportError;
                done(false, detail, QJsonObject());
                return;
            }
            const QString newRefresh = json.value("refresh_token").toString(refreshToken);
            msStepXbox(accessToken, newRefresh, accountId, 0, false, done);
        });
}

void Backend::msStepXbox(const QString& msAccess, const QString& msRefresh, const QString& existingId,
                         int generation, bool interactive, MsAuthDone done) {
    if (interactive && generation != m_msGeneration) return;
    const QJsonObject payload{
        {"Properties", QJsonObject{
            {"AuthMethod", "RPS"},
            {"SiteName", "user.auth.xboxlive.com"},
            {"RpsTicket", "d=" + msAccess}
        }},
        {"RelyingParty", "http://auth.xboxlive.com"},
        {"TokenType", "JWT"}
    };
    auto headers = jsonHeaders();
    headers.append(QPair<QByteArray, QByteArray>{"x-xbl-contract-version", "1"});
    requestAuth("POST", QUrl("https://user.auth.xboxlive.com/user/authenticate"),
                QJsonDocument(payload).toJson(QJsonDocument::Compact), headers,
        [this, msRefresh, existingId, generation, interactive, done](const QJsonObject& json, int status, const QString& transportError) {
            if (interactive && generation != m_msGeneration) return;
            const QString token = json.value("Token").toString();
            const QString uhs = xuiUhs(json);
            if (status < 200 || status >= 300 || token.isEmpty() || uhs.isEmpty()) {
                const qint64 xerr = json.value("XErr").toVariant().toLongLong();
                QString detail = xboxErrorText(xerr);
                if (detail.isEmpty()) detail = "Xbox Live 认证失败" + (transportError.isEmpty() ? "（HTTP " + QString::number(status) + "）" : "：" + transportError);
                done(false, detail, QJsonObject());
                return;
            }
            msStepXsts(token, uhs, msRefresh, existingId, generation, interactive, done);
        });
}

void Backend::msStepXsts(const QString& xblToken, const QString& uhs, const QString& msRefresh,
                         const QString& existingId, int generation, bool interactive, MsAuthDone done) {
    if (interactive && generation != m_msGeneration) return;
    const QJsonObject payload{
        {"Properties", QJsonObject{
            {"SandboxId", "RETAIL"},
            {"UserTokens", QJsonArray{xblToken}}
        }},
        {"RelyingParty", "rp://api.minecraftservices.com/"},
        {"TokenType", "JWT"}
    };
    requestAuth("POST", QUrl("https://xsts.auth.xboxlive.com/xsts/authorize"),
                QJsonDocument(payload).toJson(QJsonDocument::Compact), jsonHeaders(),
        [this, uhs, msRefresh, existingId, generation, interactive, done](const QJsonObject& json, int status, const QString& transportError) {
            if (interactive && generation != m_msGeneration) return;
            const QString token = json.value("Token").toString();
            QString xstsUhs = xuiUhs(json);
            if (xstsUhs.isEmpty()) xstsUhs = uhs;
            if (status < 200 || status >= 300 || token.isEmpty()) {
                const qint64 xerr = json.value("XErr").toVariant().toLongLong();
                QString detail = xboxErrorText(xerr);
                if (detail.isEmpty()) detail = "Xbox XSTS 认证失败" + (transportError.isEmpty() ? "（HTTP " + QString::number(status) + "）" : "：" + transportError);
                done(false, detail, QJsonObject());
                return;
            }
            msStepMcLogin(token, xstsUhs, msRefresh, existingId, generation, interactive, done);
        });
}

void Backend::msStepMcLogin(const QString& xstsToken, const QString& uhs, const QString& msRefresh,
                            const QString& existingId, int generation, bool interactive, MsAuthDone done) {
    if (interactive && generation != m_msGeneration) return;
    const QJsonObject payload{
        {"identityToken", "XBL3.0 x=" + uhs + ";" + xstsToken}
    };
    requestAuth("POST", QUrl("https://api.minecraftservices.com/authentication/login_with_xbox"),
                QJsonDocument(payload).toJson(QJsonDocument::Compact), jsonHeaders(),
        [this, msRefresh, existingId, generation, interactive, done](const QJsonObject& json, int status, const QString& transportError) {
            if (interactive && generation != m_msGeneration) return;
            const QString token = json.value("access_token").toString();
            if (status < 200 || status >= 300 || token.isEmpty()) {
                QString detail = json.value("errorMessage").toString();
                if (detail.isEmpty()) detail = json.value("error").toString();
                if (detail.isEmpty()) detail = transportError.isEmpty() ? "HTTP " + QString::number(status) : transportError;
                done(false, "Minecraft 服务登录失败：" + detail, QJsonObject());
                return;
            }
            const qint64 expiresIn = json.value("expires_in").toVariant().toLongLong();
            msStepProfile(token, msRefresh, expiresIn > 0 ? expiresIn : 86400, existingId, generation, interactive, done);
        });
}

void Backend::msStepProfile(const QString& mcToken, const QString& msRefresh, qint64 expiresIn,
                            const QString& existingId, int generation, bool interactive, MsAuthDone done) {
    if (interactive && generation != m_msGeneration) return;
    auto headers = jsonHeaders();
    headers.append(QPair<QByteArray, QByteArray>{"Authorization", "Bearer " + mcToken.toUtf8()});
    requestAuth("GET", QUrl("https://api.minecraftservices.com/minecraft/profile"), QByteArray(), headers,
        [this, mcToken, msRefresh, expiresIn, existingId, generation, interactive, done](const QJsonObject& json, int status, const QString& transportError) {
            if (interactive && generation != m_msGeneration) return;
            if (status == 404) {
                done(false, "该微软账号未拥有 Minecraft Java Edition，无法添加为正版账号", QJsonObject());
                return;
            }
            const QString name = json.value("name").toString();
            const QString uuid = json.value("id").toString();
            if (status < 200 || status >= 300 || name.isEmpty() || uuid.isEmpty()) {
                const QString detail = transportError.isEmpty() ? "HTTP " + QString::number(status) : transportError;
                done(false, "读取 Minecraft 档案失败：" + detail, QJsonObject());
                return;
            }
            QString skinUrl;
            for (const auto& value : json.value("skins").toArray()) {
                const auto skin = value.toObject();
                const QString url = skin.value("url").toString();
                if (url.isEmpty()) continue;
                if (skin.value("state").toString().toUpper() == "ACTIVE") { skinUrl = url; break; }
                if (skinUrl.isEmpty()) skinUrl = url;
            }
            const qint64 expiresAt = QDateTime::currentMSecsSinceEpoch() + expiresIn * 1000LL;
            QJsonObject saved;
            if (!existingId.isEmpty()) {
                saved = m_accounts.updateMicrosoft(existingId, name, uuid, mcToken, msRefresh, expiresAt, skinUrl);
                if (saved.isEmpty()) {
                    done(false, "账号已被删除", QJsonObject());
                    return;
                }
            } else {
                saved = m_accounts.saveMicrosoft(name, uuid, mcToken, msRefresh, expiresAt, skinUrl);
            }
            // 返回含未加密访问令牌与头像信息的完整账号，供立即启动使用
            const auto account = m_accounts.byId(saved.value("id").toString());
            emit accountsChanged();
            done(true, QString(), account.isEmpty() ? saved : account);
        });
}

void Backend::launch(const QString& versionId) {
    m_lastAttemptedLaunchId = versionId;
    if (m_launcher.isRunning(versionId)) {
        emit notice("该实例已在运行中（若需重开请先关闭游戏窗口，或在实例页点击“终止”）：" + versionId, true);
        return;
    }
    // 启动前自动文件完整性检查（可在设置中关闭）：逐文件 SHA-1 校验，
    // 缺失或损坏的文件自动补下（修复早期版本安装不完整的情况），完成后自动启动
    if (m_fileCheckPending) {
        setStatus("正在检查游戏文件完整性…");
        return;
    }
    if (!m_skipFileCheck && setting("launch/autoCheckFiles", true).toBool()
        && instanceConfig(versionId).value("autoCheckFiles", true).toBool()
        && !isExternalInstance(versionId) // 外部引用实例不自动改动其他启动器管理的目录
        && !m_repair.running() && !m_repository.busy() && instanceExists(versionId)) {
        m_fileCheckPending = true;
        m_fileCheckVersion = versionId;
        connect(&m_repair, &GameRepair::finished, this, &Backend::onPreLaunchCheckFinished, Qt::UniqueConnection);
        setStatus("正在检查游戏文件完整性…");
        m_repair.start(versionId, m_repository.sourceMode());
        emit repairChanged();
        return;
    }
    m_skipFileCheck = false;

    // 实例绑定的启动账户优先；未绑定或账户已删除时回退到主界面当前账户
    const QString boundId = instanceConfig(versionId).value("accountId").toString().trimmed();
    auto account = m_accounts.current();
    if (!boundId.isEmpty() && boundId != m_accounts.currentId()) {
        const auto bound = m_accounts.byId(boundId);
        if (!bound.isEmpty()) account = bound;
    }
    if (account.value("type").toString() != "microsoft") {
        launchWithAccount(versionId, account);
        return;
    }
    const qint64 expiresAt = account.value("expiresAt").toVariant().toLongLong();
    const bool needsRefresh = account.value("token").toString().isEmpty()
        || expiresAt <= QDateTime::currentMSecsSinceEpoch() + 5 * 60 * 1000LL;
    if (!needsRefresh) {
        launchWithAccount(versionId, account);
        return;
    }
    if (account.value("refreshToken").toString().isEmpty()) {
        const QString message = "微软账号登录已过期，请在账号页重新登录";
        setStatus(message);
        emit notice(message, true);
        return;
    }
    const QString accountId = account.value("id").toString();
    setStatus("正在续期微软登录…");
    refreshMicrosoftAccount(accountId, [this, versionId, accountId](bool ok, const QString& error, const QJsonObject& updated) {
        if (!ok) {
            const QString message = "微软账号续期失败：" + error;
            setStatus(message);
            emit notice(message, true);
            return;
        }
        auto fresh = m_accounts.byId(accountId);
        if (fresh.isEmpty()) return;
        if (updated.value("token").toString().isEmpty()) fresh = updated;
        launchWithAccount(versionId, fresh);
    });
}

void Backend::onPreLaunchCheckFinished(bool success, const QString& message) {
    if (!m_fileCheckPending) return; // 手动"修复"的完成信号，与启动前检查无关
    const QString version = m_fileCheckVersion;
    m_fileCheckPending = false;
    m_fileCheckVersion.clear();
    m_skipFileCheck = true;
    if (!success) {
        emit notice("文件完整性检查未通过：" + message + "，将尝试继续启动", true);
    } else if (message.contains("修复")) {
        emit notice(message, false);
    }
    if (!version.isEmpty()) launch(version);
}

void Backend::resolveJavaRequirement(const QString& versionId, int* minMajor, int* maxMajor,
                                     int* preferredMajor, int* downloadFeature, QString* desc) const {
    itsl3::JavaRequirementInput in;
    const InstanceInfo info = instanceInfo(versionId);
    in.gameVersion = info.gameVersion.toStdString();
    in.loader = info.loader.toStdString();
    in.loaderVersion = loaderVersionFor(versionId, info.loader).toStdString();
    const QJsonObject json = VersionJson::resolve(AppPaths::versionsDir(), versionId);
    in.releaseTime = json.value(QStringLiteral("releaseTime")).toString().toStdString();
    in.jsonJavaMajor = json.value(QStringLiteral("javaVersion")).toObject().value(QStringLiteral("majorVersion")).toInt();
    for (const auto& lib : json.value(QStringLiteral("libraries")).toArray()) {
        if (lib.toObject().value(QStringLiteral("name")).toString().contains(QStringLiteral("optifine"), Qt::CaseInsensitive)) {
            in.optiFine = true;
            break;
        }
    }
    const auto range = itsl3::JavaRequirement::compute(in);
    if (minMajor) *minMajor = range.minMajor;
    if (maxMajor) *maxMajor = range.maxMajor;
    if (preferredMajor) *preferredMajor = range.preferredMajor;
    if (desc) *desc = QString::fromStdString(range.description());
    if (downloadFeature) {
        int feature = range.preferredMajor;
        if (feature != 8 && feature != 11 && feature != 16 && feature != 17 && feature != 21) {
            if (feature < 11) feature = 8;
            else if (feature < 16) feature = 11;
            else if (feature < 17) feature = 16;
            else if (feature < 21) feature = 17;
            else feature = 21;
        }
        *downloadFeature = feature;
    }
}

LaunchBuildSpec Backend::buildLaunchSpec(const QString& versionId, const QJsonObject& account,
                                         const QString& javaPath, int javaMajor) const {
    const QVariantMap cfg = instanceConfig(versionId);
    const QJsonObject resolved = VersionJson::resolve(AppPaths::versionsDir(), versionId);
    LaunchBuildSpec spec;
    spec.resolvedJson = resolved;
    spec.versionId = versionId;
    spec.gameVersion = instanceInfo(versionId).gameVersion;
    if (spec.gameVersion.isEmpty()) spec.gameVersion = versionId;
    spec.jarId = VersionJson::clientJarId(resolved, versionId);
    spec.instanceDir = instanceRunDir(versionId);
    spec.nativesDir = AppPaths::versionsDir() + QLatin1Char('/') + versionId + QStringLiteral("/natives");
    spec.versionsDir = AppPaths::versionsDir();
    spec.librariesDir = AppPaths::librariesDir();
    spec.assetsDir = AppPaths::assetsDir();
    spec.appVersion = appVersion();
    spec.account = account;
    spec.javaPath = javaPath;
    spec.javaMajor = javaMajor;

    const int mem = cfg.value(QStringLiteral("memoryMb")).toInt();
    spec.memoryMb = mem > 0 ? mem : setting(QStringLiteral("launch/memoryMb"), 4096).toInt();
    const int w = cfg.value(QStringLiteral("width")).toInt();
    spec.width = w > 0 ? w : setting(QStringLiteral("launch/width"), 854).toInt();
    const int h = cfg.value(QStringLiteral("height")).toInt();
    spec.height = h > 0 ? h : setting(QStringLiteral("launch/height"), 480).toInt();

    QStringList jvmParts;
    const QString globalJvm = setting(QStringLiteral("launch/jvmArgs"), QString()).toString().trimmed();
    if (!globalJvm.isEmpty()) jvmParts << globalJvm;
    const QString instJvm = cfg.value(QStringLiteral("jvmArgs")).toString().trimmed();
    if (!instJvm.isEmpty()) jvmParts << instJvm;
    spec.customJvmArgs = jvmParts.join(QLatin1Char(' '));

    QStringList gameParts;
    const QString globalGame = setting(QStringLiteral("launch/gameArgs"), QString()).toString().trimmed();
    if (!globalGame.isEmpty()) gameParts << globalGame;
    const QString instGame = cfg.value(QStringLiteral("gameArgs")).toString().trimmed();
    if (!instGame.isEmpty()) gameParts << instGame;
    spec.customGameArgs = gameParts.join(QLatin1Char(' '));

    QString gc = cfg.value(QStringLiteral("gcMode")).toString().trimmed();
    if (gc.isEmpty() || gc == QLatin1String("auto")) gc = setting(QStringLiteral("launch/gcMode"), QStringLiteral("auto")).toString();
    spec.gcMode = gc.isEmpty() ? QStringLiteral("auto") : gc;
    spec.serverAddress = cfg.value(QStringLiteral("serverAddress")).toString().trimmed();
    if (spec.serverAddress.isEmpty()) spec.serverAddress = setting(QStringLiteral("launch/serverAddress"), QString()).toString().trimmed();
    spec.offlineSkinPng = cfg.value(QStringLiteral("offlineSkinPath")).toString().trimmed();
    spec.offlineSkinSlim = cfg.value(QStringLiteral("offlineSkinSlim"), false).toBool();
    return spec;
}

void Backend::startPreLaunchCommandThen(const QString& versionId, const QString& command, bool wait, std::function<void()> next) {
    const QString cmd = command.trimmed();
    if (cmd.isEmpty()) {
        next();
        return;
    }
    if (!wait) {
#ifdef Q_OS_WIN
        QProcess::startDetached(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), cmd}, instanceRunDir(versionId));
#else
        QProcess::startDetached(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd}, instanceRunDir(versionId));
#endif
        next();
        return;
    }
    setStatus("正在执行启动前命令…");
    auto* proc = new QProcess(this);
    proc->setWorkingDirectory(instanceRunDir(versionId));
    auto* timer = new QTimer(proc);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, proc, [proc]() { proc->kill(); });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, versionId, proc, timer, next](int exitCode, QProcess::ExitStatus status) {
                timer->stop();
                const QString output = QString::fromLocal8Bit(proc->readAllStandardOutput() + proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                if (status != QProcess::NormalExit || exitCode != 0) {
                    const QString msg = QStringLiteral("启动前命令执行失败（退出码 %1）%2")
                                            .arg(exitCode)
                                            .arg(output.isEmpty() ? QString() : QStringLiteral("：\n") + output.right(500));
                    emitErrorWithActions(msg, "launch", versionId);
                    return;
                }
                next();
            });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, timer, versionId](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart) return;
        timer->stop();
        proc->deleteLater();
        emitErrorWithActions(QStringLiteral("启动前命令无法启动，请检查命令是否正确"), "launch", versionId);
    });
#ifdef Q_OS_WIN
    proc->start(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), cmd});
#else
    proc->start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), cmd});
#endif
    timer->start(120000);
}

void Backend::launchWithAccount(const QString& versionId, const QJsonObject& account) {
    const auto config = instanceConfig(versionId);
    QString javaPath = config.value("javaPath").toString().trimmed();
    if (javaPath.isEmpty()) javaPath = setting("launch/javaPath").toString().trimmed();

    int minMajor = 8, maxMajor = 999, preferredMajor = 17, downloadFeature = 17;
    QString rangeDesc;
    resolveJavaRequirement(versionId, &minMajor, &maxMajor, &preferredMajor, &downloadFeature, &rangeDesc);
    const QString gameVersion = instanceInfo(versionId).gameVersion;

    // 自动模式需要依赖扫描结果；扫描尚未结束时先等待，避免误判为“没有 Java”而重复下载
    if (javaPath.isEmpty() && m_java.scanning()) {
        m_waitScanVersionId = versionId;
        setStatus("正在扫描 Java 环境…");
        return;
    }

    if (!javaPath.isEmpty()) {
        int major = m_java.majorOf(javaPath);
        if (major <= 0) major = m_java.probeMajorSync(javaPath);
        if (major <= 0) {
            emit notice("找不到可用的 Java：" + javaPath + "，已改为自动选择运行时", true);
            javaPath.clear();
        } else if (major < minMajor || major > maxMajor) {
            const QString rangeText = (maxMajor >= 999) ? QStringLiteral("Java %1 或更高").arg(minMajor)
                                                       : (minMajor == maxMajor ? QStringLiteral("Java %1").arg(minMajor)
                                                                               : QStringLiteral("Java %1 ~ %2").arg(minMajor).arg(maxMajor));
            const QString message = QStringLiteral("Java 版本不匹配：%1（%2）需要 %3，当前指定的是 Java %4。\n请改用自动选择 Java，或在实例设置中更换运行时。")
                                        .arg(gameVersion.isEmpty() ? versionId : gameVersion, versionId, rangeText)
                                        .arg(major);
            setStatus("Java 版本不匹配");
            emit notice(message, true);
            return;
        }
    }

    if (javaPath.isEmpty()) {
        const QString best = m_java.bestPathForRange(minMajor, maxMajor, preferredMajor);
        if (!best.isEmpty()) {
            javaPath = best;
        } else {
            if (m_java.downloading()) {
                const QString message = QStringLiteral("正在下载其他 Java 运行时，请稍候再启动（%1）").arg(rangeDesc);
                setStatus(message);
                emit notice(message, true);
                return;
            }
            m_pendingLaunchVersionId = versionId;
            const QString message = QStringLiteral("未找到符合要求的 Java（%1），正在自动下载 Java %2 运行时，完成后自动启动")
                                        .arg(rangeDesc).arg(downloadFeature);
            setStatus(message);
            emit notice(message, false);
            m_java.download(downloadFeature);
            return;
        }
    }

    int javaMajor = m_java.majorOf(javaPath);
    if (javaMajor <= 0) javaMajor = m_java.probeMajorSync(javaPath);
    if (javaMajor <= 0) javaMajor = preferredMajor;

    const int memoryMb = [&] {
        const int value = config.value("memoryMb").toInt();
        return value > 0 ? value : setting("launch/memoryMb", 4096).toInt();
    }();
    if (!m_java.is64BitOf(javaPath) && memoryMb > 3072) {
        const QString msg = QStringLiteral("当前 Java 为 32 位版本，无法分配 %1 MB 内存。请换用 64 位 Java 或将内存调低至 3072 MB 以下。").arg(memoryMb);
        setStatus(msg);
        emit notice(msg, true);
        return;
    }

    const qint64 availMb = availablePhysicalMemoryMb();
    if (availMb > 0 && memoryMb > availMb + 256) {
        emit notice(QStringLiteral("提醒：实例内存设为 %1 MB，当前系统可用物理内存约 %2 MB，游戏可能会卡顿或被系统杀死，建议调低内存。")
                        .arg(memoryMb).arg(availMb), true);
    }

    QDir().mkpath(instanceRunDir(versionId));
    LaunchBuildSpec spec = buildLaunchSpec(versionId, account, javaPath, javaMajor);

#ifdef Q_OS_WIN
    if (config.value("preferDiscreteGpu", true).toBool()) {
        QSettings gpuReg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\DirectX\\UserGpuPreferences"), QSettings::NativeFormat);
        gpuReg.setValue(QDir::toNativeSeparators(javaPath), QStringLiteral("GpuPreference=2;"));
    }
#endif

    const QString preCmd = config.value("preLaunchCommand").toString();
    const QString postCmd = config.value("postLaunchCommand").toString();
    const bool preWait = config.value("preLaunchCommandWait", true).toBool();
    startPreLaunchCommandThen(versionId, preCmd, preWait, [this, spec, postCmd]() {
        setStatus("正在启动 " + spec.versionId + "（Java " + QString::number(spec.javaMajor) + "）…");
        if (m_launcher.launch(spec) && !postCmd.trimmed().isEmpty()) {
            startPreLaunchCommandThen(spec.versionId, postCmd, false, []() {});
        }
    });
}

QVariantMap Backend::previewLaunchCommand(const QString& versionId) {
    const auto account = m_accounts.current();
    int minMajor = 8, maxMajor = 999, preferredMajor = 17, downloadFeature = 17;
    QString rangeDesc;
    resolveJavaRequirement(versionId, &minMajor, &maxMajor, &preferredMajor, &downloadFeature, &rangeDesc);
    const QVariantMap cfg = instanceConfig(versionId);
    QString javaPath = cfg.value("javaPath").toString().trimmed();
    if (javaPath.isEmpty()) javaPath = setting("launch/javaPath").toString().trimmed();
    if (javaPath.isEmpty()) javaPath = m_java.bestPathForRange(minMajor, maxMajor, preferredMajor);
    if (javaPath.isEmpty()) javaPath = m_java.bestPathFor(preferredMajor);
    if (javaPath.isEmpty()) javaPath = QStringLiteral("java");
    int javaMajor = m_java.majorOf(javaPath);
    if (javaMajor <= 0) javaMajor = preferredMajor;
    LaunchBuildSpec spec = buildLaunchSpec(versionId, account, javaPath, javaMajor);
    const LaunchCommandResult built = m_launcher.buildCommand(spec);
    QVariantMap out;
    out["ok"] = built.ok;
    out["error"] = built.error;
    out["program"] = built.program;
    out["workingDirectory"] = built.workingDirectory;
    out["arguments"] = built.arguments;
    out["mainClass"] = built.mainClass;
    out["javaPath"] = javaPath;
    out["javaMajor"] = javaMajor;
    out["javaRequirement"] = rangeDesc;
    QStringList previewParts;
    previewParts << quoteShArg(built.program);
    for (const QString& arg : built.arguments) previewParts << quoteShArg(arg);
    out["preview"] = previewParts.join(QLatin1Char(' '));
    return out;
}

bool Backend::exportLaunchScript(const QString& versionId, const QString& outputDir) {
    const auto account = m_accounts.current();
    int minMajor = 8, maxMajor = 999, preferredMajor = 17, downloadFeature = 17;
    resolveJavaRequirement(versionId, &minMajor, &maxMajor, &preferredMajor, &downloadFeature, nullptr);
    const QVariantMap cfg = instanceConfig(versionId);
    QString javaPath = cfg.value("javaPath").toString().trimmed();
    if (javaPath.isEmpty()) javaPath = setting("launch/javaPath").toString().trimmed();
    if (javaPath.isEmpty()) javaPath = m_java.bestPathForRange(minMajor, maxMajor, preferredMajor);
    if (javaPath.isEmpty()) {
        emit notice("未找到可用 Java，无法导出启动脚本", true);
        return false;
    }
    int javaMajor = m_java.majorOf(javaPath);
    if (javaMajor <= 0) javaMajor = preferredMajor;
    const LaunchBuildSpec spec = buildLaunchSpec(versionId, account, javaPath, javaMajor);
    const LaunchCommandResult built = m_launcher.buildCommand(spec);
    if (!built.ok) {
        emit notice("生成启动命令失败：" + built.error, true);
        return false;
    }
    QString dir = outputDir.trimmed();
    if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dir.isEmpty()) dir = AppPaths::dataRoot();
    if (!QDir().mkpath(dir)) {
        emit notice("无法创建导出目录：" + dir, true);
        return false;
    }
#ifdef Q_OS_WIN
    const QString path = dir + "/" + sanitizeFileName(versionId) + "-launch.bat";
    QString content = QStringLiteral("@echo off\r\nchcp 65001 >nul\r\ncd /d \"%1\"\r\n\"%2\" ")
                          .arg(built.workingDirectory, built.program);
    for (const QString& arg : built.arguments) content += quoteBatArg(arg) + QLatin1Char(' ');
    content += QStringLiteral("%*\r\nif errorlevel 1 pause\r\n");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { emit notice("写入启动脚本失败：" + file.errorString(), true); return false; }
    file.write("\xEF\xBB\xBF");
    file.write(content.toUtf8());
#else
    const QString path = dir + "/" + sanitizeFileName(versionId) + "-launch.sh";
    QString content = QStringLiteral("#!/usr/bin/env bash\ncd %1 || exit 1\nexec %2 ")
                          .arg(quoteShArg(built.workingDirectory), quoteShArg(built.program));
    for (const QString& arg : built.arguments) content += quoteShArg(arg) + QLatin1Char(' ');
    content += QStringLiteral("\"$@\"\n");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) { emit notice("写入启动脚本失败：" + file.errorString(), true); return false; }
    file.write(content.toUtf8());
    file.close();
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                        | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                        | QFileDevice::ReadOther | QFileDevice::ExeOther);
#endif
    emit notice("启动脚本已导出：" + path, false);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    return true;
}

bool Backend::isInstanceRunning(const QString& id) const {
    return m_launcher.isRunning(id);
}

QVariantList Backend::runningInstanceIds() const {
    QVariantList list;
    for (const QString& id : m_launcher.runningIds()) list.append(id);
    return list;
}

void Backend::terminateInstance(const QString& id) {
    if (m_launcher.terminate(id)) emit notice("已发送终止信号：" + id, false);
}

void Backend::openLocalFile(const QString& path) {
    if (path.isEmpty()) return;
    if (!QFileInfo::exists(path)) {
        emit notice("文件不存在：" + path, true);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Backend::handleGameExited(const QString& versionId, int exitCode, bool crashed, const QString& logPath) {
    emit runningInstancesChanged();
    markTasksCenterDirty();
    if (!crashed) {
        setStatus(QStringLiteral("%1 已正常退出（退出码 %2）").arg(versionId).arg(exitCode));
        emit notice(QStringLiteral("游戏已正常退出：%1").arg(versionId), false);
        return;
    }

    QString analysisText = readLogTail(logPath, 512 * 1024);
    QString crashFile;
    const QString crashDirPath = instanceRunDir(versionId) + "/crash-reports";
    const auto crashFiles = QDir(crashDirPath).entryInfoList({QStringLiteral("*.txt")}, QDir::Files, QDir::Time);
    for (const QFileInfo& fi : crashFiles) {
        if (fi.lastModified().secsTo(QDateTime::currentDateTime()) < 3600) {
            crashFile = fi.absoluteFilePath();
            analysisText += QLatin1Char('\n') + readLogTail(crashFile, 512 * 1024);
            break;
        }
    }
    const QVariantList findings = diagnose(analysisText);
    QString summary;
    if (!findings.isEmpty()) summary = findings.first().toMap().value(QStringLiteral("summary")).toString();
    if (summary.isEmpty()) summary = QStringLiteral("游戏异常退出（退出码 %1），未匹配到已知崩溃规则，建议查看完整日志。").arg(exitCode);

    QVariantMap report;
    report[QStringLiteral("instanceId")] = versionId;
    report[QStringLiteral("exitCode")] = exitCode;
    report[QStringLiteral("logPath")] = logPath;
    report[QStringLiteral("crashFile")] = crashFile;
    report[QStringLiteral("summary")] = summary;
    report[QStringLiteral("findings")] = findings;
    report[QStringLiteral("logTail")] = analysisText.right(12000);
    if (m_plugins) report[QStringLiteral("pluginAnalyses")] = m_plugins->collectCrashAnalyses(report);
    setStatus(versionId + " 异常退出");
    emit gameCrashReported(report);
}

int Backend::recommendedJava(const QString& version) const {
    return itsl3::JavaRecommendation::featureForGameVersion(version.toStdString());
}

void Backend::rescanJava() {
    m_java.scan();
}

void Backend::downloadJava(int feature) {
    m_java.download(feature);
}

void Backend::selectJava(const QString& path) {
    setSetting("launch/javaPath", path.trimmed());
    emit javaListChanged();
}

QVariantList Backend::diagnose(const QString& log) const {
    QVariantList result;
    for (const auto& item : itsl3::CrashDoctor::analyze(log.left(20 * 1024 * 1024).toStdString())) {
        result.push_back(QVariantMap{
            {"ruleId", QString::fromStdString(item.ruleId)},
            {"summary", QString::fromStdString(item.summary)},
            {"evidence", QString::fromStdString(item.evidence)},
            {"suggestions", QString::fromStdString([&item] {
                std::string text;
                for (const auto& suggestion : item.suggestions) text += "• " + suggestion + "\n";
                return text;
            }())}
        });
    }
    return result;
}

void Backend::openFeedback(const QString& title, const QString& type,
                           const QString& description, const QString& steps, bool includeEnvironment) {
    if (title.trimmed().isEmpty() || description.trimmed().isEmpty()) {
        emit notice("请填写问题标题与描述", true);
        return;
    }
    QString body = "## 问题类型\n" + type + "\n\n## 问题描述\n" + description + "\n\n## 复现步骤\n" + steps;
    if (includeEnvironment) {
        body += "\n\n## 环境信息\n- itsl3: 1.2.2\n- OS: " + QSysInfo::prettyProductName()
                + "\n- 数据目录: " + AppPaths::dataRoot() + "\n\n日志请脱敏后另行附加。";
    }
    QString repo = setting("feedback/repository", "https://github.com/8555uuy/itsl3").toString();
    QUrl url(repo + "/issues/new");
    QUrlQuery query;
    query.addQueryItem("title", "[" + type + "] " + title);
    query.addQueryItem("body", body);
    url.setQuery(query);
    QDesktopServices::openUrl(url);
}

void Backend::openUrl(const QString& url) { QDesktopServices::openUrl(QUrl(url)); }

void Backend::openDataFolder() { QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::dataRoot())); }

QString Backend::readTextFile(const QString& path) const {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(file.readAll());
}

QString Backend::readLatestLog() const {
    QDir dir(AppPaths::logsDir());
    const auto files = dir.entryInfoList({"*.log"}, QDir::Files, QDir::Time);
    if (files.isEmpty()) return {};
    QFile file(files.first().absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    constexpr qint64 kTailBytes = 16384;
    if (file.size() > kTailBytes) file.seek(file.size() - kTailBytes);
    return QString::fromUtf8(file.readAll());
}

// ---------------------------------------------------------------------------
// 下载中心：Mod / 光影 / 整合包（Modrinth）
// ---------------------------------------------------------------------------

void Backend::setContentBusy(bool value) {
    if (m_contentBusy == value) return;
    m_contentBusy = value;
    emit contentBusyChanged();
}

void Backend::setContentStatus(const QString& value) {
    if (m_contentStatus == value) return;
    m_contentStatus = value;
    emit contentStatusChanged();
    markTasksCenterDirty();
}

void Backend::startContentTask(const QString& status) {
    setContentBusy(true);
    setContentStatus(status);
}

void Backend::finishContentTask(bool ok, const QString& message) {
    setContentBusy(false);
    setContentStatus(message);
    emit notice(message, !ok);
    emit contentQueueChanged();
    // 当前任务结束后自动开始队列中的下一个（错开一点时间让界面完成刷新）
    if (!m_contentQueue.isEmpty()) QTimer::singleShot(300, this, [this]() { startQueuedContent(); });
}

QVariantList Backend::contentQueueForUi() const {
    QVariantList list;
    for (const auto& item : m_contentQueue) {
        list.push_back(QVariantMap{
            {"kind", item.kind},
            {"title", item.title},
            {"instanceId", item.instanceId},
            {"projectId", item.projectId},
            {"source", item.source},
        });
    }
    return list;
}

void Backend::enqueueContent(const QueuedContent& item) {
    m_contentQueue.push_back(item);
    emit contentQueueChanged();
    emit notice(QString("已加入下载队列（第 %1 位）：%2").arg(m_contentQueue.size()).arg(item.title), false);
    if (!m_contentBusy) QTimer::singleShot(200, this, [this]() { startQueuedContent(); });
}

void Backend::startQueuedContent() {
    if (m_contentBusy || m_contentQueue.isEmpty()) return;
    const auto item = m_contentQueue.takeFirst();
    emit contentQueueChanged();
    dispatchContent(item);
}

void Backend::cancelQueuedContent(int index) {
    if (index < 0 || index >= m_contentQueue.size()) return;
    const auto item = m_contentQueue.takeAt(index);
    emit contentQueueChanged();
    emit notice("已从队列移除：" + item.title, false);
}

void Backend::dispatchContent(const QueuedContent& item) {
    if (m_contentBusy) {
        enqueueContent(item);
        return;
    }
    if (item.kind == "modpack") {
        if (item.source == "curseforge") installModpackCurseforge(item.projectId, item.title, item.slug);
        else installModpack(item.projectId, item.title, item.slug, "modrinth");
        return;
    }
    if (!instanceExists(item.instanceId)) {
        emit notice("请先在下载页选择目标实例，再点击安装", true);
        return;
    }
    const auto info = instanceInfo(item.instanceId);
    if (info.gameVersion.isEmpty()) {
        emit notice("无法识别实例 " + item.instanceId + " 的游戏版本", true);
        return;
    }
    if (item.kind == "mod" && info.loader != "fabric" && info.loader != "quilt" && info.loader != "forge"
        && info.loader != "neoforge") {
        emit notice("原版实例无法安装 Mod，请先给该版本安装 Fabric / Quilt / Forge / NeoForge 加载器", true);
        return;
    }
    if (item.kind != "mod" && item.kind != "shader") return;
    const QString kindLabel = item.kind == "shader" ? "光影" : "Mod";
    if (!item.versionId.isEmpty()) {
        startContentTask("正在下载指定版本 " + kindLabel + "： " + item.title + "…");
    } else {
        startContentTask("正在查找适配实例的 " + kindLabel + " 版本…");
    }
    const ContentTarget target{item.kind, item.source, item.instanceId, info.gameVersion, info.loader, item.title};
    auto seen = QSharedPointer<QSet<QString>>::create();
    installContentProject(item.projectId, item.versionId, target, seen,
                          [this, title = item.title, instanceId = item.instanceId, kind = item.kind](bool ok, const QString& error) {
        const QString label = kind == "shader" ? "光影" : "Mod";
        finishContentTask(ok, ok ? QString("已安装%1：%2 → 实例 %3").arg(label, title, instanceId)
                                 : label + "安装失败：" + error);
    });
}

void Backend::requestJson(const QString& url, std::function<void(const QJsonDocument&, const QString&)> done) {
    requestJsonUrls({url}, 0, done);
}

QStringList Backend::urlCandidates(const QString& officialUrl) const {
    const auto list = itsl3::DownloadSource::candidates(officialUrl.toStdString(), m_repository.sourceMode());
    QStringList urls;
    for (const auto& item : list) urls << QString::fromStdString(item);
    return urls;
}

void Backend::requestJsonUrls(const QStringList& urls, int index,
                              std::function<void(const QJsonDocument&, const QString&)> done) {
    if (index >= urls.size()) {
        done({}, "所有下载源均请求失败");
        return;
    }
    QNetworkRequest request{QUrl(urls[index])};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(30000);
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index, done]() {
        const auto data = reply->readAll();
        const auto error = reply->error();
        const auto errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            if (index + 1 < urls.size()) {
                requestJsonUrls(urls, index + 1, done);
                return;
            }
            done({}, errorText);
            return;
        }
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(data, &parseError);
        if (parseError.error != QJsonParseError::NoError || document.isNull()) {
            // 镜像偶发返回 HTML 错误页时也应继续回退下一个候选源
            if (index + 1 < urls.size()) {
                requestJsonUrls(urls, index + 1, done);
                return;
            }
            done({}, "服务返回的数据无法解析");
            return;
        }
        done(document, {});
    });
}

void Backend::downloadFile(const QString& url, const QString& target, const QString& sha1,
                           std::function<void(bool, const QString&)> done) {
    downloadFileUrls(urlCandidates(url), 0, target, sha1, done);
}

void Backend::downloadFileUrls(const QStringList& urls, int index, const QString& target, const QString& sha1,
                               std::function<void(bool, const QString&)> done) {
    if (index >= urls.size()) {
        done(false, "所有下载源均下载失败");
        return;
    }
    if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
        done(false, fileErrorText("无法创建目录", QFileInfo(target).absolutePath(), QString()));
        return;
    }
    const QString part = target + ".itsl3-part";
    QFile::remove(part);
    auto* file = new QFile(part);
    if (!file->open(QIODevice::WriteOnly)) {
        const QString detail = file->errorString();
        file->deleteLater();
        done(false, fileErrorText("无法写入", part, detail));
        return;
    }
    const QString url = urls[index];
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(120000);
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::readyRead, this, [file, reply]() {
        file->write(reply->readAll());
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, part, target, sha1, urls, index, done]() {
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        const auto rest = reply->readAll();
        if (!rest.isEmpty()) file->write(rest);
        reply->deleteLater();
        file->close();
        file->deleteLater();
        if (error != QNetworkReply::NoError) {
            QFile::remove(part);
            if (index + 1 < urls.size()) {
                downloadFileUrls(urls, index + 1, target, sha1, done);
                return;
            }
            done(false, "下载失败：" + errorText);
            return;
        }
        if (!sha1.isEmpty()) {
            QFile check(part);
            QString actual;
            if (check.open(QIODevice::ReadOnly)) {
                actual = QString::fromLatin1(QCryptographicHash::hash(check.readAll(), QCryptographicHash::Sha1).toHex());
                check.close();
            }
            if (actual != sha1.toLower()) {
                QFile::remove(part);
                if (index + 1 < urls.size()) {
                    downloadFileUrls(urls, index + 1, target, sha1, done);
                    return;
                }
                done(false, "文件校验失败（SHA1 不匹配）");
                return;
            }
        }
        QFile::remove(target);
        if (!QFile::rename(part, target)) {
            QFile::remove(part);
            done(false, fileErrorText("无法写入", target, "重命名临时文件失败"));
            return;
        }
        done(true, {});
    });
}

// cfwidget.com 公共项目接口（免 Key；首次查询可能需要缓存，返回 processing 时自动重试一次）
void Backend::cfWidgetRequest(const QString& kind, const QString& projectRef,
                              std::function<void(const QJsonDocument&, const QString&)> done, int attempt) {
    const QString segment = curseforge::widgetSegment(kind);
    const QString ref = QString::fromLatin1(QUrl::toPercentEncoding(projectRef));
    QNetworkRequest request{QUrl("https://api.cfwidget.com/minecraft/" + segment + "/" + ref)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(30000);
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, kind, projectRef, done, attempt]() {
        const auto data = reply->readAll();
        const auto error = reply->error();
        const QString errorString = reply->errorString();
        reply->deleteLater();
        QJsonParseError parseError;
        const auto document = QJsonDocument::fromJson(data, &parseError);
        const auto object = document.object();
        // cfwidget 对未缓存项目会返回 queued/processing，每 5 秒重试，最多 4 次（避免无限重试）
        const QString widgetMessage = object.value("message").toString().toLower();
        if (error == QNetworkReply::NoError && parseError.error == QJsonParseError::NoError
            && (widgetMessage.contains("process") || widgetMessage.contains("queue"))) {
            if (attempt < 4) {
                QTimer::singleShot(5000, this, [this, kind, projectRef, done, attempt]() {
                    cfWidgetRequest(kind, projectRef, done, attempt + 1);
                });
            } else {
                done({}, QStringLiteral("cfwidget 缓存仍未就绪，请稍后重试"));
            }
            return;
        }
        if (error != QNetworkReply::NoError) {
            done({}, error == QNetworkReply::ContentNotFoundError ? "CurseForge 上没有找到该项目"
                     : QString("cfwidget 请求失败：") + errorString);
            return;
        }
        if (parseError.error != QJsonParseError::NoError) {
            done({}, "服务返回的数据无法解析");
            return;
        }
        done(document, {});
    });
}

void Backend::searchContentFrom(const QString& kind, const QString& query, const QString& source) {
    if (!m_contentProviders) return;
    IContentProvider* provider = m_contentProviders->providerForSearch(kind, query, source);
    if (!provider || !provider->supportsKind(kind)) return;
    const QString providerId = provider->id();
    const int generation = ++m_searchGeneration;
    setStatus(provider->searchStatusText(kind, query));
    provider->search(kind, query, [this, kind, query, providerId, generation](const QVariantList& results, const QString& error) {
        if (generation != m_searchGeneration) return; // 忽略过期的慢响应
        if (!error.isEmpty()) {
            if (providerId == "curseforge") {
                const bool isDirect = !curseforge::extractProjectRef(query).isEmpty();
                emit notice((isDirect ? QStringLiteral("CurseForge 项目解析失败：")
                                      : QStringLiteral("CurseForge 搜索失败：")) + error, true);
                setStatus(isDirect ? "CurseForge 项目解析失败" : "CurseForge 搜索失败");
            } else {
                emit notice("Modrinth 搜索失败：" + error, true);
                setStatus("Mod 搜索失败");
            }
            return;
        }
        m_contentResults.insert(kind, results);
        emit contentResultsChanged();
        setStatus(QString("找到 %1 个结果").arg(results.size()));
    });
}

QString Backend::instanceGameVersion(const QString& id) const {
    return instanceInfo(id).gameVersion;
}

QString Backend::instanceLoader(const QString& id) const {
    return instanceInfo(id).loader;
}

void Backend::openContentDetail(const QString& kind, const QString& projectId, const QString& source) {
    if (!m_contentProviders || (kind != "mod" && kind != "shader" && kind != "modpack") || projectId.trimmed().isEmpty()) return;
    IContentProvider* provider = m_contentProviders->find(source);
    if (!provider || !provider->supportsKind(kind)) return;

    ++m_contentDetailGeneration;
    const int generation = m_contentDetailGeneration;
    m_contentDetail.clear();
    m_contentVersions.clear();
    m_contentDetailBusy = true;
    m_contentDetailPending = 2;
    emit contentDetailChanged();

    auto finishPart = [this, generation]() {
        if (generation != m_contentDetailGeneration) return;
        if (m_contentDetailPending > 0) --m_contentDetailPending;
        if (m_contentDetailPending == 0) m_contentDetailBusy = false;
        emit contentDetailChanged();
    };

    provider->fetchProject(kind, projectId,
                [this, generation, finishPart](const QVariantMap& detail, const QString& error) {
        if (generation != m_contentDetailGeneration) return;
        if (!error.isEmpty() || detail.isEmpty()) {
            m_contentDetail = QVariantMap{{"error", error.isEmpty() ? QString("项目信息格式错误") : error}};
        } else {
            m_contentDetail = detail;
        }
        finishPart();
    });

    provider->fetchVersions(kind, projectId,
                [this, generation, finishPart](const QVariantList& versions, const QString& error) {
        if (generation != m_contentDetailGeneration) return;
        if (!error.isEmpty()) {
            m_contentVersions.clear();
            if (m_contentDetail.isEmpty()) m_contentDetail = QVariantMap{{"error", error}};
        } else {
            m_contentVersions = versions;
        }
        finishPart();
    });
}

void Backend::closeContentDetail() {
    ++m_contentDetailGeneration;
    m_contentDetail.clear();
    m_contentVersions.clear();
    m_contentDetailBusy = false;
    m_contentDetailPending = 0;
    emit contentDetailChanged();
}


void Backend::installContentVersion(const QString& kind, const QString& projectId, const QString& versionId,
                                    const QString& title, const QString& instanceId, const QString& source) {
    if (kind == "modpack") {
        enqueueContent({"modpack", projectId, QString(), title, instanceId, QString(), source});
        return;
    }
    enqueueContent({kind, projectId, versionId, title, instanceId, QString(), source});
}

void Backend::installContentProject(const QString& projectId, const QString& forcedVersionId,
                                    const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                    std::function<void(bool, const QString&)> done) {
    if (target.source == "curseforge") {
        installContentProjectCurseforge(projectId, forcedVersionId, target, seen, done);
        return;
    }
    if (seen->contains(projectId)) {
        done(true, {});
        return;
    }
    seen->insert(projectId);
    auto onVersion = [this, target, seen, done](const QJsonObject& version) {
        const QString realProject = version.value("project_id").toString();
        if (!realProject.isEmpty()) seen->insert(realProject);
        QVector<QPair<QString, QString>> deps;
        for (const auto& value : version.value("dependencies").toArray()) {
            const auto dep = value.toObject();
            if (dep.value("dependency_type").toString() != "required") continue;
            QString depProject = dep.value("project_id").toString();
            const QString depVersion = dep.value("version_id").toString();
            if (depProject.isEmpty() && depVersion.isEmpty()) continue;
            if (depProject.isEmpty()) depProject = "version:" + depVersion;
            deps.push_back({depProject, depVersion});
        }
        installContentDependencies(deps, 0, target, seen,
            [this, version, target, done](bool ok, const QString& error) {
                if (!ok) {
                    done(false, error);
                    return;
                }
                downloadContentFile(version, target, done);
            });
    };
    auto handleFetch = [this, target, done, onVersion](const QJsonDocument& document, const QString& error,
                                                       bool expectArray, const QString& projectId,
                                                       const QString& forcedVersionId) {
        if (!error.isEmpty()) {
            done(false, "Modrinth 请求失败：" + error);
            return;
        }
        if (!forcedVersionId.isEmpty()) {
            if (!document.isObject()) {
                done(false, "Modrinth 版本信息格式错误");
                return;
            }
            onVersion(document.object());
            return;
        }
        if (!document.isArray()) {
            done(false, "Modrinth 版本列表格式错误");
            return;
        }
        const auto picked = pickContentVersion(document.array(), target.gameVersion, target.loader, target.kind == "mod");
        if (picked.isEmpty()) {
            done(false, QString("未找到适配 Minecraft %1%2 的版本")
                           .arg(target.gameVersion,
                                target.kind == "mod" ? " / " + target.loader : QString()));
            return;
        }
        onVersion(picked);
    };
    if (!forcedVersionId.isEmpty()) {
        requestJsonUrls(urlCandidates("https://api.modrinth.com/v2/version/" + forcedVersionId), 0,
                    [handleFetch, projectId, forcedVersionId](const QJsonDocument& doc, const QString& error) {
                        handleFetch(doc, error, false, projectId, forcedVersionId);
                    });
    } else {
        requestJsonUrls(urlCandidates("https://api.modrinth.com/v2/project/" + projectId + "/version"), 0,
                    [handleFetch, projectId](const QJsonDocument& doc, const QString& error) {
                        handleFetch(doc, error, true, projectId, {});
                    });
    }
}

void Backend::installContentDependencies(const QVector<QPair<QString, QString>>& deps, int index,
                                         const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                         std::function<void(bool, const QString&)> done) {
    if (index >= deps.size()) {
        done(true, {});
        return;
    }
    const auto dep = deps[index];
    installContentProject(dep.first, dep.second, target, seen,
        [this, deps, index, target, seen, done](bool ok, const QString& error) {
            if (!ok) {
                done(false, "前置依赖安装失败：" + error);
                return;
            }
            installContentDependencies(deps, index + 1, target, seen, done);
        });
}

void Backend::downloadContentFile(const QJsonObject& version, const ContentTarget& target,
                                  std::function<void(bool, const QString&)> done) {
    QJsonObject file;
    for (const auto& value : version.value("files").toArray()) {
        const auto entry = value.toObject();
        if (entry.value("primary").toBool(false)) {
            file = entry;
            break;
        }
    }
    if (file.isEmpty() && !version.value("files").toArray().isEmpty()) {
        file = version.value("files").toArray().first().toObject();
    }
    // Modrinth v2 新字段为 files[].url（旧版为 downloads 数组），两者都兼容
    const auto downloads = file.value("downloads").toArray();
    const QString url = downloads.isEmpty() ? file.value("url").toString() : downloads.first().toString();
    if (file.isEmpty() || url.isEmpty()) {
        done(false, "该版本没有可下载的文件");
        return;
    }
    const QString filename = sanitizeFileName(file.value("filename").toString());
    const QString sha1 = file.value("hashes").toObject().value("sha1").toString();
    const QString folder = target.kind == "shader" ? "/shaderpacks" : "/mods";
    const QString path = AppPaths::instanceDir(target.instanceId) + folder + "/" + filename;
    setContentStatus(QString("正在下载 %1 → 实例 %2…").arg(filename, target.instanceId));
    downloadFile(url, path, sha1, [done, filename](bool ok, const QString& error) {
        if (!ok) done(false, filename + "：" + error);
        else done(true, {});
    });
}

// ---------------------------------------------------------------------------
// CurseForge 源安装
// ---------------------------------------------------------------------------

void Backend::requestCurseforgeApi(const QString& officialUrl,
                                   std::function<void(const QJsonDocument&, const QString&)> done) {
    // 参考 PCL2 DlModRequest：优先 MCIM 免 Key 镜像（偶发 502 重试一次），再回退官方 API
    QString mcimUrl = officialUrl;
    mcimUrl.replace(QStringLiteral("https://api.curseforge.com/"), QStringLiteral("https://mod.mcimirror.top/curseforge/"));
    QStringList urls{mcimUrl};
    if (mcimUrl != officialUrl) urls << mcimUrl;
    urls << officialUrl;
    requestJsonUrls(urls, 0, done);
}

void Backend::installCurseforgeDependencies(const QStringList& depIds, int index,
                                            const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                            std::function<void(bool, const QString&)> done) {
    if (index >= depIds.size()) {
        done(true, {});
        return;
    }
    ContentTarget depTarget = target;
    depTarget.kind = QStringLiteral("mod"); // CF 模组前置依赖一律放进 mods 目录
    const QString depId = depIds.at(index);
    installContentProjectCurseforge(depId, QString(), depTarget, seen,
        [this, depIds, index, target, seen, done](bool ok, const QString& error) {
            if (!ok) {
                done(false, "前置依赖安装失败：" + error);
                return;
            }
            installCurseforgeDependencies(depIds, index + 1, target, seen, done);
        });
}

void Backend::installContentProjectCurseforge(const QString& projectId, const QString& forcedVersionId,
                                              const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                              std::function<void(bool, const QString&)> done) {
    const QString seenKey = QStringLiteral("cf:") + projectId;
    if (seen->contains(seenKey)) {
        done(true, {});
        return;
    }
    seen->insert(seenKey);

    // 非纯数字 ID（如 cf:slug）先通过 cfwidget 换取数字 projectId
    if (projectId.toLongLong() <= 0) {
        cfWidgetRequest(target.kind, projectId, [this, projectId, forcedVersionId, target, seen, done]
                                                     (const QJsonDocument& doc, const QString& err) {
            const qint64 realId = static_cast<qint64>(doc.object().value("id").toDouble());
            if (!err.isEmpty() || realId <= 0) {
                installCurseforgeViaWidget(projectId, forcedVersionId, target, seen, done);
                return;
            }
            installContentProjectCurseforge(QString::number(realId), forcedVersionId, target, seen, done);
        });
        return;
    }

    // 主流程：走 MCIM 官方 API 文件接口，拿到 relationType=3 前置依赖并递归安装（照 PCL2）
    const QString filesUrl = QString("https://api.curseforge.com/v1/mods/%1/files?pageSize=100").arg(projectId);
    requestCurseforgeApi(filesUrl, [this, projectId, forcedVersionId, target, seen, done]
                                   (const QJsonDocument& document, const QString& error) {
        auto startFileWithDeps = [this, target, seen, done](const QJsonObject& normalized) {
            QStringList depIds;
            for (const auto& d : normalized.value("dependencies").toArray()) {
                const auto obj = d.toObject();
                if (obj.value("relationType").toInt() != 3) continue; // 3 = 必须前置依赖
                const QString depModId = QString::number(static_cast<qint64>(obj.value("modId").toDouble()));
                if (depModId != QStringLiteral("0") && !depIds.contains(depModId)) depIds.append(depModId);
            }
            if (depIds.isEmpty()) {
                downloadContentFileCurseforge(normalized, target, done);
                return;
            }
            installCurseforgeDependencies(depIds, 0, target, seen,
                [this, normalized, target, done](bool ok, const QString& err) {
                    if (!ok) {
                        done(false, err);
                        return;
                    }
                    downloadContentFileCurseforge(normalized, target, done);
                });
        };

        if (error.isEmpty() && document.isObject() && document.object().value("data").isArray()) {
            QJsonArray normalizedFiles;
            QJsonObject directMatch;
            for (const auto& v : document.object().value("data").toArray()) {
                const auto raw = v.toObject();
                const QString fid = QString::number(static_cast<qint64>(raw.value("id").toDouble()));
                const auto norm = curseforge::normalizeFile(raw);
                if (norm.value("filename").toString().isEmpty()) continue;
                normalizedFiles.append(norm);
                if (!forcedVersionId.isEmpty() && fid == forcedVersionId) directMatch = norm;
            }
            if (!forcedVersionId.isEmpty()) {
                if (!directMatch.isEmpty()) {
                    startFileWithDeps(directMatch);
                    return;
                }
                // 指定版本不在最新 100 条内：请求单文件接口
                requestCurseforgeApi(QString("https://api.curseforge.com/v1/mods/%1/files/%2").arg(projectId, forcedVersionId),
                    [this, projectId, forcedVersionId, target, seen, startFileWithDeps, done](const QJsonDocument& single, const QString& sErr) {
                        const auto data = single.object().value("data").toObject();
                        if (!sErr.isEmpty() || data.isEmpty()) {
                            installCurseforgeViaWidget(projectId, forcedVersionId, target, seen, done);
                            return;
                        }
                        startFileWithDeps(curseforge::normalizeFile(data));
                    });
                return;
            }
            const auto picked = curseforge::pickFile(normalizedFiles, target.gameVersion, target.loader, target.kind == "mod");
            if (picked.isEmpty()) {
                installCurseforgeViaWidget(projectId, forcedVersionId, target, seen, done);
                return;
            }
            startFileWithDeps(picked);
            return;
        }
        // MCIM 不可用时回退原有 cfwidget 流程（不带依赖解析）
        installCurseforgeViaWidget(projectId, forcedVersionId, target, seen, done);
    });
}

void Backend::installCurseforgeViaWidget(const QString& projectId, const QString& forcedVersionId,
                                         const ContentTarget& target, QSharedPointer<QSet<QString>> seen,
                                         std::function<void(bool, const QString&)> done) {
    Q_UNUSED(seen)
    auto onFile = [this, target, done](const QJsonObject& file) {
        const QString fileId = file.value("fileId").toString();
        if (fileId.isEmpty()) {
            done(false, "未找到可用的 CurseForge 文件");
            return;
        }
        downloadContentFileCurseforge(file, target, done);
    };
    cfWidgetRequest(target.kind, projectId,
                    [this, projectId, forcedVersionId, target, onFile, done](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty()) {
            done(false, "CurseForge 版本获取失败：" + error);
            return;
        }
        if (!forcedVersionId.isEmpty()) {
            for (const auto& value : document.object().value("files").toArray()) {
                const auto file = value.toObject();
                if (QString::number(static_cast<qint64>(file.value("id").toDouble())) == forcedVersionId) {
                    onFile(curseforge::normalizeFile(file));
                    return;
                }
            }
            done(false, "未找到 CurseForge 文件 " + forcedVersionId);
            return;
        }
        QJsonArray files;
        for (const auto& value : document.object().value("files").toArray()) {
            files.append(curseforge::normalizeFile(value.toObject()));
        }
        const auto picked = curseforge::pickFile(files, target.gameVersion, target.loader, target.kind == "mod");
        if (picked.isEmpty()) {
            done(false, QString("CurseForge 上未找到适配 Minecraft %1%2 的版本")
                            .arg(target.gameVersion, target.kind == "mod" ? " / " + target.loader : QString()));
            return;
        }
        onFile(picked);
    });
}

void Backend::downloadContentFileCurseforge(const QJsonObject& file, const ContentTarget& target,
                                            std::function<void(bool, const QString&)> done) {
    const QString filename = sanitizeFileName(file.value("filename").toString());
    const QString fileId = file.value("fileId").toString();
    QStringList urls;
    const QString apiUrl = file.value("url").toString();
    // 只接受 forgecdn 文件直链，防止把网页链接当 jar 下载
    if (!apiUrl.isEmpty() && apiUrl.contains("forgecdn.net/")) urls << apiUrl;
    const auto constructed = itsl3::DownloadSource::curseforgeFileCandidates(
        fileId.toInt(), filename.toStdString());
    for (const auto& item : constructed) urls << QString::fromStdString(item);
    if (urls.isEmpty()) {
        done(false, "该文件没有可下载的地址");
        return;
    }
    const QString sha1 = file.value("sha1").toString();
    const QString folder = target.kind == "shader" ? "/shaderpacks" : "/mods";
    const QString path = AppPaths::instanceDir(target.instanceId) + folder + "/" + filename;
    setContentStatus(QString("正在下载 %1 → 实例 %2…").arg(filename, target.instanceId));
    downloadFileUrls(urls, 0, path, sha1, [done, filename](bool ok, const QString& error) {
        if (!ok) done(false, filename + "：" + error);
        else done(true, {});
    });
}

void Backend::installMod(const QString& projectId, const QString& title, const QString& instanceId,
                         const QString& source) {
    enqueueContent({"mod", projectId, QString(), title, instanceId, QString(), source});
}

void Backend::installShader(const QString& projectId, const QString& title, const QString& instanceId,
                            const QString& source) {
    enqueueContent({"shader", projectId, QString(), title, instanceId, QString(), source});
}

void Backend::resolveVersionUrl(const QString& gameVersion,
                                std::function<void(const QString&, const QString&)> done) {
    for (const auto& value : m_repository.versions()) {
        const auto item = value.toMap();
        if (item.value("id").toString() == gameVersion) {
            done(item.value("url").toString(), {});
            return;
        }
    }
    const QStringList manifests{
        "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json",
        "https://bmclapi2.bangbang93.com/mc/game/version_manifest_v2.json"
    };
    auto head = QSharedPointer<QStringList>::create(manifests);
    auto step = QSharedPointer<std::function<void(int)>>::create();
    *step = [this, gameVersion, done, head, step](int index) {
        if (index >= head->size()) {
            done({}, "未找到 Minecraft " + gameVersion + " 的版本信息");
            return;
        }
        requestJson((*head)[index], [this, index, gameVersion, done, step](const QJsonDocument& document, const QString& error) {
            if (!error.isEmpty() || !document.isObject()) {
                (*step)(index + 1);
                return;
            }
            for (const auto& value : document.object().value("versions").toArray()) {
                const auto item = value.toObject();
                if (item.value("id").toString() == gameVersion) {
                    done(item.value("url").toString(), {});
                    return;
                }
            }
            done({}, "版本清单中不存在 Minecraft " + gameVersion);
        });
    };
    (*step)(0);
}

void Backend::importModpackFile(const QString& localPath) {
    QString path = localPath.trimmed();
    if (path.startsWith(QStringLiteral("file:"))) path = QUrl(path).toLocalFile();
    if (!QFileInfo::exists(path)) {
        emit notice("整合包文件不存在：" + path, true);
        return;
    }
    if (m_contentBusy || m_repository.busy()) {
        emit notice("已有安装或下载任务正在进行，请等待完成后再导入整合包", true);
        return;
    }
    startContentTask("正在解压并解析本地整合包…");
    const QString base = sanitizeInstanceId(QFileInfo(path).completeBaseName());
    QString packId = base;
    for (int n = 2; n < 200; ++n) {
        const bool existsOnDisk = QDir(AppPaths::versionsDir() + "/" + packId).exists()
                                  || QDir(AppPaths::instanceDir(packId)).exists();
        if (!existsOnDisk) break;
        packId = base + "-" + QString::number(n);
    }
    const QString extractDir = AppPaths::dataRoot() + "/cache/modpacks/" + packId + "-extract";
    const QString cachedArchive = AppPaths::dataRoot() + "/cache/modpacks/" + packId + "-local.zip";
    const QString fallbackName = QFileInfo(path).completeBaseName();
    QDir(extractDir).removeRecursively();
    QDir().mkpath(extractDir);
    QDir().mkpath(QFileInfo(cachedArchive).absolutePath());

    QThreadPool::globalInstance()->start([this, path, extractDir, cachedArchive, packId, fallbackName]() {
        QFile::remove(cachedArchive);
        QString error;
        if (!QFile::copy(path, cachedArchive)) error = QStringLiteral("无法复制整合包到临时缓存目录");
        std::string zipError;
        if (error.isEmpty() && itsl3::ZipArchive::extractAll(cachedArchive.toStdString(), extractDir.toStdString(), &zipError) < 0) {
            error = QStringLiteral("解压失败：") + QString::fromStdString(zipError);
        }
        QMetaObject::invokeMethod(this, [this, error, packId, extractDir, cachedArchive, fallbackName]() {
            if (!m_pack.active || m_pack.packId != packId) return;
            if (!error.isEmpty()) {
                finishPack(false, "本地整合包读取失败：" + error);
                return;
            }
            m_pack.title = fallbackName;
            m_pack.displayName = fallbackName;
            loadLocalModpackFromZip();
        }, Qt::QueuedConnection);
    });

    m_pack = PackTask();
    m_pack.active = true;
    m_pack.title = fallbackName;
    m_pack.displayName = fallbackName;
    m_pack.packId = packId;
    m_pack.packSource = QStringLiteral("local");
    m_pack.mrpackPath = cachedArchive;
    m_pack.extractDir = extractDir;
}

void Backend::loadLocalModpackFromZip() {
    if (!m_pack.active) return;
    const QString root = locateModpackRoot(m_pack.extractDir, {
        QStringLiteral("modrinth.index.json"), QStringLiteral("manifest.json"), QStringLiteral("modpack.json"),
        QStringLiteral("mcbbs.packmeta"), QStringLiteral("mmc-pack.json")
    });

    auto beginMc = [this]() {
        if (m_pack.gameVersion.isEmpty()) {
            finishPack(false, "整合包未声明 Minecraft 版本");
            return;
        }
        m_pack.stage = "mc";
        setContentStatus("整合包「" + m_pack.displayName + "」：正在安装 Minecraft " + m_pack.gameVersion + "…");
        resolveVersionUrl(m_pack.gameVersion, [this](const QString& versionUrl, const QString& error) {
            if (!m_pack.active) return;
            if (!error.isEmpty()) { finishPack(false, error); return; }
            if (m_repository.busy()) { finishPack(false, "启动器正忙，无法开始安装"); return; }
            m_repository.installVersion(m_pack.gameVersion, versionUrl, "release");
        });
    };

    auto readJsonFile = [](const QString& path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
        return QJsonDocument::fromJson(f.readAll()).object();
    };

    auto readPackDir = [&](const QString& overridesCandidate) {
        if (QDir(overridesCandidate).exists()) m_pack.overridesDir = overridesCandidate;
        m_pack.clientOverridesDir = root + "/client-overrides";
        if (!QDir(m_pack.clientOverridesDir).exists()) m_pack.clientOverridesDir.clear();
        capturePackIcon(root);
    };

    // 1. Modrinth modrinth.index.json
    if (QFileInfo::exists(root + "/modrinth.index.json")) {
        const auto index = readJsonFile(root + "/modrinth.index.json");
        if (index.isEmpty()) { finishPack(false, "modrinth.index.json 格式损坏"); return; }
        const auto deps = index.value(QStringLiteral("dependencies")).toObject();
        m_pack.gameVersion = deps.value(QStringLiteral("minecraft")).toString().trimmed();
        m_pack.displayName = index.value(QStringLiteral("name")).toString(m_pack.displayName);
        m_pack.files = index.value(QStringLiteral("files")).toArray();
        if (deps.contains(QStringLiteral("fabric-loader"))) {
            m_pack.loaderKind = QStringLiteral("fabric"); m_pack.loaderVersion = deps.value(QStringLiteral("fabric-loader")).toString();
        } else if (deps.contains(QStringLiteral("quilt-loader"))) {
            m_pack.loaderKind = QStringLiteral("quilt"); m_pack.loaderVersion = deps.value(QStringLiteral("quilt-loader")).toString();
        } else if (deps.contains(QStringLiteral("neoforge"))) {
            m_pack.loaderKind = QStringLiteral("neoforge"); m_pack.loaderVersion = deps.value(QStringLiteral("neoforge")).toString();
        } else if (deps.contains(QStringLiteral("forge"))) {
            m_pack.loaderKind = QStringLiteral("forge"); m_pack.loaderVersion = deps.value(QStringLiteral("forge")).toString();
        }
        readPackDir(root + "/overrides");
        beginMc();
        return;
    }

    // 2. CurseForge manifest.json（复用在线 manifest 解析，支持 overrides 自定义目录与嵌套子目录）
    if (QFileInfo::exists(root + "/manifest.json")) {
        m_pack.packSource = QStringLiteral("curseforge");
        setupPackFromManifest(m_pack.displayName, QString());
        return;
    }

    // 3. HMCL modpack.json
    if (QFileInfo::exists(root + "/modpack.json")) {
        const auto json = readJsonFile(root + "/modpack.json");
        const auto packObj = json.value(QStringLiteral("modpack")).toObject();
        m_pack.displayName = packObj.value(QStringLiteral("name")).toString(json.value(QStringLiteral("name")).toString(m_pack.displayName));
        m_pack.gameVersion = json.value(QStringLiteral("gameVersion")).toString(json.value(QStringLiteral("minecraft")).toString()).trimmed();
        const auto loaderObj = json.value(QStringLiteral("loader")).toObject();
        QString ltype = loaderObj.value(QStringLiteral("type")).toString().toLower();
        QString lver = loaderObj.value(QStringLiteral("version")).toString();
        if (ltype.isEmpty()) {
            for (const char* cand : {"fabric", "quilt", "forge", "neoforge"}) {
                if (loaderObj.contains(QString::fromLatin1(cand))) {
                    ltype = QString::fromLatin1(cand);
                    lver = loaderObj.value(QString::fromLatin1(cand)).toString();
                    break;
                }
            }
        }
        if (ltype == QLatin1String("vanilla")) ltype.clear();
        m_pack.loaderKind = ltype;
        m_pack.loaderVersion = lver;
        const auto filesArr = json.value(QStringLiteral("files")).toArray();
        for (const auto& fv : filesArr) {
            const auto f = fv.toObject();
            if (f.value(QStringLiteral("path")).toString().isEmpty()) continue;
            QJsonObject item = f;
            if (f.value(QStringLiteral("downloads")).isUndefined() && f.contains(QStringLiteral("url")))
                item.insert(QStringLiteral("downloads"), QJsonArray{f.value(QStringLiteral("url")).toString()});
            m_pack.files.append(item);
        }
        readPackDir(root + "/overrides");
        if (m_pack.overridesDir.isEmpty() && (QDir(root + "/mods").exists() || QDir(root + "/config").exists())) {
            m_pack.overridesDir = root;
        }
        beginMc();
        return;
    }

    // 4. MCBBS mcbbs.packmeta（也兼容 itsl3 旧版导出）
    if (QFileInfo::exists(root + "/mcbbs.packmeta")) {
        const auto meta = readJsonFile(root + "/mcbbs.packmeta");
        for (const auto& av : meta.value(QStringLiteral("addons")).toArray()) {
            const auto a = av.toObject();
            const QString id = a.value(QStringLiteral("id")).toString().toLower();
            const QString ver = a.value(QStringLiteral("version")).toString();
            if (id == QLatin1String("minecraft")) m_pack.gameVersion = ver;
            else if (id == QLatin1String("forge") || id == QLatin1String("fabric") || id == QLatin1String("neoforge") || id == QLatin1String("quilt")) {
                m_pack.loaderKind = id;
                m_pack.loaderVersion = ver;
            }
        }
        for (const auto& fv : meta.value(QStringLiteral("files")).toArray()) {
            const auto f = fv.toObject();
            QJsonObject item = f;
            QString rel = f.value(QStringLiteral("path")).toString();
            if (rel.isEmpty() && f.contains(QStringLiteral("filename"))) rel = QStringLiteral("mods/") + f.value(QStringLiteral("filename")).toString();
            item.insert(QStringLiteral("path"), rel);
            if (f.value(QStringLiteral("downloads")).isUndefined() && f.contains(QStringLiteral("url")))
                item.insert(QStringLiteral("downloads"), QJsonArray{f.value(QStringLiteral("url")).toString()});
            m_pack.files.append(item);
        }
        readPackDir(root + "/overrides");
        beginMc();
        return;
    }

    // 5. MultiMC mmc-pack.json + instance.cfg + .minecraft 覆盖
    if (QFileInfo::exists(root + "/mmc-pack.json")) {
        const auto packJson = readJsonFile(root + "/mmc-pack.json");
        for (const auto& cv : packJson.value(QStringLiteral("components")).toArray()) {
            const auto c = cv.toObject();
            const QString uid = c.value(QStringLiteral("uid")).toString();
            const QString id = c.value(QStringLiteral("id")).toString().toLower();
            const QString ver = c.value(QStringLiteral("version")).toString();
            if (uid == QLatin1String("net.minecraft") || id == QLatin1String("minecraft")) m_pack.gameVersion = ver;
            else if (uid == QLatin1String("net.fabricmc.fabric-loader") || id == QLatin1String("fabric")) {
                m_pack.loaderKind = QStringLiteral("fabric"); m_pack.loaderVersion = ver;
            } else if (uid == QLatin1String("org.quiltmc.quilt-loader") || id == QLatin1String("quilt")) {
                m_pack.loaderKind = QStringLiteral("quilt"); m_pack.loaderVersion = ver;
            } else if (uid == QLatin1String("net.minecraftforge") || id == QLatin1String("forge")) {
                m_pack.loaderKind = QStringLiteral("forge"); m_pack.loaderVersion = ver;
            } else if (uid == QLatin1String("org.neoforged.neoforge") || id == QLatin1String("neoforge")) {
                m_pack.loaderKind = QStringLiteral("neoforge"); m_pack.loaderVersion = ver;
            }
        }
        if (QFileInfo::exists(root + "/instance.cfg")) {
            QSettings cfg(root + "/instance.cfg", QSettings::IniFormat);
            const QString cfgName = cfg.value(QStringLiteral("name")).toString().trimmed();
            if (!cfgName.isEmpty()) m_pack.displayName = cfgName;
            m_pack.jvmArgsFromPack = cfg.value(QStringLiteral("jvmArgs")).toString();
        }
        if (QDir(root + "/.minecraft").exists()) readPackDir(root + "/.minecraft");
        else readPackDir(root + "/minecraft");
        beginMc();
        return;
    }

    finishPack(false, "无法识别的本地整合包格式（支持 Modrinth .mrpack、CurseForge zip、HMCL、MultiMC、MCBBS）");
}

void Backend::installModpack(const QString& projectId, const QString& title, const QString& slug,
                             const QString& source) {
    if (source == QLatin1String("curseforge")) {
        installModpackCurseforge(projectId, title, slug);
        return;
    }
    if (m_contentBusy) {
        emit notice("已有内容安装任务正在运行，请等待完成", true);
        return;
    }
    if (m_repository.busy()) {
        emit notice("版本安装任务正在运行，请稍后再安装整合包", true);
        return;
    }
    startContentTask("正在获取整合包信息…");
    requestJsonUrls(urlCandidates("https://api.modrinth.com/v2/project/" + projectId + "/version"), 0,
                [this, projectId, title, slug, source](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty() || !document.isArray()) {
            finishContentTask(false, "整合包版本获取失败：" + error);
            return;
        }
        QJsonObject chosen;
        QJsonObject chosenFile;
        for (const auto& value : document.array()) {
            const auto version = value.toObject();
            QJsonObject primary;
            for (const auto& item : version.value("files").toArray()) {
                const auto file = item.toObject();
                if (file.value("primary").toBool(false)) {
                    primary = file;
                    break;
                }
            }
            if (primary.isEmpty()) continue;
            if (chosen.isEmpty() || version.value("version_type").toString() == "release") {
                chosen = version;
                chosenFile = primary;
                if (version.value("version_type").toString() == "release") break;
            }
        }
        if (chosen.isEmpty() || chosenFile.isEmpty()) {
            finishContentTask(false, "该整合包没有可下载的文件");
            return;
        }
        const auto downloads = chosenFile.value("downloads").toArray();
        const QString packUrl = downloads.isEmpty() ? chosenFile.value("url").toString() : downloads.first().toString();
        if (packUrl.isEmpty()) {
            finishContentTask(false, "整合包下载地址为空");
            return;
        }
        const QString base = sanitizeInstanceId(slug.isEmpty() ? title : slug);
        QString packId = base;
        for (int n = 2; n < 100; ++n) {
            const bool existsOnDisk = QDir(AppPaths::versionsDir() + "/" + packId).exists()
                                      || QDir(AppPaths::instanceDir(packId)).exists();
            if (!existsOnDisk) break;
            packId = base + "-" + QString::number(n);
        }
        m_pack = PackTask();
        m_pack.active = true;
        m_pack.projectId = projectId;
        m_pack.title = title;
        m_pack.slug = slug;
        m_pack.packId = packId;
        m_pack.displayName = title;
        m_pack.packSource = source == "curseforge" ? QStringLiteral("curseforge") : QStringLiteral("modrinth");
        m_pack.iconUrl = cachedProjectIconUrl(m_contentResults, projectId);
        m_pack.mrpackPath = AppPaths::dataRoot() + "/cache/modpacks/" + packId + ".mrpack";
        m_pack.extractDir = AppPaths::dataRoot() + "/cache/modpacks/" + packId + "-extract";
        const QString sha1 = chosenFile.value("hashes").toObject().value("sha1").toString();
        setContentStatus("正在下载整合包：" + title + "…");
        downloadFile(packUrl, m_pack.mrpackPath, sha1, [this, title, projectId](bool ok, const QString& downloadError) {
            if (!ok) {
                finishPack(false, "整合包下载失败：" + downloadError);
                return;
            }
            setupPackFromIndex(title, projectId);
        });
    });
}

void Backend::installModpackCurseforge(const QString& projectId, const QString& title, const QString& slug) {
    if (m_contentBusy) {
        emit notice("已有内容安装任务正在运行，请等待完成", true);
        return;
    }
    if (m_repository.busy()) {
        emit notice("版本安装任务正在运行，请稍后再安装整合包", true);
        return;
    }
    startContentTask("正在获取 CurseForge 整合包信息…");
    auto pickAndDownload = [this, projectId, title, slug](const QJsonArray& files) {
        // 整合包文件不做游戏版本过滤：优先最新正式版
        QJsonObject chosen;
        QDateTime chosenDate;
        for (const auto& value : files) {
            const auto file = curseforge::normalizeFile(value.toObject());
            if (file.value("filename").toString().isEmpty()) continue;
            const QDateTime date = QDateTime::fromString(file.value("date").toString(), Qt::ISODateWithMs);
            const bool chosenIsRelease = !chosen.isEmpty() && chosen.value("type").toString() == "release";
            const bool isRelease = file.value("type").toString() == "release";
            if (chosen.isEmpty() || (isRelease && !chosenIsRelease)
                || (isRelease == chosenIsRelease && date.isValid() && (!chosenDate.isValid() || date > chosenDate))) {
                chosen = file;
                chosenDate = date;
            }
        }
        if (chosen.isEmpty()) {
            finishPack(false, "该整合包没有可下载的文件");
            return;
        }
        const QString base = sanitizeInstanceId(slug.isEmpty() ? title : slug);
        QString packId = base;
        for (int n = 2; n < 100; ++n) {
            const bool existsOnDisk = QDir(AppPaths::versionsDir() + "/" + packId).exists()
                                      || QDir(AppPaths::instanceDir(packId)).exists();
            if (!existsOnDisk) break;
            packId = base + "-" + QString::number(n);
        }
        m_pack = PackTask();
        m_pack.active = true;
        m_pack.projectId = projectId;
        m_pack.title = title;
        m_pack.slug = slug;
        m_pack.packId = packId;
        m_pack.displayName = title;
        m_pack.packSource = "curseforge";
        m_pack.iconUrl = cachedProjectIconUrl(m_contentResults, projectId);
        m_pack.mrpackPath = AppPaths::dataRoot() + "/cache/modpacks/" + packId + ".zip";
        m_pack.extractDir = AppPaths::dataRoot() + "/cache/modpacks/" + packId + "-extract";
        QStringList urls;
        if (!chosen.value("url").toString().isEmpty()) urls << chosen.value("url").toString();
        const auto constructed = itsl3::DownloadSource::curseforgeFileCandidates(
            chosen.value("fileId").toString().toInt(), chosen.value("filename").toString().toStdString());
        for (const auto& item : constructed) urls << QString::fromStdString(item);
        setContentStatus("正在下载整合包：" + title + "…");
        downloadFileUrls(urls, 0, m_pack.mrpackPath, chosen.value("sha1").toString(),
                         [this, title, projectId](bool ok, const QString& downloadError) {
            if (!m_pack.active) return;
            if (!ok) {
                finishPack(false, "整合包下载失败：" + downloadError);
                return;
            }
            setupPackFromManifest(title, projectId);
        });
    };
    cfWidgetRequest("modpack", projectId,
                    [this, pickAndDownload](const QJsonDocument& document, const QString& error) {
        if (!error.isEmpty()) {
            finishPack(false, "整合包信息获取失败：" + error);
            return;
        }
        pickAndDownload(document.object().value("files").toArray());
    });
}

void Backend::setupPackFromManifest(const QString& title, const QString& projectId) {
    if (!m_pack.active) return;
    QDir(m_pack.extractDir).removeRecursively();
    QDir().mkpath(m_pack.extractDir);
    std::string zipError;
    if (itsl3::ZipArchive::extractAll(m_pack.mrpackPath.toStdString(), m_pack.extractDir.toStdString(), &zipError) < 0) {
        finishPack(false, "整合包解压失败：" + QString::fromStdString(zipError));
        return;
    }
    QString manifestPath = m_pack.extractDir + "/manifest.json";
    if (!QFile::exists(manifestPath)) {
        // 部分 CurseForge 压缩包会把内容放在单一子目录里
        QDirIterator it(m_pack.extractDir, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString candidate = it.next();
            if (QFileInfo(candidate).fileName() == "manifest.json") {
                manifestPath = candidate;
                break;
            }
        }
    }
    QFile manifestFile(manifestPath);
    if (!manifestFile.open(QIODevice::ReadOnly)) {
        finishPack(false, "整合包缺少 manifest.json（仅支持 CurseForge 整合包 zip）");
        return;
    }
    const auto manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();
    if (manifest.value("manifestType").toString() != "minecraftModpack") {
        finishPack(false, "这不是 CurseForge 整合包（manifestType 不匹配）");
        return;
    }
    const auto minecraft = manifest.value("minecraft").toObject();
    m_pack.gameVersion = minecraft.value("version").toString().trimmed();
    if (m_pack.gameVersion.isEmpty()) {
        finishPack(false, "整合包未声明 Minecraft 版本");
        return;
    }
    for (const auto& value : minecraft.value("modLoaders").toArray()) {
        const auto loader = value.toObject();
        const QString id = loader.value("id").toString();
        const int dash = id.indexOf('-');
        if (dash <= 0) continue;
        const QString kind = id.left(dash).toLower();
        if (!loader.value("primary").toBool(true) && minecraft.value("modLoaders").toArray().size() > 1) continue;
        m_pack.loaderKind = kind;
        m_pack.loaderVersion = id.mid(dash + 1);
        break;
    }
    const QString indexName = manifest.value("name").toString().trimmed();
    m_pack.displayName = indexName.isEmpty() ? title : indexName;
    m_pack.files = manifest.value("files").toArray();
    // manifest 可能在 zip 的子目录里，overrides 相对 manifest 所在目录
    const QString packRoot = QFileInfo(manifestPath).absolutePath();
    const QString overridesName = manifest.value("overrides").toString().trimmed().isEmpty()
                                      ? QStringLiteral("overrides") : manifest.value("overrides").toString().trimmed();
    capturePackIcon(packRoot);
    m_pack.overridesDir = packRoot + "/" + overridesName;
    if (!QDir(m_pack.overridesDir).exists()) m_pack.overridesDir.clear();
    m_pack.stage = "mc";
    setContentStatus("整合包「" + m_pack.displayName + "」：正在安装 Minecraft " + m_pack.gameVersion + "…");
    resolveVersionUrl(m_pack.gameVersion, [this](const QString& versionUrl, const QString& error) {
        if (!m_pack.active) return;
        if (!error.isEmpty()) {
            finishPack(false, error);
            return;
        }
        if (m_repository.busy()) {
            finishPack(false, "启动器正忙，无法开始安装");
            return;
        }
        m_repository.installVersion(m_pack.gameVersion, versionUrl, "release");
    });
}

void Backend::setupPackFromIndex(const QString& title, const QString& projectId) {
    if (!m_pack.active) return;
    QDir(m_pack.extractDir).removeRecursively();
    QDir().mkpath(m_pack.extractDir);
    std::string zipError;
    if (itsl3::ZipArchive::extractAll(m_pack.mrpackPath.toStdString(), m_pack.extractDir.toStdString(), &zipError) < 0) {
        finishPack(false, "整合包解压失败：" + QString::fromStdString(zipError));
        return;
    }
    QFile indexFile(m_pack.extractDir + "/modrinth.index.json");
    if (!indexFile.open(QIODevice::ReadOnly)) {
        finishPack(false, "整合包缺少 modrinth.index.json（仅支持 Modrinth .mrpack 整合包）");
        return;
    }
    const auto indexDoc = QJsonDocument::fromJson(indexFile.readAll());
    if (!indexDoc.isObject()) {
        finishPack(false, "整合包索引格式错误");
        return;
    }
    const auto index = indexDoc.object();
    const auto dependencies = index.value("dependencies").toObject();
    const QString game = dependencies.value("minecraft").toString().trimmed();
    if (game.isEmpty()) {
        finishPack(false, "整合包未声明 Minecraft 版本");
        return;
    }
    m_pack.gameVersion = game;
    m_pack.projectId = projectId;
    const QString indexName = index.value("name").toString().trimmed();
    m_pack.displayName = indexName.isEmpty() ? title : indexName;
    m_pack.files = index.value("files").toArray();
    if (dependencies.contains("fabric-loader")) {
        m_pack.loaderKind = "fabric";
        m_pack.loaderVersion = dependencies.value("fabric-loader").toString();
    } else if (dependencies.contains("quilt-loader")) {
        m_pack.loaderKind = "quilt";
        m_pack.loaderVersion = dependencies.value("quilt-loader").toString();
    } else if (dependencies.contains("neoforge") || dependencies.value("forge").toString() == "neoforge") {
        m_pack.loaderKind = "neoforge";
        QString version = dependencies.value("neoforge").toString().trimmed();
        if (version.isEmpty() || version == "neoforge") version = dependencies.value("forge").toString().trimmed();
        if (version == "neoforge") version.clear();
        m_pack.loaderVersion = version;
    } else if (dependencies.contains("forge")) {
        m_pack.loaderKind = "forge";
        m_pack.loaderVersion = dependencies.value("forge").toString();
    }
    capturePackIcon(m_pack.extractDir);
    m_pack.overridesDir = m_pack.extractDir + "/overrides";
    if (!QDir(m_pack.overridesDir).exists()) m_pack.overridesDir.clear();
    m_pack.clientOverridesDir = m_pack.extractDir + "/client-overrides";
    if (!QDir(m_pack.clientOverridesDir).exists()) m_pack.clientOverridesDir.clear();
    m_pack.stage = "mc";
    setContentStatus("整合包「" + m_pack.displayName + "」：正在安装 Minecraft " + game + "…");
    resolveVersionUrl(game, [this, game](const QString& versionUrl, const QString& error) {
        if (!m_pack.active) return;
        if (!error.isEmpty()) {
            finishPack(false, error);
            return;
        }
        if (m_repository.busy()) {
            finishPack(false, "启动器正忙，无法开始安装");
            return;
        }
        m_repository.installVersion(game, versionUrl, "release");
    });
}

void Backend::onRepositoryInstallFinished(bool success, const QString& message) {
    if (!m_pack.active) return;
    if (m_pack.stage != "mc" && m_pack.stage != "loader") return;
    if (!success) {
        finishPack(false, "整合包安装中断：" + message);
        return;
    }
    if (m_pack.stage == "mc" && !m_pack.loaderKind.isEmpty()) {
        m_pack.stage = "loader";
        setContentStatus("整合包「" + m_pack.displayName + "」：正在安装 " + m_pack.loaderKind + " "
                         + m_pack.loaderVersion + " 加载器…");
        m_repository.installLoader(m_pack.gameVersion, m_pack.loaderKind, m_pack.loaderVersion);
        return;
    }
    m_pack.stage = "files";
    createPackVersionAndFiles();
}

void Backend::createPackVersionAndFiles() {
    if (!m_pack.active) return;
    if (m_pack.packSource == "curseforge" && !m_pack.manifestResolved) {
        resolvePackManifestFiles();
        return;
    }
    const QString packId = m_pack.packId;
    const QString versionsRoot = AppPaths::versionsDir();
    const QString parentId = m_repository.lastInstalledId().isEmpty() ? m_pack.gameVersion
                                                                      : m_repository.lastInstalledId();
    const QString dir = versionsRoot + "/" + packId;
    QDir().mkpath(dir);
    QSaveFile versionFile(dir + "/" + packId + ".json");
    if (!versionFile.open(QIODevice::WriteOnly)) {
        finishPack(false, fileErrorText("无法写入整合包版本", dir, versionFile.errorString()));
        return;
    }
    const QJsonObject versionJson{
        {"id", packId},
        {"inheritsFrom", parentId},
        {"type", "release"}
    };
    versionFile.write(QJsonDocument(versionJson).toJson(QJsonDocument::Compact));
    if (!versionFile.commit()) {
        finishPack(false, fileErrorText("无法保存整合包版本", dir + "/" + packId + ".json", versionFile.errorString()));
        return;
    }
    const QString instanceDir = AppPaths::instanceDir(packId);
    if (!QDir().mkpath(instanceDir)) {
        finishPack(false, fileErrorText("无法创建整合包实例目录", instanceDir, QString()));
        return;
    }
    QSettings ini(AppPaths::instanceConfigPath(packId), QSettings::IniFormat);
    ini.setValue("instance/name", m_pack.displayName);
    ini.setValue("pack/gameVersion", m_pack.gameVersion);
    ini.setValue("pack/loader", m_pack.loaderKind.isEmpty() ? QString("vanilla") : m_pack.loaderKind);
    ini.setValue("pack/loaderVersion", m_pack.loaderVersion);
    ini.setValue("pack/projectId", m_pack.projectId);
    if (!m_pack.jvmArgsFromPack.trimmed().isEmpty()) ini.setValue("launch/jvmArgs", m_pack.jvmArgsFromPack.trimmed());
    ini.sync();
    copyDirectory(m_pack.overridesDir, instanceDir);
    copyDirectory(m_pack.clientOverridesDir, instanceDir);
    m_pack.fileIndex = 0;
    m_pack.downloadedFiles = 0;
    setContentStatus("整合包「" + m_pack.displayName + "」：准备下载附加文件…");
    downloadNextPackFile();
}

void Backend::downloadNextPackFile() {
    while (m_pack.active && m_pack.fileIndex < m_pack.files.size()) {
        const auto file = m_pack.files[m_pack.fileIndex].toObject();
        ++m_pack.fileIndex;
        if (file.value("env").toObject().value("client").toString() == "unsupported") continue;
        const QString relative = file.value("path").toString();
        if (!itsl3::ZipArchive::isSafeEntryName(relative.toStdString())) {
            finishPack(false, "整合包包含不安全的文件路径：" + relative);
            return;
        }
        const auto downloads = file.value("downloads").toArray();
        QStringList urlList;
        for (const auto& u : downloads) if (!u.toString().isEmpty()) urlList << u.toString();
        if (urlList.isEmpty() && !file.value("url").toString().isEmpty()) urlList << file.value("url").toString();
        if (urlList.isEmpty()) continue;
        const QString sha1 = file.value("hashes").toObject().value("sha1").toString();
        const QString target = AppPaths::instanceDir(m_pack.packId) + "/" + relative;
        if (!sha1.isEmpty() && QFile::exists(target)) {
            QFile existing(target);
            if (existing.open(QIODevice::ReadOnly)) {
                const auto hash = QString::fromLatin1(QCryptographicHash::hash(existing.readAll(), QCryptographicHash::Sha1).toHex());
                existing.close();
                if (hash == sha1.toLower()) {
                    ++m_pack.downloadedFiles;
                    continue;
                }
            }
        }
        setContentStatus(QString("整合包「%1」：下载文件 %2/%3 · %4")
                             .arg(m_pack.displayName)
                             .arg(m_pack.fileIndex)
                             .arg(m_pack.files.size())
                             .arg(QFileInfo(relative).fileName()));
        downloadFileUrls(urlList, 0, target, sha1, [this](bool ok, const QString& error) {
            if (!m_pack.active) return;
            if (!ok) {
                finishPack(false, "整合包文件下载失败：" + error);
                return;
            }
            ++m_pack.downloadedFiles;
            downloadNextPackFile();
        });
        return;
    }
    if (m_pack.active) {
        const QString name = m_pack.displayName;
        const QString id = m_pack.packId;
        finishPack(true, "整合包「" + name + "」安装完成，实例：" + id);
    }
}

// 把 CurseForge manifest 的 {projectID, fileID} 列表解析为可下载条目（path/downloads/hashes）
void Backend::resolvePackManifestFiles() {
    if (!m_pack.active) return;
    QJsonArray manifestFiles = m_pack.files;
    QSet<qint64> fileIds;
    QSet<qint64> projectIds;
    for (const auto& value : manifestFiles) {
        const auto entry = value.toObject();
        fileIds.insert(static_cast<qint64>(entry.value("fileID").toDouble()));
        projectIds.insert(static_cast<qint64>(entry.value("projectID").toDouble()));
    }
    if (fileIds.isEmpty()) {
        m_pack.manifestResolved = true;
        createPackVersionAndFiles();
        return;
    }
    auto finish = [this, manifestFiles](const QMap<qint64, QJsonObject>& filesById, const QMap<qint64, int>& classById) {
        if (!m_pack.active) return;
        QJsonArray resolved;
        for (const auto& value : manifestFiles) {
            const auto entry = value.toObject();
            const qint64 fileId = static_cast<qint64>(entry.value("fileID").toDouble());
            const qint64 projectId = static_cast<qint64>(entry.value("projectID").toDouble());
            const auto file = filesById.value(fileId);
            if (file.isEmpty()) continue;
            QString folder = "mods";
            const int classId = classById.value(projectId, 6);
            if (classId == 6552) folder = "shaderpacks";
            else if (classId == 12) folder = "resourcepacks";
            QString filename = file.value("fileName").toString();
            if (filename.isEmpty()) filename = file.value("name").toString();
            QJsonObject item;
            item.insert("path", folder + "/" + sanitizeFileName(filename));
            QJsonArray urls;
            if (!file.value("downloadUrl").toString().isEmpty()) urls.append(file.value("downloadUrl").toString());
            for (const auto& url : itsl3::DownloadSource::curseforgeFileCandidates(
                     static_cast<int>(fileId), sanitizeFileName(filename).toStdString())) {
                urls.append(QString::fromStdString(url));
            }
            item.insert("downloads", urls);
            QJsonObject hashes;
            for (const auto& hash : file.value("hashes").toArray()) {
                const auto entryHash = hash.toObject();
                if (entryHash.value("algorithm").toInt() == 1) hashes.insert("sha1", entryHash.value("value").toString());
            }
            item.insert("hashes", hashes);
            resolved.append(item);
        }
        m_pack.files = resolved;
        m_pack.manifestResolved = true;
        createPackVersionAndFiles();
    };
    // 免 Key：cfwidget 按项目逐个解析（自动限速，避免触发滥用保护）
    const QList<qint64> projectList = projectIds.values();
    auto filesById = QSharedPointer<QMap<qint64, QJsonObject>>::create();
    auto typesById = QSharedPointer<QMap<qint64, int>>::create();
    auto step = QSharedPointer<std::function<void(int)>>::create();
    *step = [this, step, filesById, typesById, projectList, finish](int index) {
        if (!m_pack.active) return;
        if (index >= projectList.size()) {
            // cfwidget 项目对象里有 type 字段，映射为 classId 猜测值
            QMap<qint64, int> classById;
            for (auto it = typesById->constBegin(); it != typesById->constEnd(); ++it) classById.insert(it.key(), it.value());
            finish(*filesById, classById);
            return;
        }
        const qint64 projectId = projectList[index];
        setContentStatus(QString("整合包「%1」：解析内容 %2/%3…").arg(m_pack.displayName)
                             .arg(index + 1).arg(projectList.size()));
        cfWidgetRequest("mod", QString::number(projectId),
                        [this, step, filesById, typesById, projectId, index, finish]
                            (const QJsonDocument& document, const QString& error) {
            if (!m_pack.active) return;
            if (error.isEmpty() && document.isObject()) {
                const auto project = document.object();
                const QString projectType = project.value("type").toString().toLower();
                int classId = 6;
                if (projectType.contains("shader")) classId = 6552;
                else if (projectType.contains("texture") || projectType.contains("resource")) classId = 12;
                typesById->insert(projectId, classId);
                for (const auto& value : project.value("files").toArray()) {
                    const auto file = value.toObject();
                    (*filesById)[static_cast<qint64>(file.value("id").toDouble())] = file;
                }
            }
            // 单个项目失败不阻断（记录后继续）
            QTimer::singleShot(1200, this, [this, step, index]() { (*step)(index + 1); });
        });
    };
    (*step)(0);
}

namespace {

// 从已缓存的项目搜索结果里取项目图标 URL（无需额外请求接口）
QString cachedProjectIconUrl(const QVariantMap& resultsByKind, const QString& projectId) {
    for (auto it = resultsByKind.begin(); it != resultsByKind.end(); ++it) {
        for (const QVariant& item : it.value().toList()) {
            const QVariantMap map = item.toMap();
            if (map.value(QStringLiteral("id")).toString() == projectId
                || map.value(QStringLiteral("slug")).toString() == projectId) {
                const QString icon = map.value(QStringLiteral("icon")).toString();
                if (!icon.isEmpty()) return icon;
            }
        }
    }
    return QString();
}

} // namespace

void Backend::capturePackIcon(const QString& packRoot) {
    if (packRoot.isEmpty()) return;
    const QDir dir(packRoot);
    const QStringList patterns{QStringLiteral("icon.png"), QStringLiteral("icon.jpg"), QStringLiteral("icon.jpeg"),
                               QStringLiteral("logo.png"), QStringLiteral("modpack.png")};
    QString found;
    for (const QString& p : patterns) {
        const QString candidate = dir.filePath(p);
        if (QFileInfo::exists(candidate)) { found = candidate; break; }
    }
    if (found.isEmpty()) return;
    const QString cacheDir = AppPaths::dataRoot() + QStringLiteral("/cache/modpacks");
    QDir().mkpath(cacheDir);
    const QString cachePath = cacheDir + QLatin1Char('/') + m_pack.packId + QStringLiteral("-icon.png");
    QFile::remove(cachePath);
    QImage image(found);
    if (!image.isNull() && image.save(cachePath, "PNG")) {
        m_pack.iconCachePath = cachePath;
    }
}

void Backend::applyPackIcon(const QString& instanceId, const QString& iconCachePath, const QString& iconUrl) {
    if (instanceId.isEmpty()) return;
    const QString localDir = AppPaths::versionsDir() + QLatin1Char('/') + instanceId;
    if (!iconCachePath.isEmpty() && QFileInfo::exists(iconCachePath)) {
        instanceicon::applyPackIconFile(localDir, iconCachePath);
        QFile::remove(iconCachePath);
        m_repository.refreshInstalled();
        return;
    }
    if (iconUrl.isEmpty()) return;
    const QString tmpPath = AppPaths::dataRoot() + QStringLiteral("/cache/modpacks/icon-") + instanceId + QStringLiteral(".png");
    QDir().mkpath(QFileInfo(tmpPath).absolutePath());
    QNetworkRequest req(iconUrl);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("itsl3-launcher"));
    QNetworkReply* reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, tmpPath, localDir]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        const QByteArray data = reply->readAll();
        if (data.isEmpty()) return;
        QFile f(tmpPath);
        if (!f.open(QIODevice::WriteOnly)) return;
        f.write(data);
        f.close();
        if (instanceicon::applyPackIconFile(localDir, tmpPath)) {
            m_repository.refreshInstalled();
        }
        QFile::remove(tmpPath);
    });
}

QVariantList Backend::instanceIconOptions() const {
    return instanceicon::iconOptions();
}

bool Backend::setInstanceIcon(const QString& id, const QString& key, const QString& filePath) {
    return m_repository.setInstanceIcon(id, key, filePath);
}

void Backend::finishPack(bool success, const QString& message) {
    const QString extract = m_pack.extractDir;
    const QString archive = m_pack.mrpackPath;
    if (!extract.isEmpty()) QDir(extract).removeRecursively();
    if (!archive.isEmpty()) QFile::remove(archive);
    const QString packId = m_pack.packId;
    const QString iconCachePath = m_pack.iconCachePath;
    const QString iconUrl = m_pack.iconUrl;
    m_pack = PackTask();
    if (success && !packId.isEmpty()) applyPackIcon(packId, iconCachePath, iconUrl);
    if (success && !packId.isEmpty()) m_repository.refreshInstalled();
    finishContentTask(success, message);
}

// ---------------------------------------------------------------------------
// 自动更新与公告
// ---------------------------------------------------------------------------

namespace {

QString sanitizeVersionDir(const QString& version) {
    QString out = version.trimmed();
    out.replace(QRegularExpression("[^0-9A-Za-z._-]"), "_");
    if (out.isEmpty() || out == "." || out == "..") out = "latest";
    return out.left(48);
}

QString fileSha256(const QString& path, bool* ok) {
    if (ok) *ok = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        const QByteArray chunk = file.read(1024 * 1024);
        if (chunk.isEmpty() && file.error() != QFile::NoError) return {};
        hash.addData(chunk);
    }
    if (ok) *ok = true;
    return QString::fromLatin1(hash.result().toHex());
}

// 更新包发布者数字签名（Ed25519）：update.json 提供 base64 的 detached 签名，
// 客户端内置公钥验签。签名存在但无效时拒绝安装（防篡改 / 防冒充更新源）。
bool verifyUpdateSignature(const QString& filePath, const QString& signatureBase64, QString* error) {
    // 内置发布者公钥（itsl3 项目 Ed25519 公钥，私钥仅项目所有者持有）
    static const QByteArray kPublicKeyHex = QByteArrayLiteral(
        "b0b845445b126efdb6e13e6f1736dec7422096bc8f4dab764c3de89a076e9fdf");
    const QByteArray sig = QByteArray::fromBase64(signatureBase64.toLatin1());
    if (sig.size() != 64) {
        if (error) *error = "签名数据无效";
        return false;
    }
    QByteArray pk = QByteArray::fromHex(kPublicKeyHex);
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = "无法读取更新包";
        return false;
    }
    // TweetNaCl 验签在单块缓冲进行；更新包几十 MB 可接受
    const QByteArray content = file.readAll();
    file.close();
    const bool ok = itsl3::verifyEd25519(reinterpret_cast<const std::uint8_t*>(content.constData()),
                                         static_cast<std::size_t>(content.size()),
                                         reinterpret_cast<const std::uint8_t*>(sig.constData()),
                                         reinterpret_cast<const std::uint8_t*>(pk.constData()));
    if (!ok && error) *error = "签名与本机内置的发布者公钥不匹配";
    return ok;
}

} // namespace

QString Backend::appVersion() const {
    const QString version = QCoreApplication::applicationVersion();
    return version.isEmpty() ? QStringLiteral("0.0.0") : version;
}

QString Backend::portableOuterExePath() const {
    QString path = QString::fromUtf8(qgetenv("ITSL3_PORTABLE_EXE_PATH")).trimmed();
    if (path.isEmpty()) {
        QFile file(QCoreApplication::applicationDirPath() + QStringLiteral("/portable-launcher.path"));
        if (file.open(QIODevice::ReadOnly)) {
            QByteArray raw = file.readAll();
            if (raw.startsWith("\xEF\xBB\xBF")) raw.remove(0, 3);
            path = QString::fromUtf8(raw).trimmed();
        }
    }
    if (path.isEmpty() || !path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) return {};
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (clean.compare(QDir::cleanPath(QCoreApplication::applicationFilePath()), Qt::CaseInsensitive) == 0) return {};
    return clean;
}

bool Backend::isPortableExe() const {
    return !portableOuterExePath().isEmpty();
}

void Backend::installPortableExeUpdate() {
#if !defined(Q_OS_WIN)
    emit notice("自动安装仅支持 Windows，已为你打开发布页", false);
    openReleasePage();
#else
    const QString outerExe = portableOuterExePath();
    if (outerExe.isEmpty() || !QFileInfo::exists(m_updateDownloadedExePath)) {
        m_updateReady = false;
        m_updateStatus = "更新缓存不完整，请重新下载";
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }
    const QString targetDir = QFileInfo(outerExe).absolutePath();
    if (!AppPaths::isWritable(targetDir)) {
        m_updateStatus = "当前 EXE 所在目录不可写，无法自动替换，已打开发布页";
        emit notice(m_updateStatus, true);
        emit updateChanged();
        openReleasePage();
        return;
    }

    bool shaOk = false;
    const QString targetSha = fileSha256(m_updateDownloadedExePath, &shaOk);
    if (!shaOk) {
        emit notice("无法读取已下载的更新包，请重新下载", true);
        return;
    }

    const QString updatesDir = AppPaths::updatesDir();
    QDir().mkpath(updatesDir);
    const QString scriptPath = updatesDir + "/apply_portable_update.ps1";
    static const char kApplyScript[] =
        "$ErrorActionPreference = 'SilentlyContinue'\n"
        "$pidToWait = [int]$env:ITSL3_UPDATE_PID\n"
        "$deadline = (Get-Date).AddSeconds(60)\n"
        "while ((Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) -and ((Get-Date) -lt $deadline)) {\n"
        "    Start-Sleep -Milliseconds 250\n"
        "}\n"
        "if (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) { exit 1 }\n"
        "Start-Sleep -Milliseconds 400\n"
        "$src = $env:ITSL3_UPDATE_EXE_SRC\n"
        "$dst = $env:ITSL3_UPDATE_EXE_DST\n"
        "$expected = $env:ITSL3_UPDATE_EXE_SHA.ToLower()\n"
        "$ok = $false\n"
        "for ($i = 0; $i -lt 6 -and -not $ok; $i++) {\n"
        "    Copy-Item -LiteralPath $src -Destination $dst -Force\n"
        "    if (Test-Path -LiteralPath $dst) {\n"
        "        $h = (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash.ToLower()\n"
        "        if ($h -eq $expected) { $ok = $true }\n"
        "    }\n"
        "    if (-not $ok) { Start-Sleep -Milliseconds 800 }\n"
        "}\n"
        "if ($ok) {\n"
        "    Start-Process -FilePath $dst -WorkingDirectory (Split-Path -Parent $dst)\n"
        "    Remove-Item -LiteralPath $src -Force -ErrorAction SilentlyContinue\n"
        "}\n";
    QSaveFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly) || scriptFile.write(kApplyScript) < 0 || !scriptFile.commit()) {
        m_updateStatus = "无法写入更新脚本";
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }

    QProcess helper;
    helper.setProgram("powershell.exe");
    helper.setArguments({"-NoProfile", "-ExecutionPolicy", "Bypass", "-WindowStyle", "Hidden",
                         "-File", QDir::toNativeSeparators(scriptPath)});
    helper.setWorkingDirectory(updatesDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("ITSL3_UPDATE_PID", QString::number(QCoreApplication::applicationPid()));
    env.insert("ITSL3_UPDATE_EXE_SRC", QDir::toNativeSeparators(m_updateDownloadedExePath));
    env.insert("ITSL3_UPDATE_EXE_DST", QDir::toNativeSeparators(outerExe));
    env.insert("ITSL3_UPDATE_EXE_SHA", targetSha);
    helper.setProcessEnvironment(env);
    if (!helper.startDetached()) {
        m_updateStatus = "无法启动更新程序：" + helper.errorString();
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("update/lastAppliedVersion", m_updateInfo.value("version"));
    m_updateStatus = "正在退出并替换 EXE…";
    emit updateChanged();
    emit notice("启动器即将退出，新版 EXE 将自动启动", false);
    QTimer::singleShot(400, this, []() { QCoreApplication::quit(); });
#endif
}

bool Backend::installSupported() const {
#if defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

QStringList Backend::feedUrls(const QString& file) const {
    const QString rawBases = qEnvironmentVariable("ITSL3_FEED_BASE").trimmed();
    if (!rawBases.isEmpty()) {
        QStringList out;
        for (QString base : rawBases.split(',', Qt::SkipEmptyParts)) {
            base = base.trimmed();
            while (base.endsWith('/')) base.chop(1);
            if (!base.isEmpty()) out.append(base + "/" + file);
        }
        if (!out.isEmpty()) return out;
    }
    return {QStringLiteral("https://github.com/8555uuy/itsl3/releases/latest/download/") + file,
            QStringLiteral("https://raw.githubusercontent.com/8555uuy/itsl3/main/") + file,
            QStringLiteral("https://cdn.jsdelivr.net/gh/8555uuy/itsl3@main/") + file};
}

bool Backend::feedAllowsInsecure() const {
    return qEnvironmentVariable("ITSL3_FEED_BASE").trimmed().startsWith("http://", Qt::CaseInsensitive);
}

void Backend::fetchFeedUrl(const QStringList& urls, int index, const QString& firstError,
                           std::function<void(bool, const QByteArray&, const QString&)> done) {
    if (index >= urls.size()) {
        done(false, {}, firstError.isEmpty() ? QStringLiteral("网络不可用") : firstError);
        return;
    }
    QNetworkRequest request{QUrl(urls[index])};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index, firstError, done]() {
        const QByteArray data = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (error == QNetworkReply::NoError && !data.isEmpty()) {
            done(true, data, {});
            return;
        }
        const QString message = error == QNetworkReply::NoError ? QStringLiteral("返回内容为空") : errorText;
        fetchFeedUrl(urls, index + 1, firstError.isEmpty() ? message : firstError, done);
    });
}

void Backend::fetchAllFeeds(const QStringList& urls,
                            std::function<void(const QList<QByteArray>&, const QString&)> done) {
    if (urls.isEmpty()) {
        done({}, QStringLiteral("无可用更新源"));
        return;
    }
    auto results = std::make_shared<QList<QByteArray>>();
    auto remaining = std::make_shared<int>(urls.size());
    auto lastError = std::make_shared<QString>();
    for (const QString& url : urls) {
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
        request.setTransferTimeout(12000);
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
        auto* reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, this, [reply, results, remaining, lastError, done]() {
            const QByteArray data = reply->readAll();
            if (reply->error() == QNetworkReply::NoError && !data.isEmpty()) {
                results->append(data);
            } else {
                *lastError = reply->error() == QNetworkReply::NoError ? QStringLiteral("返回内容为空") : reply->errorString();
            }
            reply->deleteLater();
            --(*remaining);
            if (*remaining == 0) done(*results, *lastError);
        });
    }
}

void Backend::checkForUpdates(bool manual) {
    if (m_updateDownloading) {
        if (manual) emit updateDialogRequested();
        return;
    }
    if (m_updateReady) {
        if (manual) {
            m_updateStatus = "更新已下载，重启即可安装 v" + m_updateInfo.value("version").toString();
            emit updateChanged();
            emit updateDialogRequested();
        }
        return;
    }
    if (m_updateBusy) {
        if (manual) emit notice("正在检查更新，请稍候…", false);
        return;
    }
    if (!manual && !setting("update/autoCheck", true).toBool()) return;

    const int generation = ++m_updateGeneration;
    m_updateBusy = true;
    m_updateStatus = "正在检查更新…";
    emit updateChanged();
    fetchAllFeeds(feedUrls("update.json"),
                  [this, generation, manual](const QList<QByteArray>& payloads, const QString& fetchError) {
        if (generation != m_updateGeneration) return;
        m_updateBusy = false;

        auto fail = [this, manual](const QString& message) {
            m_updateStatus = "检查更新失败：" + message;
            emit updateChanged();
            if (manual) emit notice(m_updateStatus, true);
        };
        QVariantList candidates;
        QString lastParseError = fetchError;
        for (const QByteArray& data : payloads) {
            QVariantMap parsed;
            QString parseError;
            if (UpdateFeed::parseUpdateManifest(data, feedAllowsInsecure(), &parsed, &parseError)) {
                candidates.append(parsed);
            } else {
                lastParseError = parseError;
            }
        }
        if (candidates.isEmpty()) {
            fail(lastParseError.isEmpty() ? QStringLiteral("网络不可用") : lastParseError);
            return;
        }
        // 多源择优：取所有可用源里版本最高的一份，任一镜像缓存旧版不会掩盖真实新版本
        QVariantMap manifest = UpdateFeed::pickBestManifest(candidates);

        const QString current = appVersion();
        const QString latest = manifest.value("version").toString();
        // 用忽略预发布后缀的比较：应用版本是 0.2.3-beta 而 feed 是 0.2.3 时视为同版本，
        // 否则 beta 用户会永远收到同版本号的"更新"提示并陷入重复下载
        const bool available = itsl3::AppVersion::isNewerIgnoringPre(latest.toStdString(), current.toStdString());
        const bool skipped = setting("update/skipVersion", QString()).toString() == latest;
        manifest.insert("currentVersion", current);
        manifest.insert("available", available);
        manifest.insert("skipped", skipped);
        manifest.insert("ready", false);
        const QVariantMap pkg = UpdateFeed::selectPackage(manifest, isPortableExe(), feedAllowsInsecure());
        manifest.insert("packageKind", pkg.value("kind"));
        manifest.insert("packageSize", pkg.value("size"));
        manifest.insert("manualOnly", !pkg.value("ok").toBool());
        m_updateInfo = manifest;

        if (!available) {
            m_updateStatus = "当前已是最新版本（v" + current + "）";
            emit updateChanged();
            if (manual) emit notice(m_updateStatus, false);
            return;
        }

        m_updateStatus = "发现新版本 v" + latest;
        emit updateChanged();
        // 不做后台自动下载：发现新版本只弹窗，由用户选择「更新」或「不更新」。
        const bool shouldPrompt = manual
                                  || (!skipped && manifest.value("mandatory", false).toBool())
                                  || (!skipped && m_promptedUpdateVersion != latest);
        if (shouldPrompt) {
            m_promptedUpdateVersion = latest;
            emit updateDialogRequested();
        }
    });
}

void Backend::downloadUpdate() {
    if (m_updateDownloading || !updateAvailable()) return;
    if (m_updateReady) {
        emit updateDialogRequested();
        return;
    }
    const QVariantMap pkg = UpdateFeed::selectPackage(m_updateInfo, isPortableExe(), feedAllowsInsecure());
    if (!pkg.value("ok").toBool()) {
        emit notice("该版本缺少更新所需的 HTTPS 下载地址或 SHA-256 校验值，请前往发布页手动下载", true);
        openReleasePage();
        return;
    }
    const bool exePackage = pkg.value("kind").toString() == QLatin1String("exe");
    const QString packageUrl = pkg.value("url").toString();
    const QString expectedSha = pkg.value("sha256").toString().toLower();
    const qint64 expectedSize = pkg.value("size").toLongLong();
    const QString signature = pkg.value("signature").toString().trimmed();

    const QString version = m_updateInfo.value("version").toString();
    const QString safeVersion = sanitizeVersionDir(version);
    const QString updatesDir = AppPaths::updatesDir();
    if (!QDir().mkpath(updatesDir)) {
        m_updateStatus = fileErrorText("无法创建更新目录", updatesDir, QString());
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }
    const QString zipPath = exePackage
        ? updatesDir + "/itsl3-" + safeVersion + "-portable.exe"
        : updatesDir + "/itsl3-" + safeVersion + "-win64.zip";
    const QString partPath = zipPath + ".part";
    QFile::remove(partPath);
    auto* file = new QFile(partPath);
    if (!file->open(QIODevice::WriteOnly)) {
        const QString detail = file->errorString();
        delete file;
        m_updateStatus = fileErrorText("无法写入更新文件", partPath, detail);
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }

    m_updateZipPath = zipPath;
    m_updateFile = file;
    m_updateDownloading = true;
    m_updateCancelRequested = false;
    m_updateProgress = 0;
    m_updateStatus = "正在下载更新 v" + version + "…";
    emit updateChanged();

    QNetworkRequest request{QUrl(packageUrl)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(300000);
    auto* reply = m_network.get(request);
    m_updateReply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (m_updateFile) m_updateFile->write(reply->readAll());
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (!m_updateDownloading) return;
        const int progress = total > 0
                                 ? static_cast<int>(qBound<qint64>(qint64(0), received * 100 / total, qint64(99)))
                                 : 0;
        if (progress != m_updateProgress) {
            m_updateProgress = progress;
            emit updateChanged();
        }
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, partPath, zipPath, safeVersion, version, exePackage, expectedSha, expectedSize, signature]() {
        const QByteArray rest = reply->readAll();
        if (m_updateFile && !rest.isEmpty()) m_updateFile->write(rest);
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (m_updateReply == reply) m_updateReply = nullptr;
        if (m_updateFile) {
            m_updateFile->close();
            delete m_updateFile;
            m_updateFile = nullptr;
        }
        m_updateDownloading = false;

        if (m_updateCancelRequested) {
            m_updateCancelRequested = false;
            QFile::remove(partPath);
            m_updateProgress = 0;
            m_updateStatus = "已取消下载更新";
            emit updateChanged();
            return;
        }
        if (error != QNetworkReply::NoError) {
            QFile::remove(partPath);
            m_updateProgress = 0;
            m_updateStatus = "更新下载失败：" + errorText;
            emit notice(m_updateStatus, true);
            emit updateChanged();
            return;
        }

        const QFileInfo info(partPath);
        if (expectedSize > 0 && info.size() != expectedSize) {
            QFile::remove(partPath);
            m_updateProgress = 0;
            m_updateStatus = QString("更新包大小不符（应为 %1 字节，实际 %2 字节）").arg(expectedSize).arg(info.size());
            emit notice(m_updateStatus, true);
            emit updateChanged();
            return;
        }
        bool hashOk = false;
        const QString actualSha = fileSha256(partPath, &hashOk);
        if (!hashOk || actualSha != expectedSha) {
            QFile::remove(partPath);
            m_updateProgress = 0;
            m_updateStatus = "更新包校验失败（SHA-256 不匹配），已删除下载文件";
            emit notice(m_updateStatus, true);
            emit updateChanged();
            return;
        }
        if (!signature.isEmpty()) {
            QString sigError;
            if (!verifyUpdateSignature(partPath, signature, &sigError)) {
                QFile::remove(partPath);
                m_updateProgress = 0;
                m_updateStatus = "更新包签名校验失败，为安全起见已拒绝安装（" + sigError + "）";
                emit notice(m_updateStatus, true);
                emit updateChanged();
                return;
            }
        }
        QFile::remove(zipPath);
        if (!QFile::rename(partPath, zipPath)) {
            QFile::remove(partPath);
            m_updateProgress = 0;
            m_updateStatus = "无法保存更新包：" + zipPath;
            emit notice(m_updateStatus, true);
            emit updateChanged();
            return;
        }

        if (exePackage) {
            QDir(AppPaths::updatesDir() + "/" + safeVersion).removeRecursively();
            m_updateStagingRoot.clear();
            m_updateDownloadedExePath = zipPath;
            m_updateReady = true;
            m_updateProgress = 100;
            m_updateStatus = "更新已下载，点击「重启并安装」完成 v" + version;
            m_updateInfo.insert("ready", true);
            emit updateChanged();
            emit notice("更新 v" + version + " 下载完成，重启后自动生效", false);
            return;
        }

        m_updateStatus = "正在解压更新包…";
        emit updateChanged();
        QString extractError;
        if (!extractUpdatePackage(zipPath, safeVersion, &extractError)) {
            QFile::remove(zipPath);
            m_updateProgress = 0;
            m_updateStatus = "解压更新包失败：" + extractError;
            emit notice(m_updateStatus, true);
            emit updateChanged();
            return;
        }
        QFile::remove(zipPath);
        m_updateReady = true;
        m_updateProgress = 100;
        m_updateStatus = "更新已下载，重启即可安装 v" + version;
        m_updateInfo.insert("ready", true);
        m_updateInfo.insert("stagingRoot", m_updateStagingRoot);
        emit updateChanged();
        emit notice("更新 v" + version + " 下载完成，重启即可安装", false);
    });
}

void Backend::cancelUpdateDownload() {
    if (!m_updateDownloading) return;
    m_updateCancelRequested = true;
    if (auto* reply = static_cast<QNetworkReply*>(m_updateReply)) reply->abort();
}

bool Backend::extractUpdatePackage(const QString& zipPath, const QString& version, QString* error) {
    const QString root = AppPaths::updatesDir() + "/" + version;
    QDir(root).removeRecursively();
    const QString extractDir = root + "/extract";
    if (!QDir().mkpath(extractDir)) {
        if (error) *error = "无法创建解压目录：" + extractDir;
        return false;
    }
    std::string zipError;
    const int count = itsl3::ZipArchive::extractAll(zipPath.toStdString(), extractDir.toStdString(), &zipError);
    if (count <= 0) {
        if (error) *error = QString::fromStdString(zipError).isEmpty() ? QStringLiteral("压缩包为空或无法解压")
                                                                        : QString::fromStdString(zipError);
        QDir(root).removeRecursively();
        return false;
    }
    QString exePath;
    QDirIterator it(extractDir, {"itsl3.exe"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString candidate = it.next();
        const QString relative = QDir(extractDir).relativeFilePath(candidate);
        if (relative.count('/') <= 1) {
            exePath = candidate;
            break;
        }
    }
    if (exePath.isEmpty()) {
        if (error) *error = "更新包中未找到 itsl3.exe";
        QDir(root).removeRecursively();
        return false;
    }
    const QString stagingRoot = QFileInfo(exePath).absolutePath();
    if (!QFileInfo(stagingRoot + "/Qt6Core.dll").isFile()) {
        if (error) *error = "更新包不完整（缺少 Qt6Core.dll）";
        QDir(root).removeRecursively();
        return false;
    }
    m_updateStagingRoot = stagingRoot;
    return true;
}

void Backend::installUpdate() {
    if (!m_updateReady || (m_updateStagingRoot.isEmpty() && m_updateDownloadedExePath.isEmpty())) {
        emit notice("尚未下载可安装的更新", true);
        return;
    }
#if !defined(Q_OS_WIN)
    emit notice("自动安装仅支持 Windows，已为你打开发布页", false);
    openReleasePage();
    return;
#else
    if (!m_updateDownloadedExePath.isEmpty()) {
        installPortableExeUpdate();
        return;
    }
    const QString appDir = QDir::cleanPath(QCoreApplication::applicationDirPath());
    if (!QFileInfo(m_updateStagingRoot + "/itsl3.exe").isFile() ||
        !QFileInfo(m_updateStagingRoot + "/Qt6Core.dll").isFile()) {
        m_updateReady = false;
        m_updateStatus = "更新缓存不完整，请重新下载";
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }
    if (!AppPaths::isWritable(appDir)) {
        m_updateStatus = "当前程序目录不可写，无法自动替换，已打开发布页";
        emit notice(m_updateStatus, true);
        emit updateChanged();
        openReleasePage();
        return;
    }

    const QString updatesDir = AppPaths::updatesDir();
    QDir().mkpath(updatesDir);
    const QString scriptPath = updatesDir + "/apply_update.ps1";
    static const char kApplyScript[] =
        "$ErrorActionPreference = 'SilentlyContinue'\n"
        "$pidToWait = [int]$env:ITSL3_UPDATE_PID\n"
        "$deadline = (Get-Date).AddSeconds(60)\n"
        "while ((Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) -and ((Get-Date) -lt $deadline)) {\n"
        "    Start-Sleep -Milliseconds 250\n"
        "}\n"
        "if (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) { exit 1 }\n"
        "Start-Sleep -Milliseconds 400\n"
        "$src = $env:ITSL3_UPDATE_SRC\n"
        "$dst = $env:ITSL3_UPDATE_DST\n"
        "$ok = $false\n"
        "for ($i = 0; $i -lt 6 -and -not $ok; $i++) {\n"
        "    & robocopy $src $dst /E /IS /IT /NFL /NDL /NJH /NJS /NP | Out-Null\n"
        "    if ($LASTEXITCODE -le 7) { $ok = $true } else { Start-Sleep -Milliseconds 800 }\n"
        "}\n"
        "if ($ok) {\n"
        "    Start-Process -FilePath (Join-Path $dst 'itsl3.exe') -WorkingDirectory $dst\n"
        "    Remove-Item -LiteralPath $src -Recurse -Force -ErrorAction SilentlyContinue\n"
        "}\n";
    QSaveFile scriptFile(scriptPath);
    if (!scriptFile.open(QIODevice::WriteOnly) || scriptFile.write(kApplyScript) < 0 || !scriptFile.commit()) {
        m_updateStatus = fileErrorText("无法写入更新脚本", scriptPath, QString());
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }

    QProcess helper;
    helper.setProgram("powershell.exe");
    helper.setArguments({"-NoProfile", "-ExecutionPolicy", "Bypass", "-WindowStyle", "Hidden",
                         "-File", QDir::toNativeSeparators(scriptPath)});
    helper.setWorkingDirectory(updatesDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("ITSL3_UPDATE_PID", QString::number(QCoreApplication::applicationPid()));
    env.insert("ITSL3_UPDATE_SRC", QDir::toNativeSeparators(m_updateStagingRoot));
    env.insert("ITSL3_UPDATE_DST", QDir::toNativeSeparators(appDir));
    helper.setProcessEnvironment(env);
    qint64 helperPid = 0;
    if (!helper.startDetached(&helperPid)) {
        m_updateStatus = "无法启动更新程序：" + helper.errorString();
        emit notice(m_updateStatus, true);
        emit updateChanged();
        return;
    }
    QSettings(AppPaths::settingsFile(), QSettings::IniFormat).setValue("update/lastAppliedVersion", m_updateInfo.value("version"));
    m_updateStatus = "正在退出并安装更新…";
    emit updateChanged();
    emit notice("启动器即将退出，更新完成后会自动重新打开", false);
    QTimer::singleShot(400, this, []() { QCoreApplication::quit(); });
#endif
}

void Backend::dismissUpdate() {
    const QString version = m_updateInfo.value("version").toString();
    if (version.isEmpty()) return;
    setSetting("update/skipVersion", version);
    m_updateInfo.insert("skipped", true);
    m_updateStatus = "已选择不更新 v" + version + "（发布下一版本时会再次提醒）";
    emit updateChanged();
}

void Backend::openReleasePage() {
    QString page = m_updateInfo.value("pageUrl").toString();
    if (page.isEmpty()) {
        QString repo = setting("feedback/repository", "https://github.com/8555uuy/itsl3").toString().trimmed();
        while (repo.endsWith('/')) repo.chop(1);
        page = repo + "/releases";
    }
    if (page.isEmpty()) page = kRepoReleasesUrl;
    openUrl(page);
}

void Backend::showUpdateDialog() {
    emit updateDialogRequested();
}

QStringList Backend::settingIdList(const QString& key) const {
    const QString raw = setting(key, QString()).toString();
    QStringList ids;
    for (const QString& part : raw.split(',', Qt::SkipEmptyParts)) {
        const QString id = part.trimmed();
        if (!id.isEmpty() && !ids.contains(id)) ids << id;
    }
    return ids;
}

void Backend::saveSettingIdList(const QString& key, const QStringList& ids) {
    setSetting(key, ids.join(','));
}

bool Backend::hasUnreadAnnouncements() const {
    if (m_announcements.isEmpty()) return false;
    const QStringList seen = settingIdList("announcement/seen");
    for (const auto& value : m_announcements) {
        const QString id = value.toMap().value("id").toString();
        if (!seen.contains(id)) return true;
    }
    return false;
}

void Backend::checkAnnouncements(bool manual, bool openAfter) {
    if (m_announcementsBusy) {
        if (openAfter) emit announcementDialogRequested();
        return;
    }
    const int generation = ++m_announcementsGeneration;
    m_announcementsBusy = true;
    m_announcementsStatus = "正在获取公告…";
    emit announcementsChanged();
    fetchFeedUrl(feedUrls("announcements.json"), 0, {},
                 [this, generation, manual, openAfter](bool ok, const QByteArray& data, const QString& error) {
        if (generation != m_announcementsGeneration) return;
        m_announcementsBusy = false;
        auto fail = [this, manual, openAfter](const QString& message) {
            m_announcementsStatus = "获取公告失败：" + message;
            emit announcementsChanged();
            if (manual) emit notice(m_announcementsStatus, true);
            if (openAfter) emit announcementDialogRequested();
        };
        if (!ok) {
            fail(error);
            return;
        }
        QString parseError;
        const QVariantList parsed = UpdateFeed::parseAnnouncements(data, appVersion(), &parseError);
        if (!parseError.isEmpty()) {
            fail(parseError);
            return;
        }
        const QStringList hidden = settingIdList("announcement/hidden");
        QVariantList visible;
        for (const auto& value : parsed) {
            const auto item = value.toMap();
            if (!hidden.contains(item.value("id").toString())) visible << item;
        }
        m_announcements = visible;
        m_announcementsStatus = visible.isEmpty() ? QStringLiteral("暂无公告")
                                                  : QStringLiteral("共 %1 条公告").arg(visible.size());
        emit announcementsChanged();
        if (openAfter) emit announcementDialogRequested();
    });
}

void Backend::showAnnouncements() {
    emit announcementDialogRequested();
    if (m_announcements.isEmpty() && !m_announcementsBusy) checkAnnouncements(true, false);
}

void Backend::markAnnouncementsSeen() {
    QStringList seen = settingIdList("announcement/seen");
    bool changed = false;
    for (const auto& value : m_announcements) {
        const QString id = value.toMap().value("id").toString();
        if (!id.isEmpty() && !seen.contains(id)) {
            seen << id;
            changed = true;
        }
    }
    if (changed) saveSettingIdList("announcement/seen", seen);
    emit announcementsChanged();
}

void Backend::hideAnnouncement(const QString& id) {
    if (id.isEmpty()) return;
    QStringList hidden = settingIdList("announcement/hidden");
    if (!hidden.contains(id)) {
        hidden << id;
        saveSettingIdList("announcement/hidden", hidden);
    }
    QStringList seen = settingIdList("announcement/seen");
    if (!seen.contains(id)) {
        seen << id;
        saveSettingIdList("announcement/seen", seen);
    }
    QVariantList remaining;
    for (const auto& value : m_announcements) {
        if (value.toMap().value("id").toString() != id) remaining << value;
    }
    m_announcements = remaining;
    m_announcementsStatus = remaining.isEmpty() ? QStringLiteral("暂无公告")
                                                : QStringLiteral("共 %1 条公告").arg(remaining.size());
    emit announcementsChanged();
}

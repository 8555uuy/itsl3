#include "PluginManager.h"
#include "PluginSecrets.h"
#include "PluginMarketplace.h"
#include "PluginCommands.h"
#include "launch/LaunchHookRegistry.h"

#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QThread>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>
#include <memory>

namespace {

QVariant readIniSetting(const QString& filePath, const QString& key, const QVariant& fallback) {
    if (filePath.isEmpty()) return QSettings().value(key, fallback);
    return QSettings(filePath, QSettings::IniFormat).value(key, fallback);
}

void writeIniSetting(const QString& filePath, const QString& key, const QVariant& value) {
    if (filePath.isEmpty()) { QSettings().setValue(key, value); return; }
    QSettings s(filePath, QSettings::IniFormat);
    s.setValue(key, value);
    s.sync();
}

struct InternalFsGuard {
    int& counter;
    qint64& suppressUntilMs;
    InternalFsGuard(int& c, qint64& s) : counter(c), suppressUntilMs(s) { ++counter; }
    ~InternalFsGuard() {
        // inotify 事件异步投递：守卫析构后仍可能收到本次内部文件操作的迟到通知，冷却 1.2s 防止误触发热重载
        suppressUntilMs = QDateTime::currentMSecsSinceEpoch() + 1200;
        --counter;
    }
};

const char* kOfficialPublicKeyHex = "b0b845445b126efdb6e13e6f1736dec7422096bc8f4dab764c3de89a076e9fdf";
const qint64 kMaxDownloadBytes = 128LL * 1024 * 1024;

QString localPathFromInput(const QString& input) {
    const QString trimmed = input.trimmed();
    if (trimmed.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive))
        return QUrl(trimmed).toLocalFile();
    return trimmed;
}

QString fileSha256(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    while (!file.atEnd()) hasher.addData(file.read(1024 * 1024));
    return QString::fromLatin1(hasher.result().toHex());
}

bool verifyDetachedSignature(const QString& filePath, const QString& signatureBase64,
                             const QString& publicKeyHex = QString()) {
    const QByteArray sig = QByteArray::fromBase64(signatureBase64.toLatin1());
    const QByteArray pub = QByteArray::fromHex((publicKeyHex.isEmpty() ? QString::fromLatin1(kOfficialPublicKeyHex) : publicKeyHex).toLatin1());
    if (sig.size() != 64 || pub.size() != 32) return false;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const QByteArray content = file.readAll();
    file.close();
    return itsl3::verifyEd25519(reinterpret_cast<const std::uint8_t*>(content.constData()),
                                static_cast<std::size_t>(content.size()),
                                reinterpret_cast<const std::uint8_t*>(sig.constData()),
                                reinterpret_cast<const std::uint8_t*>(pub.constData()));
}

QStringList variantListToStrings(const QVariantList& list) {
    QStringList out;
    for (const QVariant& v : list) out.append(v.toString());
    return out;
}

} // namespace

PluginManager::PluginManager(const QString& rootDir, const PluginHostServices& services, QObject* parent)
    : QObject(parent), m_rootDir(QDir::cleanPath(QDir(rootDir).absolutePath())), m_services(services),
      m_eventHub(new PluginEventHub(this)), m_serviceHub(new PluginServiceHub(this)),
      m_uiHub(new PluginUiHub(this)),
      m_aiHub(new PluginAiHub(m_services, m_services.settingsFilePath, this)),
      m_marketplace(new PluginMarketplace(m_rootDir, m_services.appVersion,
                                          [this]() { return m_plugins; }, this)) {
    m_commandHub = new PluginCommandHub(this);
    QDir().mkpath(m_rootDir);
    QDir().mkpath(m_rootDir + QStringLiteral("/storage"));
    QDir().mkpath(m_rootDir + QStringLiteral("/packages"));
    QDir().mkpath(m_rootDir + QStringLiteral("/data"));
    connect(this, &PluginManager::pluginConfigChanged, this,
            [this](const QString& id, const QString& key, const QVariant& value) {
                if (PluginRuntime* rt = m_jsRuntimes.value(id, nullptr)) rt->notifyConfigChanged(key, value);
            });
    connect(m_uiHub, &PluginUiHub::navPagesChanged, this, &PluginManager::pagePluginsChanged);
    connect(m_uiHub, &PluginUiHub::pageOverridesChanged, this, &PluginManager::pagePluginsChanged);
    connect(m_marketplace, &PluginMarketplace::downloadRequested, this, &PluginManager::startOfficialDownload);
    connect(m_marketplace, &PluginMarketplace::noticeRequested, this, &PluginManager::noticeRequested);
    connect(m_marketplace, &PluginMarketplace::officialEntriesChanged, this,
            [this]() { syncOfficialRegistryFromMarket(); });
    syncOfficialRegistryFromMarket();
    connect(this, &PluginManager::installFlowFinished, this, [this](bool) {
        if (m_marketplace) m_marketplace->notifyInstallFlowFinished(true);
    });
    m_developerMode = readIniSetting(m_services.settingsFilePath, QStringLiteral("plugins/developerMode"), false).toBool();
    m_autoReload = readIniSetting(m_services.settingsFilePath, QStringLiteral("plugins/autoReload"), true).toBool();

    m_fsWatcher = new QFileSystemWatcher(this);
    m_reloadTimer = new QTimer(this);
    m_reloadTimer->setSingleShot(true);
    m_reloadTimer->setInterval(450);
    connect(m_fsWatcher, &QFileSystemWatcher::directoryChanged, this, &PluginManager::handleWatchedDirChanged);
    connect(m_fsWatcher, &QFileSystemWatcher::fileChanged, this, &PluginManager::handleWatchedFileChanged);
    connect(m_reloadTimer, &QTimer::timeout, this, &PluginManager::flushAutoReloads);

    loadState();
    rescan();
}

QObject* PluginManager::marketplace() const { return m_marketplace; }
QObject* PluginManager::commandHub() const { return m_commandHub; }


void PluginManager::setDeveloperMode(bool enabled) {
    if (m_developerMode == enabled) return;
    m_developerMode = enabled;
    writeIniSetting(m_services.settingsFilePath, QStringLiteral("plugins/developerMode"), enabled);
    emit developerModeChanged();
    // 立即以新生效权限重启纯 JS 后台插件
    const QList<QString> ids = m_jsRuntimes.keys();
    for (const QString& id : ids) stopJsRuntime(id);
    rescan();
    emit noticeRequested(enabled
        ? QStringLiteral("已开启「开发者完全信任模式」：已启用插件获得全部插件能力，请只安装可信插件")
        : QStringLiteral("已关闭「开发者完全信任模式」，恢复按勾选权限运行"), !enabled);
}

void PluginManager::setAutoReload(bool enabled) {
    if (m_autoReload == enabled) return;
    m_autoReload = enabled;
    writeIniSetting(m_services.settingsFilePath, QStringLiteral("plugins/autoReload"), enabled);
    if (!enabled) {
        if (m_reloadTimer) m_reloadTimer->stop();
        m_pendingReloadIds.clear();
        m_rootRescanPending = false;
        if (m_fsWatcher) {
        m_fsWatcher->removePaths(m_fsWatcher->directories());
        m_fsWatcher->removePaths(m_fsWatcher->files());
    }
    } else {
        refreshWatches();
    }
    emit autoReloadChanged();
}

void PluginManager::refreshWatches() {
    if (!m_fsWatcher || !m_autoReload) return;
    const QDir root(m_rootDir);
    QSet<QString> desiredDirs;
    QSet<QString> desiredFiles;
    desiredDirs.insert(root.absolutePath());

    const QStringList pluginDirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& name : pluginDirs) {
        if (name.startsWith(QLatin1Char('.')) || name == QLatin1String("storage")
            || name == QLatin1String("packages") || name == QLatin1String("data")) continue;
        if (!itsl3::PluginPackage::isValidPluginId(name)) continue;
        const QString base = root.absoluteFilePath(name);
        desiredDirs.insert(base);
        QStringList frontier{base};
        int dirBudget = 200;
        int fileBudget = 2000;
        for (int depth = 0; depth < 3 && !frontier.isEmpty(); ++depth) {
            QStringList next;
            for (const QString& dir : frontier) {
                const QDir d(dir);
                const QStringList files = d.entryList(QDir::Files | QDir::NoSymLinks, QDir::Name);
                for (const QString& fname : files) {
                    if (fname.startsWith(QLatin1Char('.')) || fname.endsWith(QLatin1String(".tmp"))
                        || fname.endsWith(QLatin1String(".swp")) || fname.endsWith(QLatin1Char('~'))) continue;
                    desiredFiles.insert(d.absoluteFilePath(fname));
                    if (--fileBudget <= 0) break;
                }
                const QStringList subs = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
                for (const QString& sub : subs) {
                    if (sub.startsWith(QLatin1Char('.')) || sub == QLatin1String("node_modules")
                        || sub == QLatin1String("__pycache__")) continue;
                    const QString full = QDir(dir).absoluteFilePath(sub);
                    if (desiredDirs.contains(full)) continue;
                    desiredDirs.insert(full);
                    next.append(full);
                    if (--dirBudget <= 0) break;
                }
                if (dirBudget <= 0 || fileBudget <= 0) break;
            }
            frontier = next;
            if (dirBudget <= 0 || fileBudget <= 0) break;
        }
    }

    const QStringList curDirs = m_fsWatcher->directories();
    QStringList rmDirs;
    for (const QString& p : curDirs) if (!desiredDirs.contains(p)) rmDirs.append(p);
    if (!rmDirs.isEmpty()) m_fsWatcher->removePaths(rmDirs);
    QStringList addDirs;
    for (const QString& p : desiredDirs) if (!curDirs.contains(p)) addDirs.append(p);
    if (!addDirs.isEmpty()) m_fsWatcher->addPaths(addDirs);

    const QStringList curFiles = m_fsWatcher->files();
    QStringList rmFiles;
    for (const QString& p : curFiles) if (!desiredFiles.contains(p)) rmFiles.append(p);
    if (!rmFiles.isEmpty()) m_fsWatcher->removePaths(rmFiles);
    QStringList addFiles;
    for (const QString& p : desiredFiles) if (!curFiles.contains(p) && QFileInfo::exists(p)) addFiles.append(p);
    if (!addFiles.isEmpty()) m_fsWatcher->addPaths(addFiles);
}

void PluginManager::handleWatchedDirChanged(const QString& path) {
    schedulePluginReloadForPath(path, true);
}

void PluginManager::handleWatchedFileChanged(const QString& path) {
    schedulePluginReloadForPath(path, false);
}

void PluginManager::schedulePluginReloadForPath(const QString& path, bool fromRootDir) {
    if (!m_autoReload || m_internalFsChanges > 0) return;
    if (QDateTime::currentMSecsSinceEpoch() < m_suppressAutoReloadUntilMs) return;
    const QString clean = QDir::cleanPath(path);
    const QDir root(m_rootDir);
    if (fromRootDir && clean == root.absolutePath()) {
        m_rootRescanPending = true;
        m_reloadTimer->start();
        return;
    }
    for (const QVariant& v : m_plugins) {
        const QVariantMap m = v.toMap();
        if (!m.value(QStringLiteral("enabled")).toBool()) continue;
        const QString id = m.value(QStringLiteral("id")).toString();
        const QString dirPath = QDir::cleanPath(m_rootDir + QLatin1Char('/') + id);
        if (clean == dirPath || clean.startsWith(dirPath + QLatin1Char('/'))) {
            m_pendingReloadIds.insert(id);
            m_reloadTimer->start();
            return;
        }
    }
}

void PluginManager::flushAutoReloads() {
    if (!m_autoReload || m_internalFsChanges > 0) return;
    if (QDateTime::currentMSecsSinceEpoch() < m_suppressAutoReloadUntilMs) return;
    const bool needRescan = m_rootRescanPending;
    m_rootRescanPending = false;
    const QStringList ids = m_pendingReloadIds.values();
    m_pendingReloadIds.clear();

    {
        InternalFsGuard fsGuard(m_internalFsChanges, m_suppressAutoReloadUntilMs);
        if (needRescan) rescan();
        QStringList reloadedNames;
        int count = 0;
        for (const QString& id : ids) {
            bool enabled = false;
            QString name = id;
            for (const QVariant& v : m_plugins) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("id")).toString() == id) {
                    enabled = m.value(QStringLiteral("enabled")).toBool();
                    name = m.value(QStringLiteral("name")).toString();
                    break;
                }
            }
            if (!enabled) continue;
            reloadPlugin(id);
            ++count;
            reloadedNames.append(name);
        }
        if (count > 0) {
            m_autoReloadCount += count;
            emit autoReloadCountChanged();
            emit noticeRequested(count == 1
                ? QStringLiteral("插件「%1」源码已变更，已自动热重载").arg(reloadedNames.first())
                : QStringLiteral("已自动热重载 %1 个发生变更的插件").arg(count), false);
        }
    }
    refreshWatches();
}

PluginManager::~PluginManager() {
    if (m_reloadTimer) m_reloadTimer->stop();
    if (m_fsWatcher) {
        m_fsWatcher->removePaths(m_fsWatcher->directories());
        m_fsWatcher->removePaths(m_fsWatcher->files());
    }
    for (auto* rt : m_jsRuntimes) rt->stop();
    qDeleteAll(m_jsRuntimes);
    m_jsRuntimes.clear();
}

QVariantList PluginManager::sidebarPluginPages() const {
    QVariantList out = m_pagePlugins;
    for (const QVariant& v : m_uiHub->navPages()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("group")).toString() != QLatin1String("plugins")) continue;
        out.append(QVariantMap{
            {QStringLiteral("id"), m.value(QStringLiteral("routeId"))},
            {QStringLiteral("routeId"), m.value(QStringLiteral("routeId"))},
            {QStringLiteral("title"), m.value(QStringLiteral("title"))},
            {QStringLiteral("subtitle"), m.value(QStringLiteral("subtitle"))},
            {QStringLiteral("icon"), m.value(QStringLiteral("icon"))},
            {QStringLiteral("viewHandle"), m.value(QStringLiteral("viewHandle"))},
            {QStringLiteral("declarative"), true},
        });
    }
    return out;
}

void PluginManager::restoreAllOverrides() {
    const int n = m_uiHub->restoreAllOverrides();
    if (n > 0) emit noticeRequested(QStringLiteral("已恢复 %1 个内置页面（插件仍保持启用）").arg(n), false);
}

QVariantList PluginManager::collectCrashAnalyses(const QVariantMap& report) {
    QVariantList out;
    for (auto it = m_jsRuntimes.constBegin(); it != m_jsRuntimes.constEnd(); ++it) {
        PluginRuntime* rt = it.value();
        if (!rt || !rt->isRunning() || !rt->context()) continue;
        const QVariantList items = rt->context()->runCrashAnalyzers(report);
        for (const QVariant& item : items) out.append(item);
        if (out.size() >= 8) break;
    }
    return out;
}

void PluginManager::handleCircuitBreaker(const QString& id, const QString& reason) {
    if (m_trippedPlugins.contains(id)) return;
    m_trippedPlugins.insert(id, reason.left(400));
    reportRuntimeError(id, QStringLiteral("已自动熔断：") + reason);
    stopJsRuntime(id);
    emit pluginsChanged();
    emit noticeRequested(QStringLiteral("检测到插件持续异常/超时，已自动熔断暂停其后台运行。可在「插件」页点击「恢复运行」重新加载。"), true);
}

void PluginManager::publishEvent(const QString& name, const QVariantMap& payload) {
    if (m_eventHub) m_eventHub->publish(name, payload);
}

void PluginManager::stopJsRuntime(const QString& id) {
    PluginRuntime* rt = m_jsRuntimes.take(id);
    if (!rt) return;
    rt->stop();
    delete rt;
}

void PluginManager::syncJsRuntimes() {
    QSet<QString> activeIds;
    for (const QVariant& v : m_plugins) {
        const QVariantMap info = v.toMap();
        const QString id = info.value(QStringLiteral("id")).toString();
        const bool enabled = info.value(QStringLiteral("enabled")).toBool();
        const bool suspended = m_suspendingPages.contains(id) || m_trippedPlugins.contains(id);
        const QString main = info.value(QStringLiteral("main")).toString();
        if (!enabled || suspended || main.isEmpty()) continue;
        activeIds.insert(id);
        if (m_jsRuntimes.contains(id)) continue;

        itsl3::PluginManifest manifest;
        QString loadErr;
        const QString dirPath = m_rootDir + QLatin1Char('/') + id;
        if (!itsl3::PluginPackage::loadInstalledManifest(dirPath, &manifest, &loadErr)) {
            reportRuntimeError(id, loadErr);
            continue;
        }
        PluginRuntime::ConfigBridge bridge{
            [this, id](const QString& key, const QVariant& def) { return getPluginConfigValue(id, key, def); },
            [this, id](const QString& key, const QVariant& val) { return setPluginConfigValue(id, key, val); },
            [this, id]() { return getPluginConfig(id); },
        };
        auto* rt = new PluginRuntime(dirPath, manifest, grantedPermissionsFor(id),
                                     storageFilePath(id), m_services, m_services.launchHooks,
                                     m_eventHub, m_serviceHub, bridge, nullptr,
                                     dataDirPath(id), m_uiHub, m_aiHub, m_commandHub);
        connect(rt, &PluginRuntime::noticeRequested, this, &PluginManager::noticeRequested);
        connect(rt, &PluginRuntime::navigateRequested, this, &PluginManager::navigateRequested);
        connect(rt, &PluginRuntime::circuitBreakerTripped, this,
                [this, id](const QString& reason) { handleCircuitBreaker(id, reason); });
        QString startErr;
        if (rt->start(&startErr)) {
            m_jsRuntimes.insert(id, rt);
            clearRuntimeError(id);
        } else {
            delete rt;
            reportRuntimeError(id, startErr);
            emit noticeRequested(QStringLiteral("插件「%1」后台脚本启动失败：%2").arg(info.value(QStringLiteral("name")).toString(), startErr), true);
        }
    }
    const QList<QString> existingIds = m_jsRuntimes.keys();
    for (const QString& id : existingIds) {
        if (!activeIds.contains(id)) stopJsRuntime(id);
    }
}

QObject* PluginManager::contextApiForPlugin(const QString& id) {
    PluginRuntime* rt = m_jsRuntimes.value(id, nullptr);
    return rt ? qobject_cast<QObject*>(rt->context()) : nullptr;
}

void PluginManager::reloadPlugin(const QString& id) {
    if (!itsl3::PluginPackage::isValidPluginId(id)) return;
    InternalFsGuard fsGuard(m_internalFsChanges, m_suppressAutoReloadUntilMs);
    m_pendingReloadIds.remove(id);
    m_trippedPlugins.remove(id);
    emit runtimeErrorsChanged();
    clearRuntimeError(id);
    stopJsRuntime(id);
    rescan();
    emit retryRequested(id);
}

QJsonObject PluginManager::configSchemaForPlugin(const QString& id) const {
    for (const QVariant& v : m_plugins) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("id")).toString() == id)
            return QJsonObject::fromVariantMap(map.value(QStringLiteral("configSchema")).toMap());
    }
    return {};
}

QStringList PluginManager::grantedPermissionsFor(const QString& id) const {
    QStringList out;
    bool found = false;
    for (const QVariant& v : m_plugins) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("id")).toString() == id) {
            out = map.value(QStringLiteral("grantedPermissions")).toStringList();
            found = true;
            break;
        }
    }
    if (!found) out = findState(id).value(QStringLiteral("grantedPermissions")).toStringList();
    if (m_developerMode) {
        for (const QString& p : itsl3::PluginPackage::knownPermissions())
            if (!out.contains(p)) out.append(p);
    }
    return out;
}

itsl3::PluginSecretsStore PluginManager::secretsStoreFor(const QString& id) const {
    return itsl3::PluginSecretsStore(dataDirPath(id) + QLatin1Char('/') + QStringLiteral("secrets.json"));
}

QVariantMap PluginManager::getPluginConfig(const QString& id) const {
    const QJsonObject schema = configSchemaForPlugin(id);
    QVariantMap out = itsl3::PluginPackage::defaultConfigValues(schema);
    const QVariantMap saved = findState(id).value(QStringLiteral("config")).toMap();
    for (auto it = saved.constBegin(); it != saved.constEnd(); ++it)
        out.insert(it.key(), it.value());

    // secret 字段从加密密钥库读取（覆盖默认值/历史残留值）
    const QJsonArray fields = schema.value(QStringLiteral("fields")).toArray();
    for (const QJsonValue& fv : fields) {
        const QJsonObject f = fv.toObject();
        if (f.value(QStringLiteral("secret")).toBool(false))
            out.insert(f.value(QStringLiteral("key")).toString(),
                       getPluginConfigValue(id, f.value(QStringLiteral("key")).toString(), QString()));
    }
    return out;
}

QVariant PluginManager::getPluginConfigValue(const QString& id, const QString& key, const QVariant& fallback) const {
    if (itsl3::PluginPackage::isSecretConfigField(configSchemaForPlugin(id), key)) {
        if (!grantedPermissionsFor(id).contains(QStringLiteral("secrets.use"))) return fallback;
        QString value;
        if (secretsStoreFor(id).get(key, &value) && !value.isEmpty()) return value;
        return fallback;
    }
    const QVariantMap all = getPluginConfig(id);
    return all.contains(key) ? all.value(key) : fallback;
}

bool PluginManager::setPluginConfigValue(const QString& id, const QString& key, const QVariant& value) {
    if (!itsl3::PluginPackage::isValidPluginId(id)) return false;
    QVariant norm;
    if (!itsl3::PluginPackage::validateConfigValue(configSchemaForPlugin(id), key, value, &norm)) {
        emit noticeRequested(QStringLiteral("配置项 %1 的值不合法，未保存").arg(key), true);
        return false;
    }
    if (itsl3::PluginPackage::isSecretConfigField(configSchemaForPlugin(id), key)) {
        if (!grantedPermissionsFor(id).contains(QStringLiteral("secrets.use"))) {
            emit noticeRequested(QStringLiteral("保存密钥需要 secrets.use 权限，请检查插件权限设置"), true);
            return false;
        }
        QDir().mkpath(dataDirPath(id));
        if (!secretsStoreFor(id).set(key, norm.toString())) {
            emit noticeRequested(QStringLiteral("密钥保存失败：无法写入加密密钥库"), true);
            return false;
        }
        emit pluginConfigChanged(id, key, norm);
        return true;
    }

    QVariantMap state = findState(id);
    QVariantMap cfg = state.value(QStringLiteral("config")).toMap();
    cfg.insert(key, norm);
    state.insert(QStringLiteral("config"), cfg);
    m_state.insert(id, state);
    if (!saveState()) {
        emit noticeRequested(QStringLiteral("配置保存失败：无法写入 state.json"), true);
        return false;
    }
    emit pluginConfigChanged(id, key, norm);
    return true;
}

QVariantMap PluginManager::pluginRuntimeStats(const QString& id) const {
    PluginRuntime* rt = m_jsRuntimes.value(id, nullptr);
    QVariantMap map;
    const bool running = rt && rt->isRunning();
    map.insert(QStringLiteral("running"), running);
    int hooks = 0;
    int subs = 0;
    if (running && rt->context()) {
        hooks = rt->context()->launchScope()->hookCount();
        subs = rt->context()->eventScope()->subscriptionCount();
    }
    map.insert(QStringLiteral("hooks"), hooks);
    map.insert(QStringLiteral("subscriptions"), subs);
    return map;
}

QVariantMap PluginManager::findState(const QString& id) const {
    return m_state.value(id).toMap();
}

void PluginManager::loadState() {
    QFile file(m_rootDir + QStringLiteral("/state.json"));
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;
    m_state = doc.object().value(QStringLiteral("plugins")).toObject().toVariantMap();
}

bool PluginManager::saveState() const {
    QVariantMap root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("plugins"), m_state);
    QSaveFile file(m_rootDir + QStringLiteral("/state.json"));
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray data = QJsonDocument(QJsonObject::fromVariantMap(root)).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) return false;
    return true;
}

QString PluginManager::storageFilePath(const QString& id) const {
    return m_rootDir + QStringLiteral("/storage/") + id + QStringLiteral(".json");
}

QString PluginManager::dataDirPath(const QString& id) const {
    return m_rootDir + QStringLiteral("/data/") + id;
}

void PluginManager::rescan() {
    QVariantList pluginList;
    QVariantList pageList;
    const QDir root(m_rootDir);
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& dirName : dirs) {
        if (dirName.startsWith(QLatin1Char('.')) || dirName == QLatin1String("storage")
            || dirName == QLatin1String("packages") || dirName == QLatin1String("data")) continue;
        if (!itsl3::PluginPackage::isValidPluginId(dirName)) continue;
        itsl3::PluginManifest manifest;
        QString error;
        const QString dirPath = root.absoluteFilePath(dirName);
        if (!itsl3::PluginPackage::loadInstalledManifest(dirPath, &manifest, &error)) continue;

        QVariantMap state = findState(manifest.id);
        bool enabled = state.value(QStringLiteral("enabled"), true).toBool();
        const QStringList manifestPerms = manifest.permissions;
        QStringList granted = state.value(QStringLiteral("grantedPermissions")).toStringList();
        // 若状态中没有记录（例如手工放入目录），默认不授予敏感权限
        if (!state.contains(QStringLiteral("grantedPermissions"))) granted.clear();
        granted = itsl3::PluginPackage::intersectPermissions(manifestPerms, granted);

        QVariantList permTitles;
        for (const QString& p : granted)
            permTitles.append(itsl3::PluginPackage::permissionTitle(p));

        const bool officialSigned = state.value(QStringLiteral("officialSigned"), false).toBool();
        const bool sourceVerified = state.value(QStringLiteral("sourceVerified"), false).toBool();
        QVariantMap info{
            {QStringLiteral("id"), manifest.id},
            {QStringLiteral("name"), manifest.name},
            {QStringLiteral("version"), manifest.version},
            {QStringLiteral("author"), manifest.author},
            {QStringLiteral("description"), manifest.description},
            {QStringLiteral("subtitle"), manifest.subtitle},
            {QStringLiteral("icon"), manifest.icon},
            {QStringLiteral("entry"), manifest.entry},
            {QStringLiteral("main"), manifest.main},
            {QStringLiteral("hasPage"), !manifest.entry.isEmpty()},
            {QStringLiteral("configSchema"), manifest.configSchema},
            {QStringLiteral("hasConfig"), !manifest.configSchema.value(QStringLiteral("fields")).toArray().isEmpty()},
            {QStringLiteral("jsRunning"), m_jsRuntimes.contains(manifest.id)},
            {QStringLiteral("minAppVersion"), manifest.minAppVersion},
            {QStringLiteral("permissions"), permTitles},
            {QStringLiteral("grantedPermissions"), granted},
            {QStringLiteral("enabled"), enabled},
            {QStringLiteral("officialSigned"), officialSigned},
            {QStringLiteral("sourceVerified"), sourceVerified},
            {QStringLiteral("path"), dirPath},
            {QStringLiteral("errorMessage"), error},
        };
        pluginList.append(info);
        if (enabled && !m_suspendingPages.contains(manifest.id) && !manifest.entry.isEmpty()) {
            pageList.append(QVariantMap{
                {QStringLiteral("id"), QStringLiteral("plugin:") + manifest.id},
                {QStringLiteral("pageId"), QStringLiteral("plugin:") + manifest.id},
                {QStringLiteral("pluginId"), manifest.id},
                {QStringLiteral("name"), manifest.name},
                {QStringLiteral("version"), manifest.version},
                {QStringLiteral("title"), manifest.name},
                {QStringLiteral("subtitle"), manifest.subtitle.isEmpty()
                                                 ? QStringLiteral("插件扩展页面") : manifest.subtitle},
                {QStringLiteral("icon"), manifest.icon},
                {QStringLiteral("url"), QUrl::fromLocalFile(dirPath + QLatin1Char('/') + manifest.entry).toString()},
            });
        }
    }
    m_plugins = pluginList;
    m_pagePlugins = pageList;
    // 先同步启动/停止后台运行时，再回写真实 jsRunning 状态并发出变更通知，避免卡片显示过期状态
    syncJsRuntimes();
    for (int i = 0; i < m_plugins.size(); ++i) {
        QVariantMap m = m_plugins.at(i).toMap();
        m.insert(QStringLiteral("jsRunning"), m_jsRuntimes.contains(m.value(QStringLiteral("id")).toString()));
        m_plugins[i] = m;
    }
    emit pluginsChanged();
    emit pagePluginsChanged();
    rebuildOfficialList();
    if (m_marketplace) m_marketplace->refreshInstalledState();
    if (m_autoReload) refreshWatches();
}

QVariantMap PluginManager::enrichPreview(const itsl3::PluginPackage::InspectResult& inspected) {
    QVariantMap map = inspected.toVariantMap();
    bool officialSigned = false;
    bool signatureInvalid = false;
    QString statusText;
    bool sourceVerified = false;
    checkOfficialSignature(inspected.packagePath, inspected, &officialSigned, &signatureInvalid, &statusText, &sourceVerified);
    map.insert(QStringLiteral("officialSigned"), officialSigned);
    map.insert(QStringLiteral("sourceVerified"), sourceVerified);
    QString sourceName;
    if (m_marketplace) {
        const QVariantList es = m_marketplace->entries();
        for (const QVariant& ev : es) {
            const QVariantMap em = ev.toMap();
            if (em.value(QStringLiteral("id")).toString() == inspected.manifest.id) {
                sourceName = em.value(QStringLiteral("sourceName")).toString();
                break;
            }
        }
    }
    map.insert(QStringLiteral("sourceName"), sourceName);
    map.insert(QStringLiteral("signatureInvalid"), signatureInvalid);
    map.insert(QStringLiteral("signatureStatus"), statusText);
    QVariantList details;
    const QVariantList catalog = permissionCatalog();
    for (const QString& perm : inspected.manifest.permissions) {
        for (const QVariant& item : catalog) {
            QVariantMap pm = item.toMap();
            if (pm.value(QStringLiteral("id")).toString() == perm) {
                details.append(pm);
                break;
            }
        }
    }
    map.insert(QStringLiteral("permissionDetails"), details);
    return map;
}

bool PluginManager::checkOfficialSignature(const QString& packagePath,
                                           const itsl3::PluginPackage::InspectResult& inspected,
                                           bool* officialSigned, bool* signatureInvalid,
                                           QString* statusText, bool* sourceVerified) const {
    *officialSigned = false;
    *signatureInvalid = false;
    if (sourceVerified) *sourceVerified = false;
    for (const QVariantMap& entry : m_officialRegistry) {
        if (entry.value(QStringLiteral("id")).toString() != inspected.manifest.id) continue;
        const QString expectedSha = entry.value(QStringLiteral("sha256")).toString().trimmed().toLower();
        if (expectedSha.isEmpty() || expectedSha != inspected.sha256.toLower()) {
            *statusText = QStringLiteral("未签名（文件哈希与官方插件源记录不一致）");
            return true;
        }
        const QString signature = entry.value(QStringLiteral("signature")).toString().trimmed();
        if (signature.isEmpty()) {
            *statusText = QStringLiteral("未签名（官方插件源未提供签名）");
            return true;
        }
        if (!verifyDetachedSignature(packagePath, signature)) {
            *signatureInvalid = true;
            *statusText = QStringLiteral("官方签名校验失败：文件可能被篡改，已禁止安装");
            return false;
        }
        *officialSigned = true;
        *statusText = QStringLiteral("官方 Ed25519 签名校验通过");
        return true;
    }
    if (m_marketplace) {
        const QVariantList entries = m_marketplace->entries();
        for (const QVariant& v : entries) {
            const QVariantMap entry = v.toMap();
            if (entry.value(QStringLiteral("id")).toString() != inspected.manifest.id) continue;
            if (entry.value(QStringLiteral("sourceBuiltin")).toBool()) continue;
            const QString pubKey = entry.value(QStringLiteral("sourcePublicKey")).toString();
            if (pubKey.size() != 64) continue;
            const QString expectedSha = entry.value(QStringLiteral("sha256")).toString().trimmed().toLower();
            if (expectedSha != inspected.sha256.toLower()) {
                *statusText = QStringLiteral("未签名（文件哈希与插件源记录不一致）");
                return true;
            }
            const QString signature = entry.value(QStringLiteral("signature")).toString().trimmed();
            if (signature.isEmpty()) {
                *statusText = QStringLiteral("未签名（该插件源配置了公钥，但条目未提供签名）");
                return true;
            }
            if (!verifyDetachedSignature(packagePath, signature, pubKey)) {
                *signatureInvalid = true;
                *statusText = QStringLiteral("插件源签名校验失败：文件可能被篡改，已禁止安装");
                return false;
            }
            if (sourceVerified) *sourceVerified = true;
            *statusText = QStringLiteral("来源插件源签名校验通过（%1）").arg(entry.value(QStringLiteral("sourceName")).toString());
            return true;
        }
    }
    *statusText = QStringLiteral("未签名（本地导入的第三方插件）");
    return true;
}

QVariantMap PluginManager::inspectPluginPackage(const QString& packagePath) {
    const auto inspected = itsl3::PluginPackage::inspectPackage(localPathFromInput(packagePath),
                                                                 m_services.appVersion);
    return enrichPreview(inspected);
}

void PluginManager::installLocalPluginPackage(const QString& packagePath) {
    emit pluginInstallPreviewReady(inspectPluginPackage(localPathFromInput(packagePath)));
}

QVariantMap PluginManager::installPluginPackage(const QString& packagePath, const QVariantList& grantedPermissions) {
    InternalFsGuard fsGuard(m_internalFsChanges, m_suppressAutoReloadUntilMs);
    const QString localPath = localPathFromInput(packagePath);
    const QString appVersion = m_services.appVersion;
    const auto inspected = itsl3::PluginPackage::inspectPackage(localPath, appVersion);
    if (!inspected.ok) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), inspected.error}};

    bool officialSigned = false;
    bool signatureInvalid = false;
    QString statusText;
    bool sourceVerified = false;
    checkOfficialSignature(localPath, inspected, &officialSigned, &signatureInvalid, &statusText, &sourceVerified);
    if (signatureInvalid)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), statusText}};

    const QString id = inspected.manifest.id;
    const QString targetDir = m_rootDir + QLatin1Char('/') + id;
    if (QFileInfo(targetDir).isSymLink())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("插件目标目录不能是符号链接")}};

    // 先让 QML 卸载正在运行的旧插件实例，释放 QML 文件句柄后再替换目录
    m_suspendingPages.insert(id);
    rescan();

    const QString stagingDir = m_rootDir + QStringLiteral("/.staging-")
                               + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir staging(stagingDir);
    if (!QDir().mkpath(stagingDir)) {
        m_suspendingPages.remove(id);
        rescan();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("无法创建临时安装目录")}};
    }
    auto cleanupStaging = [&]() { QDir(stagingDir).removeRecursively(); };

    std::string zipError;
    const int extracted = itsl3::ZipArchive::extractAll(localPath.toUtf8().toStdString(),
                                                        stagingDir.toUtf8().toStdString(), &zipError);
    const QString prefix = inspected.rootPrefix;
    const QString sourceDir = QDir::cleanPath(QDir(stagingDir).absoluteFilePath(prefix));
    if (extracted <= 0 || !zipError.empty()
        || (!inspected.manifest.entry.isEmpty()
            && !QFileInfo::exists(sourceDir + QLatin1Char('/') + inspected.manifest.entry))
        || (!inspected.manifest.main.isEmpty()
            && !QFileInfo::exists(sourceDir + QLatin1Char('/') + inspected.manifest.main))) {
        cleanupStaging();
        m_suspendingPages.remove(id);
        rescan();
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), zipError.empty() ? QStringLiteral("插件包解压失败") : QString::fromUtf8(zipError.c_str())}};
    }

    const QString backupDir = m_rootDir + QStringLiteral("/.old-") + id + QStringLiteral("-")
                              + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const bool hadOld = QDir(targetDir).exists();
    if (hadOld && !QDir().rename(targetDir, backupDir)) {
        cleanupStaging();
        m_suspendingPages.remove(id);
        rescan();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("无法备份旧版本插件目录，安装已取消")}};
    }
    if (!QDir().rename(sourceDir, targetDir)) {
        if (hadOld) QDir().rename(backupDir, targetDir);
        cleanupStaging();
        m_suspendingPages.remove(id);
        rescan();
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("写入插件目录失败")}};
    }
    cleanupStaging();
    if (hadOld) QDir(backupDir).removeRecursively();

    const QStringList granted = itsl3::PluginPackage::intersectPermissions(
        inspected.manifest.permissions, variantListToStrings(grantedPermissions));
    const bool wasEnabled = findState(id).value(QStringLiteral("enabled"), true).toBool();
    QVariantMap newState{
        {QStringLiteral("enabled"), wasEnabled},
        {QStringLiteral("grantedPermissions"), granted},
        {QStringLiteral("officialSigned"), officialSigned},
        {QStringLiteral("sourceVerified"), sourceVerified},
        {QStringLiteral("sha256"), inspected.sha256},
        {QStringLiteral("config"), findState(id).value(QStringLiteral("config"), QVariantMap())},
    };
    m_state.insert(id, newState);
    saveState();

    // 旧 hostApi 权限与版本可能已变，销毁后按需重建
    if (m_services.launchHooks) m_services.launchHooks->removeHook(QStringLiteral("plugin-launch-hook:") + id);
    if (PluginHostApi* oldHost = m_hosts.take(id)) oldHost->deleteLater();
    if (m_runtimeErrors.contains(id)) {
        m_runtimeErrors.remove(id);
        emit runtimeErrorsChanged();
    }

    // 覆盖安装/重装后必须销毁旧 JS 运行时，否则 syncJsRuntimes 会因 m_jsRuntimes 已有该 id 而继续跑旧代码
    stopJsRuntime(id);
    m_suspendingPages.remove(id);
    rescan();

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), inspected.manifest.name},
        {QStringLiteral("version"), inspected.manifest.version},
        {QStringLiteral("pageId"), inspected.manifest.entry.isEmpty() ? QString() : (QStringLiteral("plugin:") + id)},
        {QStringLiteral("officialSigned"), officialSigned},
        {QStringLiteral("sourceVerified"), sourceVerified},
    };
}

void PluginManager::setPluginEnabled(const QString& id, bool enabled) {
    if (!itsl3::PluginPackage::isValidPluginId(id)) return;
    m_trippedPlugins.remove(id);
    emit runtimeErrorsChanged();
    QVariantMap state = findState(id);
    if (state.isEmpty() && !QDir(m_rootDir + QLatin1Char('/') + id).exists()) return;
    state.insert(QStringLiteral("enabled"), enabled);
    m_state.insert(id, state);
    saveState();
    if (!enabled) {
        if (m_services.launchHooks) m_services.launchHooks->removeHook(QStringLiteral("plugin-launch-hook:") + id);
        if (PluginHostApi* host = m_hosts.take(id)) host->deleteLater();
    }
    rescan();
}

bool PluginManager::uninstallPlugin(const QString& id) {
    InternalFsGuard fsGuard(m_internalFsChanges, m_suppressAutoReloadUntilMs);
    if (!itsl3::PluginPackage::isValidPluginId(id)) return false;
    const QString dirPath = m_rootDir + QLatin1Char('/') + id;
    if (QFileInfo(dirPath).isSymLink()) return false;
    m_suspendingPages.insert(id);
    rescan();
    if (m_services.launchHooks) m_services.launchHooks->removeHook(QStringLiteral("plugin-launch-hook:") + id);
    if (PluginHostApi* host = m_hosts.take(id)) host->deleteLater();
    if (QDir(dirPath).exists() && !QDir(dirPath).removeRecursively()) {
        m_suspendingPages.remove(id);
        rescan();
        emit noticeRequested(QStringLiteral("卸载失败：无法删除插件目录（文件可能被占用）"), true);
        return false;
    }
    const QString dataDir = dataDirPath(id);
    if (QDir(dataDir).exists()) QDir(dataDir).removeRecursively();
    QFile::remove(storageFilePath(id));
    m_trippedPlugins.remove(id);
    m_state.remove(id);
    saveState();
    m_suspendingPages.remove(id);
    clearRuntimeError(id);
    rescan();
    emit noticeRequested(QStringLiteral("插件已卸载"), false);
    return true;
}

void PluginManager::retryPluginPage(const QString& id) {
    reloadPlugin(id);
}

void PluginManager::reportRuntimeError(const QString& id, const QString& message) {
    if (m_runtimeErrors.value(id).toString() == message) return;
    m_runtimeErrors.insert(id, message.left(4000));
    emit runtimeErrorsChanged();
}

void PluginManager::clearRuntimeError(const QString& id) {
    if (!m_runtimeErrors.contains(id)) return;
    m_runtimeErrors.remove(id);
    emit runtimeErrorsChanged();
}

QObject* PluginManager::hostApiForPlugin(const QString& id) {
    if (!itsl3::PluginPackage::isValidPluginId(id)) return nullptr;
    if (m_hosts.contains(id)) return m_hosts.value(id);
    for (const QVariant& v : m_plugins) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("id")).toString() != id) continue;
        auto* host = new PluginHostApi(
            id, map.value(QStringLiteral("name")).toString(), map.value(QStringLiteral("version")).toString(),
            grantedPermissionsFor(id),
            storageFilePath(id), m_services, this);
        connect(host, &PluginHostApi::noticeRequested, this, &PluginManager::noticeRequested);
        connect(host, &PluginHostApi::navigateRequested, this, &PluginManager::navigateRequested);
        m_hosts.insert(id, host);
        return host;
    }
    return nullptr;
}

void PluginManager::rebuildOfficialList() {
    QVariantList list;
    for (const QVariantMap& entry : m_officialRegistry) {
        QVariantMap item = entry;
        QString installedVersion;
        for (const QVariant& pv : m_plugins) {
            const QVariantMap pm = pv.toMap();
            if (pm.value(QStringLiteral("id")).toString() == entry.value(QStringLiteral("id")).toString()) {
                installedVersion = pm.value(QStringLiteral("version")).toString();
                break;
            }
        }
        item.insert(QStringLiteral("installed"), !installedVersion.isEmpty());
        item.insert(QStringLiteral("installedVersion"), installedVersion);
        list.append(item);
    }
    m_officialPlugins = list;
    emit officialPluginsChanged();
}

void PluginManager::syncOfficialRegistryFromMarket() {
    if (!m_marketplace) return;
    QVector<QVariantMap> next;
    for (const QVariant& v : m_marketplace->officialRawEntries()) next.append(v.toMap());
    m_officialRegistry = next;
    rebuildOfficialList();
}

void PluginManager::refreshOfficialRegistry() {
    if (m_marketplace) m_marketplace->refresh();
}

void PluginManager::installOfficialPlugin(const QString& id) {
    if (m_marketplace) m_marketplace->installPlugin(id);
}

void PluginManager::startOfficialDownload(const QVariantMap& entry) {
    const QString id = entry.value(QStringLiteral("id")).toString();
    const QString url = entry.value(QStringLiteral("downloadUrl")).toString();
    const QString expectedSha = entry.value(QStringLiteral("sha256")).toString().trimmed().toLower();
    const QString dirPath = m_rootDir + QStringLiteral("/packages");
    QDir().mkpath(dirPath);
    const QString partPath = dirPath + QLatin1Char('/') + id + QStringLiteral(".itslpack.part");
    const QString finalPath = dirPath + QLatin1Char('/') + id + QStringLiteral(".itslpack");

    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(60000);
    req.setRawHeader("User-Agent", "itsl3-plugin-installer");
    QNetworkReply* reply = m_downloadNetwork.get(req);

    m_installBusy = true;
    emit installBusyChanged();

    std::shared_ptr<QFile> file = std::make_shared<QFile>(partPath);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        reply->abort();
        reply->deleteLater();
        m_installBusy = false;
        emit installBusyChanged();
        emit noticeRequested(QStringLiteral("无法写入插件下载缓存目录"), true);
        emit installFlowFinished(false);
        return;
    }
    std::shared_ptr<qint64> received = std::make_shared<qint64>(0);
    connect(reply, &QNetworkReply::readyRead, this, [file, received, reply]() {
        const QByteArray chunk = reply->readAll();
        *received += chunk.size();
        if (*received > kMaxDownloadBytes) {
            reply->abort();
            return;
        }
        file->write(chunk);
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, file, partPath, finalPath, id, expectedSha, received]() {
                reply->deleteLater();
                file->close();
                const bool aborted = *received > kMaxDownloadBytes;
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const bool ok = !aborted && reply->error() == QNetworkReply::NoError
                                && (status == 200 || status == 206);
                if (!ok) {
                    QFile::remove(partPath);
                    m_installBusy = false;
                    emit installBusyChanged();
                    emit noticeRequested(aborted ? QStringLiteral("插件包体积超出限制")
                                                 : QStringLiteral("插件下载失败：") + reply->errorString(), true);
                    emit installFlowFinished(false);
                    return;
                }
                QFile::remove(finalPath);
                if (!QFile::rename(partPath, finalPath)) {
                    m_installBusy = false;
                    emit installBusyChanged();
                    emit noticeRequested(QStringLiteral("无法保存插件包缓存文件"), true);
                    emit installFlowFinished(false);
                    return;
                }
                const QString actualSha = fileSha256(finalPath).toLower();
                m_installBusy = false;
                emit installBusyChanged();
                if (actualSha != expectedSha) {
                    QFile::remove(finalPath);
                    emit noticeRequested(QStringLiteral("插件包 SHA-256 校验不匹配，已丢弃文件"), true);
                    emit installFlowFinished(false);
                    return;
                }
                QVariantMap preview = inspectPluginPackage(finalPath);
                emit pluginInstallPreviewReady(preview);
            });
}

void PluginManager::openPluginsFolder() {
    QDir().mkpath(m_rootDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_rootDir));
}

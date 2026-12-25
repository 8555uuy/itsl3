#include "PluginManager.h"
#include "launch/LaunchHookRegistry.h"

#include "itsl3/UpdateSignature.h"
#include "itsl3/ZipArchive.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>
#include <memory>

namespace {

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

bool verifyDetachedSignature(const QString& filePath, const QString& signatureBase64) {
    const QByteArray sig = QByteArray::fromBase64(signatureBase64.toLatin1());
    const QByteArray pub = QByteArray::fromHex(kOfficialPublicKeyHex);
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
    : QObject(parent), m_rootDir(QDir::cleanPath(QDir(rootDir).absolutePath())), m_services(services) {
    QDir().mkpath(m_rootDir);
    QDir().mkpath(m_rootDir + QStringLiteral("/storage"));
    QDir().mkpath(m_rootDir + QStringLiteral("/packages"));
    loadState();
    rescan();
}

PluginManager::~PluginManager() = default;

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

void PluginManager::rescan() {
    QVariantList pluginList;
    QVariantList pageList;
    const QDir root(m_rootDir);
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& dirName : dirs) {
        if (dirName.startsWith(QLatin1Char('.')) || dirName == QLatin1String("storage")
            || dirName == QLatin1String("packages")) continue;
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
        QVariantMap info{
            {QStringLiteral("id"), manifest.id},
            {QStringLiteral("name"), manifest.name},
            {QStringLiteral("version"), manifest.version},
            {QStringLiteral("author"), manifest.author},
            {QStringLiteral("description"), manifest.description},
            {QStringLiteral("subtitle"), manifest.subtitle},
            {QStringLiteral("icon"), manifest.icon},
            {QStringLiteral("entry"), manifest.entry},
            {QStringLiteral("minAppVersion"), manifest.minAppVersion},
            {QStringLiteral("permissions"), permTitles},
            {QStringLiteral("grantedPermissions"), granted},
            {QStringLiteral("enabled"), enabled},
            {QStringLiteral("officialSigned"), officialSigned},
            {QStringLiteral("path"), dirPath},
            {QStringLiteral("errorMessage"), error},
        };
        pluginList.append(info);
        if (enabled && !m_suspendingPages.contains(manifest.id)) {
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
    emit pluginsChanged();
    emit pagePluginsChanged();
    rebuildOfficialList();
}

QVariantMap PluginManager::enrichPreview(const itsl3::PluginPackage::InspectResult& inspected) {
    QVariantMap map = inspected.toVariantMap();
    bool officialSigned = false;
    bool signatureInvalid = false;
    QString statusText;
    checkOfficialSignature(inspected.packagePath, inspected, &officialSigned, &signatureInvalid, &statusText);
    map.insert(QStringLiteral("officialSigned"), officialSigned);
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
                                           QString* statusText) const {
    *officialSigned = false;
    *signatureInvalid = false;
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
    const QString localPath = localPathFromInput(packagePath);
    const QString appVersion = m_services.appVersion;
    const auto inspected = itsl3::PluginPackage::inspectPackage(localPath, appVersion);
    if (!inspected.ok) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), inspected.error}};

    bool officialSigned = false;
    bool signatureInvalid = false;
    QString statusText;
    checkOfficialSignature(localPath, inspected, &officialSigned, &signatureInvalid, &statusText);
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
        || !QFileInfo::exists(sourceDir + QLatin1Char('/') + inspected.manifest.entry)) {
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
        {QStringLiteral("sha256"), inspected.sha256},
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

    m_suspendingPages.remove(id);
    rescan();

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("error"), QString()},
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), inspected.manifest.name},
        {QStringLiteral("version"), inspected.manifest.version},
        {QStringLiteral("pageId"), QStringLiteral("plugin:") + id},
        {QStringLiteral("officialSigned"), officialSigned},
    };
}

void PluginManager::setPluginEnabled(const QString& id, bool enabled) {
    if (!itsl3::PluginPackage::isValidPluginId(id)) return;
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
    QFile::remove(storageFilePath(id));
    m_state.remove(id);
    saveState();
    m_suspendingPages.remove(id);
    clearRuntimeError(id);
    rescan();
    emit noticeRequested(QStringLiteral("插件已卸载"), false);
    return true;
}

void PluginManager::retryPluginPage(const QString& id) {
    clearRuntimeError(id);
    emit retryRequested(id);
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
            map.value(QStringLiteral("grantedPermissions")).toStringList(),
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

void PluginManager::refreshOfficialRegistry() {
    if (m_registryBusy) return;
    m_registryBusy = true;
    m_registryStatus = QStringLiteral("正在获取官方插件源…");
    emit registryChanged();
    const QStringList urls = {
        QStringLiteral("https://raw.githubusercontent.com/8555uuy/itsl3/main/plugins.json"),
        QStringLiteral("https://github.com/8555uuy/itsl3/raw/main/plugins.json"),
    };
    fetchRegistryUrl(urls, 0);
}

void PluginManager::fetchRegistryUrl(const QStringList& urls, int index) {
    if (index >= urls.size()) {
        m_registryBusy = false;
        m_registryStatus = QStringLiteral("暂时无法连接官方插件源（可正常使用本地插件包）");
        emit registryChanged();
        return;
    }
    QNetworkRequest req{QUrl(urls.at(index))};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);
    req.setRawHeader("User-Agent", "itsl3-plugin-registry");
    QNetworkReply* reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            fetchRegistryUrl(urls, index + 1);
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject() || !doc.object().value(QStringLiteral("plugins")).isArray()) {
            fetchRegistryUrl(urls, index + 1);
            return;
        }
        QVector<QVariantMap> valid;
        static const QRegularExpression shaRe(QStringLiteral("^[0-9a-fA-F]{64}$"));
        for (const QJsonValue& value : doc.object().value(QStringLiteral("plugins")).toArray()) {
            if (!value.isObject()) continue;
            const QVariantMap item = value.toObject().toVariantMap();
            const QString id = item.value(QStringLiteral("id")).toString();
            const QUrl downloadUrl(item.value(QStringLiteral("downloadUrl")).toString());
            const QString sha = item.value(QStringLiteral("sha256")).toString();
            if (!itsl3::PluginPackage::isValidPluginId(id)) continue;
            if (item.value(QStringLiteral("name")).toString().isEmpty()) continue;
            if (downloadUrl.scheme().toLower() != QLatin1String("https")) continue;
            if (!shaRe.match(sha).hasMatch()) continue;
            valid.append(item);
        }
        m_officialRegistry = valid;
        rebuildOfficialList();
        m_registryBusy = false;
        m_registryStatus = m_officialRegistry.isEmpty()
                               ? QStringLiteral("官方插件源已连接（暂无上架插件）")
                               : QStringLiteral("官方插件源已连接（%1 个插件）").arg(m_officialRegistry.size());
        emit registryChanged();
    });
}

void PluginManager::installOfficialPlugin(const QString& id) {
    if (m_installBusy) {
        emit noticeRequested(QStringLiteral("已有插件正在下载，请稍候"), true);
        return;
    }
    for (const QVariantMap& entry : m_officialRegistry) {
        if (entry.value(QStringLiteral("id")).toString() == id) {
            startOfficialDownload(entry);
            return;
        }
    }
    emit noticeRequested(QStringLiteral("官方插件源中未找到该插件，请先刷新官方源"), true);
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
                    return;
                }
                QFile::remove(finalPath);
                if (!QFile::rename(partPath, finalPath)) {
                    m_installBusy = false;
                    emit installBusyChanged();
                    emit noticeRequested(QStringLiteral("无法保存插件包缓存文件"), true);
                    return;
                }
                const QString actualSha = fileSha256(finalPath).toLower();
                m_installBusy = false;
                emit installBusyChanged();
                if (actualSha != expectedSha) {
                    QFile::remove(finalPath);
                    emit noticeRequested(QStringLiteral("插件包 SHA-256 校验不匹配，已丢弃文件"), true);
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

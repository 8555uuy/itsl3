#include "VersionRepository.h"
#include "AppPaths.h"
#include "InstanceIcon.h"
#include "DownloadDiagnosis.h"
#include "LaunchRules.h"
#include "VersionJson.h"
#include "itsl3/DownloadScheduler.h"
#include "itsl3/NeoForgeCatalog.h"
#include "itsl3/ZipArchive.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace {
constexpr int kMaxSourceRounds = 2;                    // 所有下载源轮询完后，再整体重试的轮数
constexpr long long kMinPartSize = 2LL * 1024 * 1024;  // 小于 2 MiB 的文件不分片
constexpr int kProbeCacheMs = 10 * 60 * 1000;          // 下载源测速结果缓存 10 分钟
const char* kUserAgent = "itsl3/0.2.0";

QString latencyText(long long ms) {
    return ms < 0 ? QString("超时") : QString("%1 ms").arg(ms);
}

QString storageHint(const QString& path) {
    const QStorageInfo info(QFileInfo(path).absolutePath());
    if (info.isValid()) {
        const qint64 available = info.bytesAvailable();
        if (available >= 0) return QString("，该磁盘剩余 %1 MiB").arg(available / (1024 * 1024));
    }
    return {};
}

QString writeError(const QString& action, const QString& path, const QString& detail) {
    return action + "：" + path + (detail.isEmpty() ? QString() : "（" + detail + "）")
           + storageHint(path) + "。请检查目录权限与磁盘空间，或在设置页更换数据目录。";
}

QString loaderLabel(const QString& kind) {
    if (kind == "fabric") return "Fabric";
    if (kind == "quilt") return "Quilt";
    if (kind == "forge") return "Forge";
    if (kind == "neoforge") return "NeoForge";
    return kind;
}
} // namespace

VersionRepository::VersionRepository(QObject* parent) : QObject(parent) {
    AppPaths::ensureDirectories();
    m_speedTimer.setInterval(1000);
    connect(&m_speedTimer, &QTimer::timeout, this, &VersionRepository::refreshSpeed);
    refreshInstalled();
}

QJsonObject VersionRepository::versionJson(const QString& id) const {
    QFile file(AppPaths::versionsDir() + "/" + id + "/" + id + ".json");
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

void VersionRepository::setSourceMode(itsl3::SourceMode mode) {
    if (m_sourceMode == mode) return;
    m_sourceMode = mode;
    m_probeValid = false;
    m_preferMirror = false;
    setSourceRanking(mode == itsl3::SourceMode::Auto ? QString() : QString("固定下载源，未测速"));
}

void VersionRepository::setDownloadOptions(int parallelFiles, int shardCount) {
    const int files = itsl3::DownloadScheduler::clampParallelFiles(parallelFiles);
    const int shards = itsl3::DownloadScheduler::clampShardCount(shardCount);
    if (files == m_parallelFiles && shards == m_shardCount) return;
    m_parallelFiles = files;
    m_shardCount = shards;
    emit optionsChanged();
    if (m_busy && !m_paused && m_stage == Stage::Downloading) pump();
}

bool VersionRepository::canPause() const {
    return m_busy && m_stage == Stage::Downloading && !m_paused && !m_cancelling;
}

void VersionRepository::setBusy(bool value) {
    if (m_busy == value) return;
    m_busy = value;
    emit busyChanged();
    emit canPauseChanged();
}

void VersionRepository::setPaused(bool value) {
    if (m_paused == value) return;
    m_paused = value;
    emit pausedChanged();
    emit canPauseChanged();
}

void VersionRepository::setStage(Stage stage) {
    if (m_stage == stage) return;
    m_stage = stage;
    emit canPauseChanged();
}

void VersionRepository::setProgress(int value) {
    if (m_progress == value) return;
    m_progress = value;
    emit progressChanged();
}

void VersionRepository::setStatus(const QString& value) {
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

void VersionRepository::setSpeed(const QString& value) {
    if (m_speed == value) return;
    m_speed = value;
    emit speedChanged();
}

void VersionRepository::setSourceRanking(const QString& value) {
    if (m_sourceRanking == value) return;
    m_sourceRanking = value;
    emit sourceRankingChanged();
}

void VersionRepository::setStats(int completed, int total) {
    if (m_completedFiles == completed && m_totalFiles == total) return;
    m_completedFiles = completed;
    m_totalFiles = total;
    emit statsChanged();
}

void VersionRepository::addTraffic(qint64 bytes) {
    m_sessionBytes += bytes;
}

void VersionRepository::refreshSpeed() {
    const qint64 elapsed = m_speedClock.isValid() ? qMax<qint64>(1, m_speedClock.elapsed()) : 1000;
    const qint64 delta = m_sessionBytes - m_speedMark;
    m_speedMark = m_sessionBytes;
    m_speedClock.restart();
    setSpeed(QString::fromStdString(itsl3::DownloadScheduler::formatSpeed(delta * 1000 / elapsed)));
}

void VersionRepository::updateProgress() {
    const int value = m_totalFiles > 0 ? qMin(100, m_completedFiles * 100 / m_totalFiles) : 0;
    setProgress(value);
}

QNetworkReply* VersionRepository::track(QNetworkReply* reply) {
    m_inflight.append(reply);
    return reply;
}

void VersionRepository::release(QNetworkReply* reply) {
    m_inflight.removeAll(reply);
    reply->deleteLater();
}

void VersionRepository::abortInflight() {
    // abort() 可能同步触发 finished 并修改 m_inflight，这里遍历副本
    const auto pending = m_inflight;
    for (auto* reply : pending) {
        if (reply) reply->abort();
    }
}

bool VersionRepository::isInstalledOnDisk(const QString& id) const {
    const auto json = versionJson(id);
    if (json.isEmpty()) return false;
    QString jarId = json.value("jar").toString();
    if (jarId.isEmpty()) jarId = json.value("inheritsFrom").toString(id);
    return QFile::exists(AppPaths::versionsDir() + "/" + jarId + "/" + jarId + ".jar");
}

// ---------------------------------------------------------------------------
// 下载源测速（PCL2 式多源选择）：延迟低的优先，测速失败的排最后
// ---------------------------------------------------------------------------

void VersionRepository::probeSources(std::function<void()> done) {
    if (m_sourceMode != itsl3::SourceMode::Auto) {
        m_preferMirror = false;
        setSourceRanking("固定下载源，未测速");
        done();
        return;
    }
    if (m_probeValid && m_probeClock.isValid() && m_probeClock.elapsed() < kProbeCacheMs) {
        done();
        return;
    }
    setStatus("正在测试下载源延迟…");
    auto results = QSharedPointer<QVector<long long>>::create(QVector<long long>{-1, -1});
    auto remaining = QSharedPointer<int>::create(2);
    auto completed = QSharedPointer<bool>::create(false);
    const int generation = m_generation;
    const QStringList urls{
        QString::fromStdString(itsl3::DownloadSource::manifestCandidates(itsl3::SourceMode::OfficialOnly).front()),
        QString::fromStdString(itsl3::DownloadSource::manifestCandidates(itsl3::SourceMode::MirrorOnly).front())};
    for (int i = 0; i < 2; ++i) {
        QNetworkRequest request{QUrl(urls[i])};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
        request.setRawHeader("Range", "bytes=0-2047");
        request.setTransferTimeout(4000);
        auto* reply = track(m_network.get(request));
        auto clock = QSharedPointer<QElapsedTimer>::create();
        clock->start();
        connect(reply, &QNetworkReply::finished, this,
                [this, reply, clock, results, remaining, completed, i, generation, done]() {
            const auto data = reply->readAll();
            const bool ok = reply->error() == QNetworkReply::NoError && !data.isEmpty();
            (*results)[i] = ok ? clock->elapsed() : -1;
            release(reply);
            if (generation != m_generation) return;
            if (--(*remaining) > 0 || *completed) return;
            *completed = true;
            const std::vector<long long> latencies(results->begin(), results->end());
            const auto order = itsl3::DownloadScheduler::rankSources(latencies);
            m_preferMirror = !order.empty() && order.front() == 1 && (*results)[1] >= 0;
            m_probeValid = true;
            m_probeClock.restart();
            const QString text = "官方 " + latencyText((*results)[0]) + " · BMCLAPI " + latencyText((*results)[1])
                + "，优先" + (m_preferMirror ? " BMCLAPI" : "官方源");
            setSourceRanking(text);
            setStatus("下载源测速完成：" + text);
            done();
        });
    }
}

QStringList VersionRepository::orderedCandidates(const QString& officialUrl) const {
    auto list = itsl3::DownloadSource::candidates(officialUrl.toStdString(), m_sourceMode);
    const bool neoMaven = officialUrl.contains("://maven.neoforged.net/");
    if (m_sourceMode == itsl3::SourceMode::Auto && m_preferMirror && !neoMaven && list.size() == 2) {
        std::swap(list[0], list[1]);
    }
    QStringList result;
    for (const auto& url : list) result << QString::fromStdString(url);
    return result;
}

QStringList VersionRepository::orderedManifestCandidates() const {
    auto list = itsl3::DownloadSource::manifestCandidates(m_sourceMode);
    if (m_sourceMode == itsl3::SourceMode::Auto && m_preferMirror && list.size() == 2) {
        std::swap(list[0], list[1]);
    }
    QStringList result;
    for (const auto& url : list) result << QString::fromStdString(url);
    return result;
}

// ---------------------------------------------------------------------------
// 文本接口（版本清单 / 版本 JSON / 资源索引 / 加载器元数据）
// ---------------------------------------------------------------------------

void VersionRepository::fetch(const QStringList& urls, int index, DataCallback callback, int round) {
    if (index >= urls.size()) {
        // 镜像重定向域名偶发解析失败：整组源再试一轮，仍失败才报错
        if (round < 1) {
            fetch(urls, 0, callback, round + 1);
            return;
        }
        callback({}, "所有下载源均不可用");
        return;
    }
    const int generation = m_generation;
    QNetworkRequest request{QUrl(urls[index])};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(30000);
    auto* reply = track(m_network.get(request));
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index, callback, generation, round]() {
        const auto data = reply->readAll();
        const auto error = reply->error();
        const auto errorText = reply->errorString();
        release(reply);
        if (generation != m_generation) return; // 已取消或任务已结束
        if (error != QNetworkReply::NoError || data.isEmpty()) {
            qWarning("itsl3 download failed: %s", qPrintable(errorText));
            fetch(urls, index + 1, callback, round);
            return;
        }
        callback(data, {});
    });
}

void VersionRepository::refreshVersions() {
    if (m_busy) {
        setStatus("当前有安装任务，完成后再刷新版本列表");
        return;
    }
    setBusy(true);
    setStatus("正在获取版本列表…");
    fetch(orderedManifestCandidates(), 0, [this](const QByteArray& data, const QString& error) {
        setBusy(false);
        if (!error.isEmpty()) {
            setStatus("版本列表获取失败：" + error);
            return;
        }
        const auto root = QJsonDocument::fromJson(data).object();
        QVariantList list;
        for (const auto& value : root.value("versions").toArray()) {
            const auto item = value.toObject();
            list.push_back(QVariantMap{
                {"id", item.value("id").toString()},
                {"type", item.value("type").toString()},
                {"url", item.value("url").toString()},
                {"releaseTime", item.value("releaseTime").toString()}
            });
        }
        if (list.isEmpty()) {
            setStatus("版本列表为空或格式不兼容");
            return;
        }
        m_versions = list;
        emit versionsChanged();
        setStatus(QString("已获取 %1 个游戏版本").arg(list.size()));
    });
}

void VersionRepository::refreshInstalled() {
    QVariantList list;
    QDir root(AppPaths::versionsDir());
    for (const auto& id : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const auto raw = versionJson(id);
        if (raw.isEmpty()) continue;
        // 解析 inheritsFrom 链，整合包实例（继承加载器）也能正确找到客户端 jar 与主类
        const auto json = VersionJson::resolve(AppPaths::versionsDir(), id);
        if (json.isEmpty()) continue;
        const QString jarId = VersionJson::clientJarId(json, id);
        const QString versionsRoot = AppPaths::versionsDir();
        const auto jarExists = [&versionsRoot](const QString& candidate) {
            return !candidate.isEmpty() && QFile::exists(versionsRoot + "/" + candidate + "/" + candidate + ".jar");
        };
        bool launchable = jarExists(jarId);
        if (!launchable) {
            // Forge 1.17+ 的 BootstrapLauncher 不把父版本 jar 放进 classpath，只需继承链上的原版已安装
            QSet<QString> seen;
            QString current = raw.value("jar").toString();
            if (current.isEmpty()) current = raw.value("inheritsFrom").toString(id);
            while (!current.isEmpty() && !seen.contains(current)) {
                seen.insert(current);
                if (jarExists(current)) {
                    launchable = true;
                    break;
                }
                const auto parent = versionJson(current);
                current = parent.value("jar").toString();
                if (current.isEmpty()) current = parent.value("inheritsFrom").toString();
            }
        }
        if (!launchable) continue;
        const QSettings ini(AppPaths::instanceConfigPath(id), QSettings::IniFormat);
        const QString customName = ini.value("instance/name").toString().trimmed();
        const bool favorite = ini.value("instance/favorite", false).toBool();
        const QString externalRunDir = ini.value("external/runDir").toString();
        const bool external = !externalRunDir.isEmpty();
        QString versionSourceDir = ini.value("external/versionSource").toString();
        if (versionSourceDir.endsWith(".json", Qt::CaseInsensitive)) versionSourceDir = QFileInfo(versionSourceDir).absolutePath();
        const QString localDir = AppPaths::versionsDir() + "/" + id;
        const auto icon = instanceicon::resolve(id, localDir, external ? versionSourceDir : QString(), raw, json);
        const QString folderPath = external ? externalRunDir : AppPaths::versionsDir();
        const QString folderName = external ? (QFileInfo(folderPath).fileName().isEmpty() ? folderPath : QFileInfo(folderPath).fileName())
                                            : QStringLiteral("默认版本目录");
        list.push_back(QVariantMap{
            {"id", id},
            {"name", customName.isEmpty() ? id : customName},
            {"type", raw.value("type").toString("release")},
            {"mainClass", json.value("mainClass").toString()},
            {"inheritsFrom", raw.value("inheritsFrom").toString()},
            {"external", external},
            {"favorite", favorite},
            {"icon", icon.source},
            {"iconKey", icon.key},
            {"iconCustom", icon.custom},
            {"folder", folderPath},
            {"folderName", folderName}
        });
    }
    // 收藏的实例置顶，其余保持名称顺序
    std::stable_sort(list.begin(), list.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("favorite").toBool() && !b.toMap().value("favorite").toBool();
    });
    m_installed = list;
    emit installedChanged();
}

bool VersionRepository::rulesAllow(const QJsonArray& rules) {
    return LaunchRules::allow(rules);
}

bool VersionRepository::verifyFile(const QString& path, const QString& sha1) {
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return false;
    if (sha1.isEmpty()) return file.size() > 0;
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1).toHex() == sha1.toLower();
}

void VersionRepository::resetTaskState() {
    if (m_forgeProcess) {
        m_forgeProcess->disconnect(this);
        m_forgeProcess->kill();
        m_forgeProcess->deleteLater();
        m_forgeProcess = nullptr;
    }
    m_queue.clear();
    m_installId.clear();
    m_installType.clear();
    m_loaderKind.clear();
    m_loaderGame.clear();
    m_loaderVersion.clear();
    m_forgeInstallerPath.clear();
    m_forgeMetaDir.clear();
    m_forgeExpectedId.clear();
    m_forgeVersion.clear();
    m_forgeFresh = false;
    m_forgeBuffer.clear();
    m_forgeTail.clear();
    m_replaceExisting = false;
    m_cancelling = false;
    m_nextIndex = 0;
    m_activeFiles = 0;
    m_completedFiles = 0;
    m_totalFiles = 0;
    m_progress = 0;
    setPaused(false);
    setStage(Stage::Idle);
    setStats(0, 0);
    setProgress(0);
}

void VersionRepository::installVersion(const QString& id, const QString& url, const QString& type) {
    if (m_busy) {
        emit installFinished(false, "已有下载或安装任务正在运行");
        return;
    }
    m_lastInstallKind = "version";
    m_lastInstallId = id;
    m_lastInstallUrl = url;
    m_lastInstallType = type;
    resetTaskState();
    ++m_generation;
    m_installId = id;
    m_installType = type;
    m_replaceExisting = isInstalledOnDisk(id);
    setBusy(true);
    setStage(Stage::Preparing);
    m_sessionBytes = 0;
    m_speedMark = 0;
    m_speedClock.restart();
    m_speedTimer.start();
    setSpeed("0 B/s");
    setStatus("准备安装 " + id + "：正在测试下载源…");
    probeSources([this, id, url]() {
        if (!m_busy || m_cancelling || m_paused) return;
        fetchVersionJson(url);
    });
}

bool VersionRepository::retryLastInstall() {
    if (m_busy || m_lastInstallKind.isEmpty()) return false;
    if (m_lastInstallKind == "version") {
        installVersion(m_lastInstallId, m_lastInstallUrl, m_lastInstallType);
        return true;
    }
    if (m_lastInstallKind == "loader") {
        installLoader(m_lastInstallId, m_lastLoaderKind, m_lastLoaderVersion);
        return true;
    }
    return false;
}

void VersionRepository::fetchVersionJson(const QString& url) {
    setStatus("正在读取 " + m_installId + " 的版本信息…");
    fetch(orderedCandidates(url), 0, [this](const QByteArray& data, const QString& error) {
        if (!m_busy || m_cancelling || m_paused) return;
        if (!error.isEmpty()) {
            finishInstall(false, "版本信息下载失败：" + error);
            return;
        }
        const auto document = QJsonDocument::fromJson(data);
        if (!document.isObject()) {
            finishInstall(false, "版本 JSON 格式错误");
            return;
        }
        const auto json = document.object();
        if (json.contains("inheritsFrom")) {
            finishInstall(false, "该版本依赖父版本 " + json.value("inheritsFrom").toString()
                                     + "，请使用“安装加载器”或先安装对应原版");
            return;
        }
        const QString id = m_installId;
        const QString dir = AppPaths::versionsDir() + "/" + id;
        QDir().mkpath(dir);
        QSaveFile file(dir + "/" + id + ".json");
        if (!file.open(QIODevice::WriteOnly)) {
            finishInstall(false, writeError("无法写入版本目录", dir, file.errorString()));
            return;
        }
        file.write(data);
        if (!file.commit()) {
            finishInstall(false, writeError("版本 JSON 保存失败", dir + "/" + id + ".json", file.errorString()));
            return;
        }
        prepareDownloads(json);
    });
}

void VersionRepository::prepareDownloads(const QJsonObject& json) {
    const auto add = [this](const QJsonObject& download, const QString& path, bool native = false) {
        if (download.isEmpty() || path.isEmpty()) return;
        DownloadItem item;
        item.path = path;
        item.sha1 = download.value("sha1").toString();
        item.size = static_cast<qint64>(download.value("size").toDouble());
        item.native = native;
        item.urls = orderedCandidates(download.value("url").toString());
        if (!item.urls.isEmpty()) m_queue.push_back(item);
    };

    const auto client = json.value("downloads").toObject().value("client").toObject();
    add(client, AppPaths::versionsDir() + "/" + m_installId + "/" + m_installId + ".jar");

    for (const auto& value : json.value("libraries").toArray()) {
        const auto library = value.toObject();
        if (!rulesAllow(library.value("rules").toArray())) continue;
        const auto downloads = library.value("downloads").toObject();
        const auto artifact = downloads.value("artifact").toObject();
        add(artifact, AppPaths::librariesDir() + "/" + artifact.value("path").toString());
        const auto native = LaunchRules::nativeDownload(library);
        add(native, AppPaths::librariesDir() + "/" + native.value("path").toString(), true);
    }

    const auto assetIndex = json.value("assetIndex").toObject();
    if (assetIndex.isEmpty()) {
        beginDownloadQueue();
        return;
    }
    setStatus("正在获取资源索引…");
    fetch(orderedCandidates(assetIndex.value("url").toString()), 0, [this, assetIndex](const QByteArray& data, const QString& error) {
        if (!m_busy || m_cancelling || m_paused) return;
        if (!error.isEmpty()) {
            finishInstall(false, "资源索引下载失败：" + error);
            return;
        }
        const QString id = assetIndex.value("id").toString();
        const QString path = AppPaths::assetsDir() + "/indexes/" + id + ".json";
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            finishInstall(false, writeError("无法保存资源索引", path, file.errorString()));
            return;
        }
        file.write(data);
        if (!file.commit()) {
            finishInstall(false, writeError("资源索引保存失败", path, file.errorString()));
            return;
        }
        prepareAssets(QJsonDocument::fromJson(data).object());
    });
}

void VersionRepository::prepareAssets(const QJsonObject& indexJson) {
    const auto objects = indexJson.value("objects").toObject();
    m_queue.reserve(m_queue.size() + objects.size());
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto object = it.value().toObject();
        const auto hash = object.value("hash").toString();
        if (hash.size() < 2) continue;
        const QString relative = hash.left(2) + "/" + hash;
        DownloadItem item;
        item.path = AppPaths::assetsDir() + "/objects/" + relative;
        item.sha1 = hash;
        item.size = static_cast<qint64>(object.value("size").toDouble());
        item.urls = orderedCandidates("https://resources.download.minecraft.net/" + relative);
        m_queue.push_back(item);
    }
    beginDownloadQueue();
}

void VersionRepository::beginDownloadQueue() {
    setStats(0, m_queue.size());
    updateProgress();
    setStage(Stage::Downloading);
    m_nextIndex = 0;
    m_activeFiles = 0;
    setStatus("准备下载 " + QString::number(m_queue.size()) + " 个文件…");
    pump();
}

// ---------------------------------------------------------------------------
// 版本详情页：探测各加载器对该游戏版本的可用性（仅查询，不启动安装）
// ---------------------------------------------------------------------------

void VersionRepository::probeRequest(const QStringList& urls, int index,
                                    const std::function<void(const QByteArray&, const QString&)>& done) {
    if (index >= urls.size()) {
        done({}, "所有下载源均不可用");
        return;
    }
    QNetworkRequest request{QUrl(urls[index])};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(8000);
    auto* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, urls, index, done]() {
        const auto data = reply->readAll();
        const auto error = reply->error();
        reply->deleteLater();
        if (error != QNetworkReply::NoError || data.isEmpty()) {
            probeRequest(urls, index + 1, done);
            return;
        }
        done(data, {});
    });
}

void VersionRepository::probeLoaders(const QString& gameVersion) {
    const QString game = gameVersion.trimmed();
    if (game.isEmpty()) return;
    ++m_probeGeneration;
    const int generation = m_probeGeneration;
    m_loaderAvailability = QVariantMap{
        {"game", game}, {"fabric", ""}, {"quilt", ""}, {"forge", ""}, {"neoforge", ""}, {"optifine", "none"}};
    m_loaderProbeBusy = true;
    m_probePending = 4;
    emit loaderAvailabilityChanged();

    auto finishOne = [this, generation](const QString& key, const QString& value) {
        if (generation != m_probeGeneration) return;
        if (m_loaderAvailability.value("game").toString().isEmpty()) return;
        m_loaderAvailability.insert(key, value);
        if (m_probePending > 0) --m_probePending;
        if (m_probePending == 0) m_loaderProbeBusy = false;
        emit loaderAvailabilityChanged();
    };

    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(game));
    const auto parseLoaderList = [finishOne](const QString& key, const QByteArray& data, const QString& error) {
        if (!error.isEmpty()) {
            finishOne(key, "error");
            return;
        }
        const auto list = QJsonDocument::fromJson(data).array();
        const QString version = list.isEmpty()
            ? QString()
            : list.first().toObject().value("loader").toObject().value("version").toString();
        finishOne(key, version.isEmpty() ? QStringLiteral("none") : version);
    };

    probeRequest({"https://meta.fabricmc.net/v2/versions/loader/" + encoded}, 0,
                 [finishOne, parseLoaderList](const QByteArray& data, const QString& error) {
                     parseLoaderList("fabric", data, error);
                 });
    probeRequest({"https://meta.quiltmc.org/v3/versions/loader/" + encoded}, 0,
                 [finishOne, parseLoaderList](const QByteArray& data, const QString& error) {
                     parseLoaderList("quilt", data, error);
                 });
    probeRequest({"https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json"}, 0,
                 [finishOne, game](const QByteArray& data, const QString& error) {
                     if (!error.isEmpty()) {
                         finishOne("forge", "error");
                         return;
                     }
                     const auto promos = QJsonDocument::fromJson(data).object().value("promos").toObject();
                     QString version = promos.value(game + "-recommended").toString();
                     if (version.isEmpty()) version = promos.value(game + "-latest").toString();
                     finishOne("forge", version.isEmpty() ? QStringLiteral("none") : version);
                 });
    const QString metadataUrl = QString::fromStdString(itsl3::NeoForgeCatalog::metadataUrl(game.toStdString()));
    QStringList urls;
    for (const auto& candidate : itsl3::DownloadSource::candidates(metadataUrl.toStdString(), m_sourceMode)) {
        urls.push_back(QString::fromStdString(candidate));
    }
    probeRequest(urls, 0, [finishOne, game](const QByteArray& data, const QString& error) {
        if (!error.isEmpty()) {
            finishOne("neoforge", "error");
            return;
        }
        const auto versions = itsl3::NeoForgeCatalog::parseMetadata(data.toStdString());
        const std::string version = itsl3::NeoForgeCatalog::selectVersion(game.toStdString(), versions);
        finishOne("neoforge", version.empty() ? QStringLiteral("none") : QString::fromStdString(version));
    });
}

// ---------------------------------------------------------------------------
// 加载器安装（Fabric / Quilt）：元数据 -> profile JSON -> 仅下载新增库
// ---------------------------------------------------------------------------

void VersionRepository::installLoader(const QString& gameVersion, const QString& loader, const QString& loaderVersion) {
    if (m_busy) {
        emit installFinished(false, "已有下载或安装任务正在运行");
        return;
    }
    const QString kind = loader.trimmed().toLower();
    if (kind != "fabric" && kind != "quilt" && kind != "forge" && kind != "neoforge") {
        emit installFinished(false, "当前支持 Fabric、Quilt、Forge 与 NeoForge 一键安装");
        return;
    }
    const QString game = gameVersion.trimmed();
    if (game.isEmpty()) {
        emit installFinished(false, "请填写已安装的原版版本号");
        return;
    }
    if (!isInstalledOnDisk(game)) {
        emit installFinished(false, "请先安装原版 " + game + "，再安装 " + kind + " 加载器");
        return;
    }
    m_lastInstallKind = "loader";
    m_lastInstallId = game;
    m_lastLoaderKind = kind;
    m_lastLoaderVersion = loaderVersion.trimmed();
    resetTaskState();
    ++m_generation;
    m_loaderKind = kind;
    m_loaderGame = game;
    m_loaderVersion = loaderVersion.trimmed();
    m_installId = game;
    setBusy(true);
    setStage(Stage::Preparing);
    m_sessionBytes = 0;
    m_speedMark = 0;
    m_speedClock.restart();
    m_speedTimer.start();
    setSpeed("0 B/s");
    setStatus("准备安装 " + kind + "：" + "正在测试下载源…");
    probeSources([this]() {
        if (!m_busy || m_cancelling || m_paused) return;
        if (m_loaderKind == "forge") fetchForgePromotions();
        else if (m_loaderKind == "neoforge") fetchNeoForgeMetadata();
        else fetchLoaderProfile();
    });
}

// ---------------------------------------------------------------------------
// NeoForge：Maven 元数据选版本 -> 下载安装器 -> 预下载安装器依赖库 -> Java 安装
// ---------------------------------------------------------------------------

void VersionRepository::fetchNeoForgeMetadata() {
    const QString game = m_loaderGame;
    setStatus("正在获取 NeoForge 版本列表…");
    const QString metadataUrl = QString::fromStdString(itsl3::NeoForgeCatalog::metadataUrl(game.toStdString()));
    fetch(orderedCandidates(metadataUrl), 0, [this, game](const QByteArray& data, const QString& error) {
        if (!m_busy || m_cancelling || m_paused) return;
        if (!error.isEmpty()) {
            finishInstall(false, "NeoForge 版本列表获取失败：" + error);
            return;
        }
        const auto versions = itsl3::NeoForgeCatalog::parseMetadata(data.toStdString());
        const QString requested = m_loaderVersion;
        const std::string selected = itsl3::NeoForgeCatalog::selectVersion(
            game.toStdString(), versions, requested.toStdString());
        if (selected.empty()) {
            finishInstall(false, requested.isEmpty()
                                     ? QString("未找到适用于 %1 的 NeoForge 版本（支持 Minecraft 1.20.1 及以上）").arg(game)
                                     : QString("未找到适用于 %1 的 NeoForge 版本 %2").arg(game, requested));
            return;
        }
        const std::string fileVersion = itsl3::NeoForgeCatalog::installerFileVersion(game.toStdString(), selected);
        m_loaderVersion = QString::fromStdString(selected);
        m_forgeVersion = m_loaderVersion;
        m_forgeExpectedId.clear();
        m_forgeMetaDir.clear();
        // 安装器要求数据目录存在 launcher_profiles.json
        const QString profiles = AppPaths::dataRoot() + "/launcher_profiles.json";
        if (!QFile::exists(profiles)) {
            QSaveFile file(profiles);
            if (file.open(QIODevice::WriteOnly)) {
                file.write("{\"profiles\":{}}");
                file.commit();
            }
        }
        const QString cacheDir = AppPaths::dataRoot() + "/cache";
        QDir().mkpath(cacheDir);
        m_forgeInstallerPath = cacheDir + "/neoforge-" + QString::fromStdString(fileVersion) + "-installer.jar";
        DownloadItem item;
        item.path = m_forgeInstallerPath;
        item.urls = orderedCandidates(QString::fromStdString(
            itsl3::NeoForgeCatalog::installerUrl(game.toStdString(), selected)));
        m_queue.clear();
        m_queue.push_back(item);
        m_forgeBuffer.clear();
        m_forgeTail.clear();
        setStatus("正在下载 NeoForge " + m_forgeVersion + " 安装器…");
        beginDownloadQueue();
    });
}

void VersionRepository::prepareNeoForgeInstall() {
    if (!m_busy || m_cancelling || m_paused) return;
    setStage(Stage::Preparing);
    setStatus("正在准备 NeoForge 依赖库…");
    if (!QFile::exists(m_forgeInstallerPath)) {
        finishInstall(false, "NeoForge 安装器文件不存在，请重试");
        return;
    }
    const QString metaDir = m_forgeInstallerPath + "-meta";
    QDir(metaDir).removeRecursively();
    QDir().mkpath(metaDir);
    std::string zipError;
    if (!itsl3::ZipArchive::extractEntry(m_forgeInstallerPath.toStdString(), "install_profile.json",
                                         metaDir.toStdString(), &zipError)
        || !itsl3::ZipArchive::extractEntry(m_forgeInstallerPath.toStdString(), "version.json",
                                            metaDir.toStdString(), &zipError)) {
        finishInstall(false, "NeoForge 安装器内容不完整：" + QString::fromStdString(zipError));
        return;
    }
    QFile profileFile(metaDir + "/install_profile.json");
    QFile versionFile(metaDir + "/version.json");
    if (!profileFile.open(QIODevice::ReadOnly) || !versionFile.open(QIODevice::ReadOnly)) {
        finishInstall(false, "NeoForge 安装器配置读取失败");
        return;
    }
    const auto profileDoc = QJsonDocument::fromJson(profileFile.readAll());
    const auto versionDoc = QJsonDocument::fromJson(versionFile.readAll());
    if (!profileDoc.isObject() || !versionDoc.isObject()) {
        finishInstall(false, "NeoForge 安装器配置格式错误");
        return;
    }
    const auto versionObj = versionDoc.object();
    const QString installId = versionObj.value("id").toString();
    const QString profileVersion = profileDoc.object().value("version").toString();
    if (installId.isEmpty() || (profileVersion.isEmpty() == false && profileVersion != installId)) {
        finishInstall(false, "NeoForge 安装器版本配置异常");
        return;
    }
    m_forgeExpectedId = installId;
    m_installId = installId;
    m_installType = versionObj.value("type").toString("release");
    m_forgeFresh = !QFile::exists(AppPaths::versionsDir() + "/" + installId + "/" + installId + ".json");
    m_forgeMetaDir = metaDir;

    // 先通过启动器自己的多源下载队列预取安装器所需库，安装器运行时即可复用本地文件
    m_queue.clear();
    QSet<QString> seenPaths;
    const auto collect = [this, &seenPaths](const QJsonArray& libraries) {
        for (const auto& value : libraries) {
            const auto artifact = value.toObject().value("downloads").toObject().value("artifact").toObject();
            const QString relative = artifact.value("path").toString();
            const QString url = artifact.value("url").toString();
            if (relative.isEmpty() || url.isEmpty() || seenPaths.contains(relative)) continue;
            if (!itsl3::ZipArchive::isSafeEntryName(relative.toStdString())) continue;
            seenPaths.insert(relative);
            DownloadItem item;
            item.path = AppPaths::librariesDir() + "/" + relative;
            item.sha1 = artifact.value("sha1").toString();
            item.size = static_cast<qint64>(artifact.value("size").toDouble());
            item.urls = orderedCandidates(url);
            m_queue.push_back(item);
        }
    };
    collect(profileDoc.object().value("libraries").toArray());
    collect(versionObj.value("libraries").toArray());
    if (m_queue.isEmpty()) {
        finishInstall(false, "NeoForge 安装器配置中没有可下载的依赖库");
        return;
    }
    m_forgeBuffer.clear();
    m_forgeTail.clear();
    setStatus("正在下载 NeoForge 依赖库…");
    beginDownloadQueue();
}

// ---------------------------------------------------------------------------
// Forge：pomotions 查推荐版本 -> 下载官方安装器 -> Java 无界面安装到数据目录
// ---------------------------------------------------------------------------

void VersionRepository::fetchForgePromotions() {
    const QString game = m_loaderGame;
    setStatus("正在获取 Forge 版本列表…");
    fetch({"https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json"}, 0,
          [this, game](const QByteArray& data, const QString& error) {
        if (!m_busy || m_cancelling || m_paused) return;
        if (!error.isEmpty()) {
            finishInstall(false, "Forge 版本列表获取失败：" + error);
            return;
        }
        const auto promos = QJsonDocument::fromJson(data).object().value("promos").toObject();
        QString promo = m_loaderVersion;
        if (promo.isEmpty()) promo = promos.value(game + "-recommended").toString();
        if (promo.isEmpty()) promo = promos.value(game + "-latest").toString();
        if (promo.isEmpty()) {
            finishInstall(false, QString("未找到适用于 %1 的 Forge 版本").arg(game));
            return;
        }
        const QString fileVersion = game + "-" + promo;
        m_forgeVersion = promo;
        m_forgeExpectedId = game + "-forge-" + promo;
        m_installId = m_forgeExpectedId;
        m_installType = "release";
        const QString versionJson = AppPaths::versionsDir() + "/" + m_forgeExpectedId + "/" + m_forgeExpectedId + ".json";
        m_forgeFresh = !QFile::exists(versionJson);
        // Forge 官方安装器要求数据目录存在 launcher_profiles.json
        const QString profiles = AppPaths::dataRoot() + "/launcher_profiles.json";
        if (!QFile::exists(profiles)) {
            QSaveFile file(profiles);
            if (file.open(QIODevice::WriteOnly)) {
                file.write("{\"profiles\":{}}");
                file.commit();
            }
        }
        const QString cacheDir = AppPaths::dataRoot() + "/cache";
        QDir().mkpath(cacheDir);
        m_forgeInstallerPath = cacheDir + "/forge-" + fileVersion + "-installer.jar";
        const QString official = "https://maven.minecraftforge.net/net/minecraftforge/forge/" + fileVersion
                                 + "/forge-" + fileVersion + "-installer.jar";
        DownloadItem item;
        item.path = m_forgeInstallerPath;
        item.urls = orderedCandidates(official);
        m_queue.clear();
        m_queue.push_back(item);
        m_forgeBuffer.clear();
        m_forgeTail.clear();
        setStatus("正在下载 Forge " + promo + " 安装器…");
        beginDownloadQueue();
    });
}

QString VersionRepository::resolveJavaPath() const {
    const QSettings settings(AppPaths::settingsFile(), QSettings::IniFormat);
    const QString configured = settings.value("launch/javaPath").toString().trimmed();
    if (!configured.isEmpty() && QFile::exists(configured)) return configured;
    const QString exe = QSysInfo::kernelType() == "winnt" ? QString("java.exe") : QString("java");
    const int feature = itsl3::NeoForgeCatalog::requiredJavaMajor(m_loaderGame.toStdString());
    const QString runtime = AppPaths::runtimesDir() + "/java-" + QString::number(feature) + "/bin/" + exe;
    if (QFile::exists(runtime)) return runtime;
    const QString onPath = QStandardPaths::findExecutable("java");
    if (!onPath.isEmpty()) return onPath;
    const QString javaHome = qEnvironmentVariable("JAVA_HOME");
    if (!javaHome.isEmpty()) {
        for (const QString& relative : {"/bin/java", "/bin/java.exe"}) {
            if (QFile::exists(javaHome + relative)) return javaHome + relative;
        }
    }
    return {};
}

void VersionRepository::runForgeInstaller() {
    if (!m_busy || m_cancelling || m_paused) return;
    setStage(Stage::Extracting);
    const QString label = loaderLabel(m_loaderKind);
    const QString java = resolveJavaPath();
    if (java.isEmpty()) {
        finishInstall(false, "未找到 Java，请先在设置页指定 Java 路径后再安装 " + label);
        return;
    }
    if (!QFile::exists(m_forgeInstallerPath)) {
        finishInstall(false, label + " 安装器文件不存在，请重试");
        return;
    }
    QFile::remove(m_forgeInstallerPath + ".log");
    setProgress(0);
    setStatus("正在运行 " + label + " 安装器…");
    m_forgeBuffer.clear();
    m_forgeTail.clear();
    m_forgeProcess = new QProcess(this);
    m_forgeProcess->setWorkingDirectory(QFileInfo(m_forgeInstallerPath).absolutePath());
    m_forgeProcess->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_forgeProcess, &QProcess::readyReadStandardOutput, this, &VersionRepository::appendForgeOutput);
    connect(m_forgeProcess, &QProcess::errorOccurred, this, [this, label](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_forgeProcess) return;
        auto* process = m_forgeProcess;
        m_forgeProcess = nullptr;
        const QString detail = process->errorString();
        process->deleteLater();
        m_cancelling = false;
        finishInstall(false, "无法启动 Java 运行 " + label + " 安装器：" + detail);
    });
    connect(m_forgeProcess, &QProcess::finished, this, [this, label](int exitCode, QProcess::ExitStatus status) {
        appendForgeOutput();
        auto* process = m_forgeProcess;
        m_forgeProcess = nullptr;
        if (process) process->deleteLater();
        const QString id = m_installId;
        if (m_cancelling) {
            QFile::remove(m_forgeInstallerPath);
            QFile::remove(m_forgeInstallerPath + ".log");
            if (!m_forgeMetaDir.isEmpty()) QDir(m_forgeMetaDir).removeRecursively();
            m_forgeMetaDir.clear();
            if (m_forgeFresh) QDir(AppPaths::versionsDir() + "/" + id).removeRecursively();
            m_cancelling = false;
            refreshInstalled();
            finishInstall(false, "已取消安装：" + id);
            return;
        }
        if (status == QProcess::NormalExit && exitCode == 0
            && QFile::exists(AppPaths::versionsDir() + "/" + id + "/" + id + ".json")) {
            QFile::remove(m_forgeInstallerPath);
            QFile::remove(m_forgeInstallerPath + ".log");
            if (!m_forgeMetaDir.isEmpty()) QDir(m_forgeMetaDir).removeRecursively();
            m_forgeMetaDir.clear();
            refreshInstalled();
            finishInstall(true, id + " 安装完成（" + label + " " + m_forgeVersion + "）");
            return;
        }
        QString detail;
        for (const auto& line : m_forgeTail) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty()) detail += trimmed + "\n";
        }
        if (!m_forgeMetaDir.isEmpty()) QDir(m_forgeMetaDir).removeRecursively();
        m_forgeMetaDir.clear();
        finishInstall(false, label + " 安装器执行失败（退出码 " + QString::number(exitCode) + "）"
                             + (detail.isEmpty() ? QString() : "\n" + detail));
    });
    m_forgeProcess->start(java, {"-jar", m_forgeInstallerPath, "--installClient", AppPaths::dataRoot()});
}

void VersionRepository::appendForgeOutput() {
    if (!m_forgeProcess) return;
    const QString label = loaderLabel(m_loaderKind);
    m_forgeBuffer.append(m_forgeProcess->readAllStandardOutput());
    int newline = -1;
    while ((newline = m_forgeBuffer.indexOf('\n')) >= 0) {
        QString line = QString::fromLocal8Bit(m_forgeBuffer.left(newline));
        m_forgeBuffer.remove(0, newline + 1);
        line.remove('\r');
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;
        m_forgeTail << trimmed;
        while (m_forgeTail.size() > 8) m_forgeTail.removeFirst();
        if (trimmed.contains("Extracting json")) {
            setProgress(8);
            setStatus(label + "：解析版本配置…");
        } else if (trimmed.contains("Downloading libraries")) {
            setProgress(14);
            setStatus(label + "：下载依赖库…");
        } else if (trimmed.contains("Download completed: Checksum validated")) {
            setProgress(qMin(42, m_progress + 1));
        } else if (trimmed.contains("Building Processors")) {
            setProgress(45);
            setStatus(label + "：准备处理器…");
        } else if (trimmed.contains("Injecting profile")) {
            setProgress(92);
            setStatus(label + "：写入版本配置…");
        } else if (trimmed.contains("Successfully installed")) {
            setProgress(99);
            setStatus(label + "：安装完成，正在收尾…");
        }
    }
}

void VersionRepository::fetchLoaderProfile() {
    const QString kind = m_loaderKind;
    const QString game = m_loaderGame;
    const QString base = kind == "fabric" ? "https://meta.fabricmc.net/v2/versions/loader/"
                                          : "https://meta.quiltmc.org/v3/versions/loader/";
    setStatus("正在获取 " + kind + " 加载器版本列表…");
    fetch({base + game}, 0, [this, base, game](const QByteArray& data, const QString& error) {
        if (!m_busy || m_cancelling || m_paused) return;
        if (!error.isEmpty()) {
            finishInstall(false, "加载器版本列表获取失败：" + error);
            return;
        }
        const auto list = QJsonDocument::fromJson(data).array();
        QString loaderVersion = m_loaderVersion;
        for (const auto& value : list) {
            const auto loader = value.toObject().value("loader").toObject();
            const QString version = loader.value("version").toString();
            if (version.isEmpty()) continue;
            if (!m_loaderVersion.isEmpty()) {
                if (version == m_loaderVersion) break;
                continue;
            }
            if (loaderVersion.isEmpty()) loaderVersion = version;
            if (loader.value("stable").toBool(false)) {
                loaderVersion = version;
                break;
            }
        }
        if (loaderVersion.isEmpty()) {
            finishInstall(false, QString("未找到适用于 %1 的 %2 加载器版本").arg(game, m_loaderKind));
            return;
        }
        setStatus("正在获取 " + m_loaderKind + " " + loaderVersion + " 的版本配置…");
        fetch({base + game + "/" + loaderVersion + "/profile/json"}, 0,
              [this](const QByteArray& profileData, const QString& profileError) {
            if (!m_busy || m_cancelling || m_paused) return;
            if (!profileError.isEmpty()) {
                finishInstall(false, "加载器配置获取失败：" + profileError);
                return;
            }
            const auto document = QJsonDocument::fromJson(profileData);
            if (!document.isObject()) {
                finishInstall(false, "加载器配置格式错误");
                return;
            }
            const auto profile = document.object();
            const QString id = profile.value("id").toString();
            if (id.isEmpty() || profile.value("inheritsFrom").toString() != m_loaderGame) {
                finishInstall(false, "加载器配置与目标游戏版本不匹配");
                return;
            }
            const QString dir = AppPaths::versionsDir() + "/" + id;
            QDir().mkpath(dir);
            QSaveFile file(dir + "/" + id + ".json");
            if (!file.open(QIODevice::WriteOnly)) {
                finishInstall(false, writeError("无法写入版本目录", dir, file.errorString()));
                return;
            }
            file.write(profileData);
            if (!file.commit()) {
                finishInstall(false, writeError("加载器版本 JSON 保存失败", dir + "/" + id + ".json", file.errorString()));
                return;
            }
            m_installId = id;
            m_installType = profile.value("type").toString("release");
            m_queue.clear();
            for (const auto& value : profile.value("libraries").toArray()) {
                const auto library = value.toObject();
                const QString relative = VersionJson::mavenPath(library.value("name").toString());
                if (relative.isEmpty()) continue;
                DownloadItem item;
                item.path = AppPaths::librariesDir() + "/" + relative;
                item.sha1 = library.value("sha1").toString();
                item.size = static_cast<qint64>(library.value("size").toDouble());
                QString baseUrl = library.value("url").toString("https://libraries.minecraft.net/");
                if (!baseUrl.endsWith('/')) baseUrl += '/';
                item.urls << baseUrl + relative;
                if (m_sourceMode != itsl3::SourceMode::OfficialOnly) {
                    const QString mirror = QString::fromStdString(
                        itsl3::DownloadSource::mirrorUrl(item.urls.first().toStdString()));
                    if (mirror != item.urls.first()) item.urls << mirror;
                }
                m_queue.push_back(item);
            }
            if (m_queue.isEmpty()) {
                finishInstall(false, "加载器配置中没有可下载的库文件");
                return;
            }
            beginDownloadQueue();
        });
    });
}

// ---------------------------------------------------------------------------
// 下载调度（借鉴 PCL2：文件级并发 + 大文件分片 + 失败降级 + 断点续传 + 换源）
// ---------------------------------------------------------------------------

void VersionRepository::pump() {
    if (!m_busy || m_paused || m_cancelling || m_pumping) return;
    m_pumping = true;
    while (m_activeFiles < m_parallelFiles && m_nextIndex < m_queue.size()) {
        if (!m_busy || m_paused || m_cancelling) {
            m_pumping = false;
            return;
        }
        const int index = m_nextIndex++;
        auto& item = m_queue[index];
        if (item.done) continue;
        if (verifyFile(item.path, item.sha1)) {
            // 已存在且 SHA1 校验通过：直接复用，不占用并发槽位
            item.done = true;
            setStats(m_completedFiles + 1, m_totalFiles);
            continue;
        }
        ++m_activeFiles;
        const int generation = m_generation;
        if (itsl3::DownloadScheduler::allowMultiThread(item.attempts) && !item.resumeFromPart
            && item.size > 0 && m_shardCount > 1) {
            startSharded(index, generation);
        } else {
            startSingle(index, generation);
        }
    }
    m_pumping = false;
    updateProgress();
    if (!m_busy || m_paused || m_cancelling) return;
    if (m_nextIndex >= m_queue.size() && m_activeFiles == 0) {
        finalizeInstall();
    }
}

void VersionRepository::startSharded(int index, int generation) {
    if (generation != m_generation) return;
    auto& item = m_queue[index];
    const auto ranges = itsl3::DownloadScheduler::splitRanges(item.size, kMinPartSize, m_shardCount);
    if (ranges.size() <= 1 || item.nextUrl >= item.urls.size()) {
        startSingle(index, generation);
        return;
    }
    const QString url = item.urls[item.nextUrl];
    const QString partPath = item.path + ".itsl3-part";
    QDir().mkpath(QFileInfo(item.path).absolutePath());
    QFile::remove(partPath);
    auto* file = new QFile(partPath);
    if (!file->open(QIODevice::ReadWrite) || !file->resize(item.size)) {
        file->close();
        delete file;
        startSingle(index, generation);
        return;
    }

    auto ctx = QSharedPointer<ShardContext>::create();
    ctx->generation = generation;
    ctx->fileIndex = index;
    ctx->partPath = partPath;
    ctx->file = file;
    ctx->remaining = ranges.size();
    for (const auto& range : ranges) {
        ShardContext::State state;
        state.start = range.start;
        state.end = range.end;
        ctx->states.append(state);
        ctx->replies.append(nullptr);
    }

    for (int i = 0; i < ranges.size(); ++i) {
        if (generation != m_generation) {
            // 分片尚未全部发出就已被暂停/取消：回收已建立的分片与临时文件句柄
            ctx->aborted = true;
            ctx->allOk = false;
            for (auto* other : ctx->replies) {
                if (other) other->abort();
            }
            ctx->settled = true;
            if (ctx->file) {
                ctx->file->close();
                delete ctx->file;
                ctx->file = nullptr;
            }
            return;
        }
        const qint64 length = ranges[i].end - ranges[i].start + 1;
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
        request.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(ranges[i].start) + "-"
                                          + QByteArray::number(ranges[i].end));
        request.setTransferTimeout(30000);
        QNetworkReply* reply = track(m_network.get(request));
        ctx->replies[i] = reply;

        connect(reply, &QNetworkReply::readyRead, this, [this, reply, ctx, i, generation]() {
            if (generation != m_generation || !ctx->file) return;
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code != 206) {
                // 服务器没有按 Range 分段返回：放弃多线程，统一降级单线程
                if (!ctx->aborted) {
                    ctx->aborted = true;
                    ctx->allOk = false;
                    for (auto* other : ctx->replies) {
                        if (other && other != reply) other->abort();
                    }
                }
                reply->abort();
                return;
            }
            const QByteArray chunk = reply->readAll();
            auto& state = ctx->states[i];
            ctx->file->seek(state.start + state.written);
            if (ctx->file->write(chunk) != chunk.size()) {
                // 磁盘写入失败（空间不足/权限/占用）：中断所有分片，按写入错误处理
                ctx->writeFailed = true;
                ctx->allOk = false;
                if (!ctx->aborted) {
                    ctx->aborted = true;
                    for (auto* other : ctx->replies) {
                        if (other && other != reply) other->abort();
                    }
                }
                reply->abort();
                return;
            }
            state.written += chunk.size();
            addTraffic(chunk.size());
        });

        connect(reply, &QNetworkReply::finished, this, [this, reply, ctx, i, length, generation]() {
            release(reply);
            if (ctx->settled) return;
            if (generation != m_generation) {
                // 安装已被暂停/取消/失败：等所有分片回落后再释放临时文件句柄
                if (--ctx->remaining == 0) {
                    ctx->settled = true;
                    if (ctx->file) {
                        ctx->file->close();
                        delete ctx->file;
                        ctx->file = nullptr;
                    }
                }
                return;
            }
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool shardOk = !ctx->aborted && reply->error() == QNetworkReply::NoError &&
                                 code == 206 && ctx->states[i].written == length;
            if (!shardOk) ctx->allOk = false;
            if (--ctx->remaining > 0) return;

            // 所有分片均已结束
            ctx->settled = true;
            ctx->file->close();
            delete ctx->file;
            ctx->file = nullptr;
            if (ctx->fileIndex < 0 || ctx->fileIndex >= m_queue.size()) return;

            if (ctx->writeFailed) {
                QFile::remove(ctx->partPath);
                failInstall(DownloadDiagnosis::describeWrite(m_queue[ctx->fileIndex].path));
                return;
            }
            if (!ctx->allOk || !verifyFile(ctx->partPath, m_queue[ctx->fileIndex].sha1)) {
                QFile::remove(ctx->partPath);
                auto& failedItem = m_queue[ctx->fileIndex];
                if (!ctx->allOk) {
                    failedItem.lastError = "网络错误（分片下载中断）";
                } else {
                    failedItem.lastError = DownloadDiagnosis::describeChecksum(failedItem.path);
                }
                ++failedItem.attempts; // 首次多线程失败 -> 关闭多线程，降级单线程重试
                startSingle(ctx->fileIndex, generation);
                return;
            }
            commitPart(ctx->fileIndex, ctx->partPath, generation);
        });
    }
    setStatus(QString("多线程下载 %1（%2 个分片）")
                  .arg(QFileInfo(item.path).fileName())
                  .arg(ranges.size()));
}

void VersionRepository::startSingle(int index, int generation) {
    if (generation != m_generation) return;
    if (index < 0 || index >= m_queue.size()) return;
    auto& item = m_queue[index];

    if (item.nextUrl >= item.urls.size()) {
        if (item.attempts < kMaxSourceRounds) {
            ++item.attempts;
            item.nextUrl = 0;
            item.resumeFromPart = false;
            const int delay = itsl3::DownloadScheduler::retryDelayMs(item.attempts);
            const QString reason = item.lastError.isEmpty() ? QStringLiteral("网络错误") : item.lastError;
            setStatus(QString("下载失败（%1），%2 秒后重试：%3")
                          .arg(reason)
                          .arg(delay / 1000.0, 0, 'f', 1)
                          .arg(QFileInfo(item.path).fileName()));
            QTimer::singleShot(delay, this, [this, index, generation]() {
                if (m_generation == generation && m_busy && !m_paused && !m_cancelling) startSingle(index, generation);
            });
            return;
        }
        const QString reason = item.lastError.isEmpty() ? QStringLiteral("所有下载源均不可用") : item.lastError;
        failInstall("文件下载失败：" + QFileInfo(item.path).fileName() + "。" + reason);
        return;
    }

    const QString url = item.urls[item.nextUrl++];
    const QString partPath = item.path + ".itsl3-part";
    QDir().mkpath(QFileInfo(item.path).absolutePath());

    // 断点续传：优先复用已下载完成的 .part；未完成的 .part 用 Range 从断点继续
    qint64 offset = 0;
    const QFileInfo partInfo(partPath);
    if (partInfo.exists() && partInfo.size() > 0) {
        if (item.size > 0 && partInfo.size() == item.size && verifyFile(partPath, item.sha1)) {
            QFile::remove(item.path);
            if (QFile::rename(partPath, item.path)) {
                item.resumeFromPart = false;
                completeFile(index);
                return;
            }
            QFile::remove(partPath);
        } else if (item.size <= 0 || partInfo.size() < item.size) {
            offset = partInfo.size();
        } else {
            QFile::remove(partPath);
        }
    }
    item.resumeFromPart = false;

    auto* output = new QFile(partPath);
    bool opened = false;
    if (offset > 0) {
        opened = output->open(QIODevice::ReadWrite) && output->seek(offset);
    } else {
        opened = output->open(QIODevice::WriteOnly | QIODevice::Truncate);
    }
    if (!opened) {
        const QString detail = output->errorString();
        output->deleteLater();
        failInstall(writeError("无法写入", partPath, detail));
        return;
    }

    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    request.setTransferTimeout(30000);
    if (offset > 0) request.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(offset) + "-");

    QNetworkReply* reply = m_network.get(request);
    auto resumed = QSharedPointer<bool>::create(offset > 0);
    auto writeFailed = QSharedPointer<bool>::create(false);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, output, resumed, writeFailed, generation]() {
        if (generation != m_generation || !output) return;
        if (*resumed) {
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (code != 206) {
                // 服务器不支持 Range：回到文件开头重新写入
                output->seek(0);
                output->resize(0);
                *resumed = false;
            }
        }
        const QByteArray chunk = reply->readAll();
        if (output->write(chunk) != chunk.size()) {
            // 磁盘写入失败：中断下载，按写入错误分类处理
            *writeFailed = true;
            reply->abort();
            return;
        }
        addTraffic(chunk.size());
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, output, index, generation, partPath, writeFailed]() {
        release(reply);
        if (generation != m_generation) {
            output->close();
            output->deleteLater();
            return;
        }
        const bool networkOk = reply->error() == QNetworkReply::NoError;
        if (networkOk) {
            // finished 时 reply 缓冲区可能还有尾包，先写完再关闭
            const QByteArray tail = reply->readAll();
            if (!tail.isEmpty() && output->write(tail) != tail.size()) *writeFailed = true;
        }
        output->close();
        output->deleteLater();
        if (index < 0 || index >= m_queue.size()) return;

        if (*writeFailed) {
            QFile::remove(partPath);
            failInstall(DownloadDiagnosis::describeWrite(m_queue[index].path));
            return;
        }
        if (!networkOk) {
            qWarning("itsl3 file download failed: %s", qPrintable(reply->errorString()));
            m_queue[index].lastError = DownloadDiagnosis::describeNetwork(reply->error(), reply->errorString());
            // 保留 .part 供下一次续传，换下一个下载源
            startSingle(index, generation);
            return;
        }
        if (!verifyFile(partPath, m_queue[index].sha1)) {
            QFile::remove(partPath);
            qWarning("itsl3 checksum mismatch: %s", qPrintable(m_queue[index].path));
            m_queue[index].lastError = DownloadDiagnosis::describeChecksum(m_queue[index].path);
            startSingle(index, generation);
            return;
        }
        commitPart(index, partPath, generation);
    });
    // connect 之后再登记并更新状态：即使暂停/取消在状态回调中同步触发，回复也能被正确回收
    track(reply);
    setStatus(QString("下载 %1（%2/%3）")
                  .arg(QFileInfo(item.path).fileName())
                  .arg(m_completedFiles + 1)
                  .arg(m_totalFiles));
}

// 把已通过 SHA-1 校验的 .part 安全落盘：目标文件被占用（Windows 下常见于杀毒软件
// 扫描、资源管理器预览或游戏进程锁定）时不丢弃下载内容，延迟重试替换。
void VersionRepository::commitPart(int index, const QString& partPath, int generation) {
    if (generation != m_generation) {
        QFile::remove(partPath);
        return;
    }
    if (index < 0 || index >= m_queue.size()) return;
    auto& item = m_queue[index];
    const QString finalPath = item.path;

    if (QFileInfo(finalPath).exists()) {
        if (!QFile::remove(finalPath)) {
            if (++item.renameRetries <= 3) {
                const int delay = 2000 * item.renameRetries;
                setStatus(QString("目标文件被占用，%1 秒后自动重试：%2")
                              .arg(delay / 1000)
                              .arg(QFileInfo(finalPath).fileName()));
                QTimer::singleShot(delay, this, [this, index, partPath, generation]() {
                    if (m_generation == generation && m_busy && !m_paused && !m_cancelling) {
                        commitPart(index, partPath, generation);
                    }
                });
                return;
            }
            failInstall(DownloadDiagnosis::describeWrite(finalPath) + "。已保留下载内容（.itsl3-part），重试时无需重新下载");
            return;
        }
    }
    if (!QFile::rename(partPath, finalPath)) {
        const auto kind = DownloadDiagnosis::classifyOsWriteError();
        if (kind == DownloadDiagnosis::Kind::FileLocked && ++item.renameRetries <= 3) {
            const int delay = 2000 * item.renameRetries;
            setStatus(QString("目标文件被占用，%1 秒后自动重试：%2")
                          .arg(delay / 1000)
                          .arg(QFileInfo(finalPath).fileName()));
            QTimer::singleShot(delay, this, [this, index, partPath, generation]() {
                if (m_generation == generation && m_busy && !m_paused && !m_cancelling) {
                    commitPart(index, partPath, generation);
                }
            });
            return;
        }
        QFile::remove(partPath);
        failInstall(DownloadDiagnosis::describeWrite(finalPath));
        return;
    }
    item.renameRetries = 0;
    completeFile(index);
}

void VersionRepository::completeFile(int index) {
    if (!m_busy) return;
    if (index >= 0 && index < m_queue.size()) m_queue[index].done = true;
    --m_activeFiles;
    setStats(m_completedFiles + 1, m_totalFiles);
    updateProgress();
    pump();
}

// ---------------------------------------------------------------------------
// 暂停 / 继续 / 取消
// ---------------------------------------------------------------------------

void VersionRepository::pause() {
    if (!canPause()) return;
    ++m_generation; // 让所有在途回调只做资源回收
    setPaused(true);
    m_resumeWaits = 0;
    abortInflight();
    m_activeFiles = 0;
    m_nextIndex = 0;
    for (auto& item : m_queue) {
        if (item.done) continue;
        item.attempts = 0;
        item.nextUrl = 0;
        item.resumeFromPart = QFile::exists(item.path + ".itsl3-part");
    }
    m_speedTimer.stop();
    setSpeed("0 B/s");
    setStatus(QString("已暂停：已完成 %1 / %2 个文件，继续时从断点恢复")
                  .arg(m_completedFiles)
                  .arg(m_totalFiles));
}

void VersionRepository::resume() {
    if (!m_busy || !m_paused) return;
    if (!m_inflight.isEmpty() && m_resumeWaits < 50) {
        // 等旧请求的回调释放文件句柄后再继续，避免与续传写入竞争
        ++m_resumeWaits;
        QTimer::singleShot(40, this, [this]() {
            if (m_busy && m_paused) resume();
        });
        return;
    }
    m_inflight.clear();
    m_resumeWaits = 0;
    ++m_generation;
    setPaused(false);
    m_activeFiles = 0;
    m_nextIndex = 0;
    m_sessionBytes = 0;
    m_speedMark = 0;
    m_speedClock.restart();
    m_speedTimer.start();
    setStatus("继续安装…");
    pump();
}

void VersionRepository::cancel() {
    if (!m_busy || m_cancelling) return;
    if (m_forgeProcess && m_forgeProcess->state() != QProcess::NotRunning) {
        m_cancelling = true;
        setPaused(false);
        setStage(Stage::Extracting);
        setStatus("正在取消安装…");
        m_forgeProcess->kill();
        return;
    }
    m_cancelling = true;
    ++m_generation;
    setPaused(false);
    abortInflight();
    setStage(Stage::Extracting); // 取消清理期间不允许暂停
    setStatus("正在取消安装…");
    auto ticks = QSharedPointer<int>::create(0);
    auto* timer = new QTimer(this);
    timer->setInterval(30);
    connect(timer, &QTimer::timeout, this, [this, timer, ticks]() {
        if (!m_inflight.isEmpty() && ++(*ticks) < 50) return; // 最多等待约 1.5 秒
        timer->stop();
        timer->deleteLater();
        cleanupCancel();
    });
    timer->start();
}

void VersionRepository::cleanupCancel() {
    const QString id = m_installId;
    for (const auto& item : m_queue) {
        if (!item.done) QFile::remove(item.path + ".itsl3-part");
    }
    if (m_loaderKind.isEmpty()) {
        if (!id.isEmpty() && !m_replaceExisting) {
            // 半成品不留在“已安装”列表里：移除版本 JSON 与客户端 jar
            QDir().mkpath(AppPaths::versionsDir() + "/" + id);
            QFile::remove(AppPaths::versionsDir() + "/" + id + "/" + id + ".json");
            QFile::remove(AppPaths::versionsDir() + "/" + id + "/" + id + ".jar");
        }
    } else if (!id.isEmpty() && id != m_loaderGame && m_loaderKind != "forge" && m_loaderKind != "neoforge") {
        QFile::remove(AppPaths::versionsDir() + "/" + id + "/" + id + ".json");
    }
    if (m_loaderKind == "forge" || m_loaderKind == "neoforge") {
        QFile::remove(m_forgeInstallerPath);
        QFile::remove(m_forgeInstallerPath + ".log");
        QFile::remove(m_forgeInstallerPath + ".itsl3-part");
        if (!m_forgeMetaDir.isEmpty()) QDir(m_forgeMetaDir).removeRecursively();
        m_forgeMetaDir.clear();
        if (m_forgeFresh && !m_forgeExpectedId.isEmpty()) {
            QDir(AppPaths::versionsDir() + "/" + m_forgeExpectedId).removeRecursively();
        }
    }
    m_queue.clear();
    m_nextIndex = 0;
    m_activeFiles = 0;
    m_cancelling = false;
    refreshInstalled();
    finishInstall(false, id.isEmpty() ? "已取消安装" : "已取消安装：" + id);
}

// ---------------------------------------------------------------------------
// 收尾与状态
// ---------------------------------------------------------------------------

void VersionRepository::finalizeInstall() {
    if (!m_busy || m_cancelling || m_paused) return;
    if (m_stage == Stage::Extracting) return;
    if (m_loaderKind == "forge") {
        runForgeInstaller();
        return;
    }
    if (m_loaderKind == "neoforge") {
        if (m_forgeExpectedId.isEmpty()) prepareNeoForgeInstall();
        else runForgeInstaller();
        return;
    }
    setStage(Stage::Extracting);
    setStatus("下载完成，正在解压 natives…");
    const QString natives = AppPaths::versionsDir() + "/" + m_installId + "/natives";
    QDir().mkpath(natives);
    int extracted = 0;
    int archiveFailures = 0;
    bool hasNatives = false;
    for (const auto& item : m_queue) {
        if (!item.native) continue;
        hasNatives = true;
        std::string error;
        const int count = itsl3::ZipArchive::extractAll(item.path.toStdString(), natives.toStdString(), &error);
        if (count < 0) {
            ++archiveFailures;
            qWarning("itsl3 natives archive invalid: %s", error.c_str());
        } else {
            extracted += count;
        }
    }
    refreshInstalled();
    if (!m_loaderKind.isEmpty()) {
        finishInstall(true, m_installId + " 安装完成（" + loaderLabel(m_loaderKind) + " 加载器）");
        return;
    }
    if (hasNatives && archiveFailures > 0 && extracted == 0) {
        finishInstall(false, "natives 解压失败：压缩包无法读取");
        return;
    }
    finishInstall(true, m_installId + " 安装完成"
                            + (extracted > 0 ? QString("（解压 %1 个 natives 文件）").arg(extracted) : QString()));
}

void VersionRepository::failInstall(const QString& message) {
    ++m_generation; // 让仍在途的回调全部失效
    m_queue.clear();
    m_nextIndex = 0;
    m_activeFiles = 0;
    finishInstall(false, message);
}

void VersionRepository::finishInstall(bool success, const QString& message) {
    m_speedTimer.stop();
    setStage(Stage::Idle);
    setPaused(false);
    setBusy(false);
    if (success) m_lastInstalledId = m_installId;
    setProgress(success ? 100 : 0);
    setStatus(message);
    setSpeed("0 B/s");
    if (!success) {
        m_queue.clear();
        m_nextIndex = 0;
        m_activeFiles = 0;
    }
    m_cancelling = false;
    emit installFinished(success, message);
}

bool VersionRepository::setInstanceIcon(const QString& id, const QString& key, const QString& filePath) {
    QString local = filePath;
    if (local.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        local = QUrl(local).toLocalFile();
    }
    QString error;
    const bool ok = instanceicon::setIcon(AppPaths::versionsDir() + "/" + id, key, local, &error);
    if (ok) {
        refreshInstalled();
        setStatus(QStringLiteral("已更新实例图标"));
    } else {
        setStatus(error.isEmpty() ? QStringLiteral("图标设置失败") : error);
    }
    return ok;
}

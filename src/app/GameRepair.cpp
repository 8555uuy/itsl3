#include "GameRepair.h"
#include "AppPaths.h"
#include "DownloadDiagnosis.h"
#include "LaunchRules.h"
#include "VersionJson.h"
#include "itsl3/ZipArchive.h"
#include <QByteArrayView>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QTimer>
#include <QUrl>

namespace {

QString readUserFacingError(const QNetworkReply* reply) {
    if (!reply) return QStringLiteral("网络错误");
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400) return QString("HTTP %1").arg(status);
    return reply->errorString();
}

} // namespace

GameRepair::GameRepair(QObject* parent) : QObject(parent) {}

QString GameRepair::fileSha1(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    char buffer[64 * 1024];
    while (true) {
        const qint64 count = file.read(buffer, sizeof(buffer));
        if (count <= 0) break;
        hash.addData(QByteArrayView(buffer, static_cast<qsizetype>(count)));
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool GameRepair::fileMatches(const QString& path, const QString& sha1, qint64 size) {
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) return false;
    if (size > 0 && info.size() != size) return false;
    if (sha1.isEmpty()) return info.size() > 0;
    return fileSha1(path).compare(sha1, Qt::CaseInsensitive) == 0;
}

QStringList GameRepair::urlsFor(const QString& official) const {
    QStringList result;
    if (official.isEmpty()) return result;
    const auto candidates = itsl3::DownloadSource::candidates(official.toStdString(), m_mode);
    for (const auto& url : candidates) result << QString::fromStdString(url);
    if (result.isEmpty()) result << official;
    return result;
}

void GameRepair::setStatus(const QString& value) {
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

void GameRepair::recordFailure(const QString& detail) {
    ++m_failed;
    if (m_failures.size() < 100) m_failures << detail;
}

void GameRepair::updateStatus() {
    const int total = m_tasks.size();
    const int value = total > 0 ? qBound(0, m_completed * 100 / total, 99) : 0;
    if (value != m_progress) {
        m_progress = value;
        emit progressChanged();
    }
    QString text = QString("正在校验文件 %1 / %2，已修复 %3 个").arg(m_completed).arg(total).arg(m_repaired);
    if (m_failed > 0) text += QString("，失败 %1 个").arg(m_failed);
    setStatus(text);
}

void GameRepair::buildTasks(const QString& versionId, QString* error) {
    const QString versionsRoot = AppPaths::versionsDir();
    QString resolveError;
    const auto resolved = VersionJson::resolve(versionsRoot, versionId, &resolveError);
    if (resolved.isEmpty()) {
        if (error) *error = resolveError.isEmpty() ? QStringLiteral("无法读取版本 JSON，请重新安装该版本") : resolveError;
        return;
    }
    const QString jarId = VersionJson::clientJarId(resolved, versionId);
    const QString jarJsonPath = versionsRoot + "/" + jarId + "/" + jarId + ".json";
    QFile jarFile(jarJsonPath);
    if (!jarFile.open(QIODevice::ReadOnly)) {
        if (error) *error = "找不到客户端版本 JSON：" + jarId + "，请重新安装该版本";
        return;
    }
    const auto jarJson = QJsonDocument::fromJson(jarFile.readAll()).object();
    jarFile.close();
    m_jarId = jarId;
    m_resolved = resolved;

    const auto add = [this](const QString& officialUrl, const QString& path, const QString& sha1, qint64 size,
                            const QString& label, Task::Kind kind = Task::File) {
        if (path.isEmpty() || m_seenPaths.contains(path)) return;
        m_seenPaths.insert(path);
        Task task;
        task.path = path;
        task.sha1 = sha1.toLower();
        task.size = size;
        task.label = label;
        task.kind = kind;
        task.urls = urlsFor(officialUrl);
        m_tasks.push_back(task);
    };

    // 客户端 jar：加载器版本回退到继承链底层的原版 jar
    const auto client = jarJson.value("downloads").toObject().value("client").toObject();
    add(client.value("url").toString(), versionsRoot + "/" + jarId + "/" + jarId + ".jar",
        client.value("sha1").toString(), static_cast<qint64>(client.value("size").toDouble()),
        "客户端 " + jarId + ".jar");

    const QHash<QString, bool> features{{"has_custom_resolution", true}};
    for (const auto& value : resolved.value("libraries").toArray()) {
        const auto library = value.toObject();
        if (!LaunchRules::libraryAllowed(library, features)) continue;
        const QString name = library.value("name").toString();
        const auto downloads = library.value("downloads").toObject();
        const auto artifact = downloads.value("artifact").toObject();
        QString relPath = artifact.value("path").toString();
        if (relPath.isEmpty()) relPath = VersionJson::mavenPath(name);
        if (relPath.isEmpty()) continue;
        QString url = artifact.value("url").toString();
        if (url.isEmpty()) {
            QString base = library.value("url").toString();
            if (base.isEmpty()) base = "https://libraries.minecraft.net/";
            if (!base.endsWith('/')) base += '/';
            url = base + relPath;
        }
        add(url, AppPaths::librariesDir() + "/" + relPath, artifact.value("sha1").toString(),
            static_cast<qint64>(artifact.value("size").toDouble()), "库 " + name);

        const auto native = LaunchRules::nativeDownload(library);
        const QString nativePath = native.value("path").toString();
        if (!native.isEmpty() && !nativePath.isEmpty()) {
            add(native.value("url").toString(), AppPaths::librariesDir() + "/" + nativePath,
                native.value("sha1").toString(), static_cast<qint64>(native.value("size").toDouble()),
                "natives " + name);
        }
    }

    // 资源索引与资源对象
    const auto assetIndex = resolved.value("assetIndex").toObject();
    const QString indexId = assetIndex.value("id").toString();
    if (!indexId.isEmpty()) {
        const QString indexPath = AppPaths::assetsDir() + "/indexes/" + indexId + ".json";
        const QString indexSha = assetIndex.value("sha1").toString();
        if (QFileInfo::exists(indexPath) && fileMatches(indexPath, indexSha, static_cast<qint64>(assetIndex.value("size").toDouble()))) {
            appendAssetObjects(indexPath);
        } else {
            add(assetIndex.value("url").toString(), indexPath, indexSha,
                static_cast<qint64>(assetIndex.value("size").toDouble()), "资源索引 " + indexId, Task::AssetIndex);
        }
    }
}

void GameRepair::appendAssetObjects(const QString& indexPath) {
    if (m_indexExpanded) return;
    m_indexExpanded = true;
    QFile file(indexPath);
    if (!file.open(QIODevice::ReadOnly)) {
        recordFailure("无法读取资源索引：" + indexPath);
        return;
    }
    const auto document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject()) {
        recordFailure("资源索引格式错误：" + indexPath);
        return;
    }
    const auto objects = document.object().value("objects").toObject();
    const QString objectsRoot = AppPaths::assetsDir() + "/objects/";
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        const auto object = it.value().toObject();
        const QString hash = object.value("hash").toString();
        if (hash.size() < 2) continue;
        const QString relative = hash.left(2) + "/" + hash;
        const QString path = objectsRoot + relative;
        if (m_seenPaths.contains(path)) continue;
        m_seenPaths.insert(path);
        Task task;
        task.path = path;
        task.sha1 = hash.toLower();
        task.size = static_cast<qint64>(object.value("size").toDouble());
        task.label = "资源 " + hash.left(8);
        task.urls = urlsFor("https://resources.download.minecraft.net/" + relative);
        m_tasks.push_back(task);
    }
}

void GameRepair::start(const QString& versionId, itsl3::SourceMode mode) {
    if (m_running) return;
    abortActive();
    ++m_generation;
    m_mode = mode;
    m_target = versionId;
    m_resolved = {};
    m_jarId.clear();
    m_tasks.clear();
    m_seenPaths.clear();
    m_index = 0;
    m_completed = 0;
    m_repaired = 0;
    m_failed = 0;
    m_commitRetries = 0;
    m_progress = 0;
    m_failures.clear();
    m_report.clear();
    m_indexExpanded = false;
    emit progressChanged();
    emit reportChanged();

    QString error;
    buildTasks(versionId, &error);
    if (!error.isEmpty()) {
        const int generation = m_generation;
        setStatus(error);
        QTimer::singleShot(0, this, [this, generation, error]() {
            if (generation != m_generation) return;
            finish(false, error);
        });
        return;
    }
    m_running = true;
    m_progress = 0;
    emit runningChanged();
    emit progressChanged();
    setStatus(QString("正在校验文件（共 %1 个）…").arg(m_tasks.size()));
    const int generation = m_generation;
    QTimer::singleShot(0, this, [this, generation]() {
        if (generation == m_generation && m_running) step();
    });
}

void GameRepair::scheduleNext() {
    const int generation = m_generation;
    QTimer::singleShot(0, this, [this, generation]() {
        if (generation == m_generation && m_running) step();
    });
}

void GameRepair::step() {
    if (!m_running) return;
    if (m_index >= m_tasks.size()) {
        finalize();
        return;
    }
    const Task task = m_tasks.at(m_index);
    if (fileMatches(task.path, task.sha1, task.size)) {
        if (task.kind == Task::AssetIndex) appendAssetObjects(task.path);
        ++m_completed;
        ++m_index;
        updateStatus();
        scheduleNext();
        return;
    }
    startDownload(m_index, 0);
}

void GameRepair::startDownload(int taskIndex, int urlIndex) {
    if (!m_running) return;
    const Task task = m_tasks.at(taskIndex);
    if (urlIndex >= task.urls.size()) {
        QString reason = task.urls.isEmpty() ? QStringLiteral("缺少可用下载地址") : QStringLiteral("所有下载源均失败");
        if (!m_lastDownloadError.isEmpty()) reason += "：" + m_lastDownloadError;
        recordFailure(QString("%1（%2）：%3").arg(task.label, QFileInfo(task.path).fileName(), reason));
        ++m_index;
        updateStatus();
        scheduleNext();
        return;
    }
    const QString url = task.urls.at(urlIndex);
    m_partPath = task.path + ".itsl3-part";
    if (!QDir().mkpath(QFileInfo(task.path).absolutePath())) {
        recordFailure(QString("%1：无法创建目录 %2").arg(task.label, QFileInfo(task.path).absolutePath()));
        ++m_index;
        updateStatus();
        scheduleNext();
        return;
    }
    m_part = new QFile(m_partPath);
    if (!m_part->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString detail = m_part->errorString();
        delete m_part;
        m_part = nullptr;
        m_partPath.clear();
        recordFailure(QString("%1：无法写入 %2（%3）").arg(task.label, task.path, detail));
        ++m_index;
        updateStatus();
        scheduleNext();
        return;
    }
    m_activeIndex = taskIndex;
    m_activeUrl = urlIndex;
    m_activeGeneration = m_generation;
    m_writeFailed = false;
    if (urlIndex == 0) m_lastDownloadError.clear();

    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.2.0");
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, [this]() {
        if (!m_reply || !m_part) return;
        const QByteArray data = m_reply->readAll();
        if (m_part->write(data) != data.size()) m_writeFailed = true;
    });
    connect(m_reply, &QNetworkReply::finished, this, &GameRepair::onReplyFinished);
    setStatus(QString("正在修复（%1 / %2）：%3").arg(m_completed + 1).arg(m_tasks.size()).arg(task.label));
}

void GameRepair::onReplyFinished() {
    QNetworkReply* reply = m_reply;
    if (!reply) return;
    m_reply = nullptr;
    const int generation = m_activeGeneration;
    const int taskIndex = m_activeIndex;
    const int urlIndex = m_activeUrl;
    const bool writeFailed = m_writeFailed;
    const auto errorCode = reply->error();
    const QString errorText = readUserFacingError(reply);
    const QByteArray tail = reply->readAll();
    reply->deleteLater();

    if (!m_running || generation != m_generation) {
        cleanupDownload();
        return;
    }
    if (m_part) {
        if (!tail.isEmpty() && m_part->write(tail) != tail.size()) m_writeFailed = true;
        m_part->close();
        delete m_part;
        m_part = nullptr;
    }
    const Task task = m_tasks.at(taskIndex);
    const bool ok = !writeFailed && !m_writeFailed && errorCode == QNetworkReply::NoError;
    bool verified = false;
    if (ok) {
        if (task.sha1.isEmpty()) verified = QFileInfo(m_partPath).size() > 0;
        else verified = fileSha1(m_partPath).compare(task.sha1, Qt::CaseInsensitive) == 0;
    }
    if (!verified) {
        if (ok) {
            m_lastDownloadError = QStringLiteral("SHA-1 校验失败（下载内容损坏）");
        } else if (writeFailed || m_writeFailed) {
            m_lastDownloadError = DownloadDiagnosis::describeWrite(task.path);
        } else {
            m_lastDownloadError = DownloadDiagnosis::describeNetwork(errorCode, errorText);
        }
        QFile::remove(m_partPath);
        m_partPath.clear();
        startDownload(taskIndex, urlIndex + 1);
        return;
    }
    commitRepaired(taskIndex);
}

// 把已校验的修复内容落盘：目标被占用时保留下载内容并延迟重试，不整轮作废
void GameRepair::commitRepaired(int taskIndex) {
    if (!m_running) return;
    const Task task = m_tasks.at(taskIndex);
    if ((QFileInfo(task.path).exists() && !QFile::remove(task.path))
        || !QFile::rename(m_partPath, task.path)) {
        const auto kind = DownloadDiagnosis::classifyOsWriteError();
        if (kind == DownloadDiagnosis::Kind::FileLocked && ++m_commitRetries <= 3) {
            const int delay = 2000 * m_commitRetries;
            setStatus(QString("目标文件被占用，%1 秒后自动重试：%2")
                          .arg(delay / 1000)
                          .arg(QFileInfo(task.path).fileName()));
            const int generation = m_generation;
            QTimer::singleShot(delay, this, [this, taskIndex, generation]() {
                if (m_generation == generation && m_running) commitRepaired(taskIndex);
            });
            return;
        }
        QFile::remove(m_partPath);
        m_partPath.clear();
        m_commitRetries = 0;
        recordFailure(DownloadDiagnosis::describeWrite(task.path));
        ++m_index;
        updateStatus();
        scheduleNext();
        return;
    }
    m_partPath.clear();
    m_commitRetries = 0;
    ++m_repaired;
    ++m_completed;
    if (task.kind == Task::AssetIndex) appendAssetObjects(task.path);
    ++m_index;
    updateStatus();
    scheduleNext();
}

void GameRepair::extractNatives() {
    if (m_resolved.isEmpty() || m_jarId.isEmpty()) return;
    const QString nativesDir = AppPaths::versionsDir() + "/" + m_jarId + "/natives";
    const QHash<QString, bool> features{{"has_custom_resolution", true}};
    int archives = 0;
    int extracted = 0;
    int failedArchives = 0;
    for (const auto& value : m_resolved.value("libraries").toArray()) {
        const auto library = value.toObject();
        if (!LaunchRules::libraryAllowed(library, features)) continue;
        const auto native = LaunchRules::nativeDownload(library);
        const QString relative = native.value("path").toString();
        if (relative.isEmpty()) continue;
        const QString full = AppPaths::librariesDir() + "/" + relative;
        if (!QFileInfo::exists(full)) {
            ++failedArchives;
            continue;
        }
        ++archives;
        QDir().mkpath(nativesDir);
        std::string extractError;
        const int count = itsl3::ZipArchive::extractAll(full.toStdString(), nativesDir.toStdString(), &extractError);
        if (count < 0) ++failedArchives;
        else extracted += count;
    }
    if (archives > 0 && failedArchives > 0 && extracted == 0) {
        recordFailure(QString("natives 解压失败（%1 个压缩包无法读取）").arg(failedArchives));
    }
}

void GameRepair::finalize() {
    extractNatives();
    m_progress = 100;
    emit progressChanged();
    m_report = QVariantMap{
        {"target", m_target},
        {"total", m_tasks.size()},
        {"repaired", m_repaired},
        {"failed", m_failed},
        {"failures", m_failures}
    };
    emit reportChanged();
    QString message;
    if (m_failed > 0) {
        message = QString("校验完成：共检查 %1 个文件，修复 %2 个，%3 个无法修复")
                      .arg(m_tasks.size()).arg(m_repaired).arg(m_failed);
    } else if (m_repaired > 0) {
        message = QString("校验完成：共检查 %1 个文件，修复 %2 个，文件现已完整")
                      .arg(m_tasks.size()).arg(m_repaired);
    } else {
        message = QString("校验完成：共检查 %1 个文件，文件完整，无需修复").arg(m_tasks.size());
    }
    finish(true, message);
}

void GameRepair::finish(bool success, const QString& message) {
    const bool wasRunning = m_running;
    m_running = false;
    if (wasRunning) emit runningChanged();
    setStatus(message);
    emit finished(success, message);
}

void GameRepair::abortActive() {
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    cleanupDownload();
}

void GameRepair::cleanupDownload() {
    if (m_part) {
        m_part->close();
        delete m_part;
        m_part = nullptr;
    }
    if (!m_partPath.isEmpty()) {
        QFile::remove(m_partPath);
        m_partPath.clear();
    }
}

void GameRepair::dismiss() {
    if (m_running) return;
    m_failures.clear();
    m_report.clear();
    m_progress = 0;
    emit reportChanged();
    emit progressChanged();
    setStatus(QString());
}

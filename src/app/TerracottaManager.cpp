#include "TerracottaManager.h"
#include "AppPaths.h"
#include "DownloadDiagnosis.h"
#include "itsl3/TarGzArchive.h"
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <memory>

namespace {
// 已知可用的陶瓦联机版本：GitHub API 不可用（超时/限流）时直接用它拼接下载地址
const char* kPinnedVersion = "0.4.2";
const char* kGithubLatestApi = "https://api.github.com/repos/burningtnt/Terracotta/releases/latest";

bool versionGreater(const QString& a, const QString& b) {
    const QStringList pa = a.split('.');
    const QStringList pb = b.split('.');
    for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
        const int va = i < pa.size() ? pa.at(i).toInt() : 0;
        const int vb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (va != vb) return va > vb;
    }
    return false;
}
} // namespace

TerracottaManager::TerracottaManager(QObject* parent) : QObject(parent) {
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(500);
    connect(m_pollTimer, &QTimer::timeout, this, &TerracottaManager::getStateNow);

    m_portTimer = new QTimer(this);
    m_portTimer->setInterval(200);
    connect(m_portTimer, &QTimer::timeout, this, &TerracottaManager::pollPortFile);

    QVariantMap waiting;
    waiting.insert("state", "waiting");
    waiting.insert("index", 0);
    m_state = waiting;
}

TerracottaManager::~TerracottaManager() {
    shutdownProcess();
}

bool TerracottaManager::supported() const {
    return !platformTag().isEmpty();
}

int TerracottaManager::readPortFile() const {
    if (m_portFile.isEmpty()) return 0;
    QFile file(m_portFile);
    if (!file.open(QIODevice::ReadOnly)) return 0;
    const int port = QJsonDocument::fromJson(file.readAll()).object().value("port").toInt(0);
    file.close();
    return (port > 0 && port <= 65535) ? port : 0;
}

bool TerracottaManager::coreReady() const {
    return !m_coreVersion.isEmpty() && !coreExecutablePath().isEmpty();
}

QString TerracottaManager::toolsDir() const {
    return AppPaths::dataRoot() + "/tools/terracotta";
}

QString TerracottaManager::exeSuffix() const {
#ifdef Q_OS_WIN
    return ".exe";
#else
    return {};
#endif
}

QString TerracottaManager::platformTag() const {
    const QString arch = QSysInfo::currentCpuArchitecture().toLower();
    QString archTag;
    if (arch == "x86_64" || arch == "amd64") archTag = "x86_64";
    else if (arch == "arm64" || arch == "aarch64") archTag = "arm64";
    else return {};
#if defined(Q_OS_WIN)
    return "windows-" + archTag;
#elif defined(Q_OS_LINUX)
    return "linux-" + archTag;
#elif defined(Q_OS_MACOS)
    return "macos-" + archTag;
#else
    return {};
#endif
}

QString TerracottaManager::executableInDir(const QString& dir) const {
    const QString suffix = exeSuffix();
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString name = it.fileName().toLower();
        if (!name.startsWith("terracotta")) continue;
        if (!name.endsWith(suffix)) continue;
        if (name.endsWith(".dll") || name.endsWith(".so")) continue;
        return it.filePath();
    }
    return {};
}

QString TerracottaManager::coreExecutablePath() const {
    if (m_coreVersion.isEmpty()) return {};
    const QString dir = toolsDir() + "/" + m_coreVersion;
    const QString normalized = dir + "/terracotta" + exeSuffix();
    if (QFileInfo::exists(normalized)) return normalized;
    return executableInDir(dir);
}

void TerracottaManager::detectInstalled() {
    if (m_running) return;
    const QDir tools(toolsDir());
    QString best;
    const auto entries = tools.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& entry : entries) {
        if (executableInDir(tools.filePath(entry)).isEmpty()) continue;
        if (best.isEmpty() || versionGreater(entry, best)) best = entry;
    }
    if (best != m_coreVersion) {
        m_coreVersion = best;
        emit coreChanged();
    }
    if (!m_installing) {
        const QString text = m_coreVersion.isEmpty()
                                 ? QStringLiteral("尚未下载联机核心")
                                 : "核心已就绪（v" + m_coreVersion + "）";
        if (m_status != text) {
            m_status = text;
            emit installChanged();
        }
    }
}

void TerracottaManager::refresh() {
    detectInstalled();
}

void TerracottaManager::setStatus(const QString& value) {
    if (m_status == value) return;
    m_status = value;
    emit installChanged();
}

void TerracottaManager::setState(const QVariantMap& value) {
    if (m_state == value) return;
    m_state = value;
    emit stateChanged();
}

void TerracottaManager::ensureAndStart() {
    if (m_running) return;
    if (m_portTimer && m_portTimer->isActive()) return; // 正在启动中
    if (!supported()) {
        emit errorOccurred(QStringLiteral("当前平台暂不支持陶瓦联机（支持 Windows / Linux / macOS 的 x86_64 与 arm64）"));
        return;
    }
    m_startAfterInstall = true;
    if (coreReady()) {
        launchProcess();
        return;
    }
    if (m_installing) return;
    beginResolve();
}

void TerracottaManager::start() {
    ensureAndStart();
}

void TerracottaManager::retry() {
    ensureAndStart();
}

void TerracottaManager::beginResolve() {
    m_installing = true;
    m_progress = 0;
    setStatus(QStringLiteral("正在获取陶瓦联机核心版本…"));
    if (m_resolveReply) {
        m_resolveReply->abort();
        m_resolveReply->deleteLater();
        m_resolveReply = nullptr;
    }
    QNetworkRequest request{QUrl(QString::fromLatin1(kGithubLatestApi))};
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3-launcher");
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(8000);
    QNetworkReply* reply = m_network.get(request);
    m_resolveReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (m_resolveReply == reply) m_resolveReply = nullptr;
        if (!m_installing) return;
        const QString platform = platformTag();
        QString version = QString::fromLatin1(kPinnedVersion);
        QStringList urls;
        if (reply->error() == QNetworkReply::NoError) {
            const auto object = QJsonDocument::fromJson(reply->readAll()).object();
            QString plain = object.value("tag_name").toString();
            if (plain.startsWith('v')) plain.remove(0, 1);
            if (!plain.isEmpty()) {
                version = plain;
                const QString expected = "terracotta-" + version + "-" + platform + "-pkg.tar.gz";
                for (const auto& value : object.value("assets").toArray()) {
                    const auto asset = value.toObject();
                    if (asset.value("name").toString() == expected) {
                        const QString url = asset.value("browser_download_url").toString();
                        if (!url.isEmpty()) urls << url;
                    }
                }
            }
        }
        const QString fileName = "terracotta-" + version + "-" + platform + "-pkg.tar.gz";
        const QString github = "https://github.com/burningtnt/Terracotta/releases/download/v" + version + "/" + fileName;
        if (!urls.contains(github)) urls << github;
        urls << "https://cnb.cool/HMCL-Terracotta/Terracotta/-/releases/download/v" + version + "/" + fileName;
        urls << "https://gitee.com/burningtnt/Terracotta/releases/download/v" + version + "/" + fileName;
        startDownload(version, urls);
    });
}

void TerracottaManager::startDownload(const QString& version, const QStringList& urls) {
    m_targetVersion = version;
    m_attemptUrls = urls;
    m_attemptIndex = 0;
    m_progress = 0;
    m_lastDownloadError.clear();
    QDir().mkpath(toolsDir() + "/downloads");
    m_downloadPath = toolsDir() + "/downloads/terracotta-" + version + "-" + platformTag() + ".tar.gz";
    setStatus("正在下载陶瓦联机核心 v" + version + "…");
    emit installChanged();
    requestNextMirror();
}

void TerracottaManager::requestNextMirror() {
    if (!m_installing) return;
    if (m_downloadReply) {
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }
    if (m_attemptIndex >= m_attemptUrls.size()) {
        failInstall("陶瓦联机核心下载失败：" + (m_lastDownloadError.isEmpty() ? QStringLiteral("所有下载源均不可用") : m_lastDownloadError));
        return;
    }
    const QString url = m_attemptUrls.at(m_attemptIndex++);
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3-launcher");
    request.setTransferTimeout(20000);
    QNetworkReply* reply = m_network.get(request);
    m_downloadReply = reply;
    const QString partPath = m_downloadPath + ".part";
    auto file = std::make_shared<QFile>(partPath);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString reason = DownloadDiagnosis::describeWrite(partPath);
        m_lastDownloadError = reason;
        reply->abort();
        reply->deleteLater();
        m_downloadReply = nullptr;
        failInstall("无法写入下载文件：" + reason);
        return;
    }
    auto writeFailed = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::readyRead, this, [reply, file, writeFailed]() {
        const QByteArray data = reply->readAll();
        if (data.isEmpty() || *writeFailed) return;
        if (file->write(data) != data.size()) *writeFailed = true;
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (m_downloadReply != reply || total <= 0) return;
        const int percent = qBound(0, static_cast<int>(received * 100 / total), 100);
        if (percent != m_progress) {
            m_progress = percent;
            emit installChanged();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, writeFailed]() {
        if (m_downloadReply == reply) m_downloadReply = nullptr;
        reply->deleteLater();
        file->close();
        if (!m_installing) return;
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool netOk = reply->error() == QNetworkReply::NoError;
        const qint64 size = file->size();
        bool gzipOk = false;
        if (netOk && httpStatus == 200 && !*writeFailed && size > 100000) {
            QFile probe(file->fileName());
            if (probe.open(QIODevice::ReadOnly)) {
                const QByteArray magic = probe.read(2);
                gzipOk = magic.size() == 2 && static_cast<unsigned char>(magic.at(0)) == 0x1f
                         && static_cast<unsigned char>(magic.at(1)) == 0x8b;
                probe.close();
            }
        }
        if (!netOk || httpStatus != 200 || !gzipOk || *writeFailed || size <= 100000) {
            if (*writeFailed) {
                m_lastDownloadError = "写入失败（磁盘空间不足或文件被占用）";
            } else if (!netOk) {
                m_lastDownloadError = DownloadDiagnosis::describeNetwork(reply->error(), reply->errorString());
            } else if (httpStatus != 200) {
                m_lastDownloadError = "下载源返回 HTTP " + QString::number(httpStatus);
            } else {
                m_lastDownloadError = "下载内容不是有效的压缩包（下载源可能返回了错误页面）";
            }
            QFile::remove(file->fileName());
            if (m_attemptIndex < m_attemptUrls.size()) {
                requestNextMirror();
            } else {
                failInstall("陶瓦联机核心下载失败：" + m_lastDownloadError);
            }
            return;
        }
        QFile::remove(m_downloadPath);
        if (!QFile::rename(file->fileName(), m_downloadPath)) {
            failInstall("下载文件保存失败（磁盘空间不足或文件被占用），请清理后重试");
            return;
        }
        finishDownload(size);
    });
}

void TerracottaManager::finishDownload(qint64 bytes) {
    Q_UNUSED(bytes);
    setStatus(QStringLiteral("正在解压陶瓦联机核心…"));
    m_progress = 100;
    emit installChanged();
    const QString installDir = toolsDir() + "/" + m_targetVersion;
    QDir(installDir).removeRecursively();
    if (!QDir().mkpath(installDir)) {
        failInstall("无法创建核心目录：" + installDir);
        return;
    }
    std::string error;
    const int count = itsl3::TarGzArchive::extractAll(m_downloadPath.toStdString(), installDir.toStdString(), &error);
    if (count <= 0) {
        QDir(installDir).removeRecursively();
        failInstall("陶瓦联机核心解压失败：" + QString::fromStdString(error));
        return;
    }
    QString exe = executableInDir(installDir);
    if (exe.isEmpty()) {
        QDir(installDir).removeRecursively();
        failInstall(QStringLiteral("压缩包里没有找到陶瓦联机核心可执行文件"));
        return;
    }
    const QString target = installDir + "/terracotta" + exeSuffix();
    if (exe != target) {
        QFile::remove(target);
        if (QFile::rename(exe, target)) exe = target;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(exe, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                   | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
#endif
    QFile::remove(m_downloadPath);
    const bool changed = m_coreVersion != m_targetVersion;
    m_coreVersion = m_targetVersion;
    m_installing = false;
    m_progress = 0;
    setStatus("核心已就绪（v" + m_coreVersion + "）");
    if (changed) emit coreChanged();
    emit installChanged();
    if (m_startAfterInstall) {
        m_startAfterInstall = false;
        launchProcess();
    }
}

void TerracottaManager::abortDownload() {
    m_installing = false;
    m_progress = 0;
    if (m_resolveReply) {
        m_resolveReply->abort();
        m_resolveReply->deleteLater();
        m_resolveReply = nullptr;
    }
    if (m_downloadReply) {
        m_downloadReply->abort();
        m_downloadReply->deleteLater();
        m_downloadReply = nullptr;
    }
}

void TerracottaManager::failInstall(const QString& message) {
    abortDownload();
    m_startAfterInstall = false;
    setStatus(message);
    emit errorOccurred(message);
}

void TerracottaManager::launchProcess() {
    if (m_running) return;
    if (m_process && m_process->state() != QProcess::NotRunning) return;
    if (m_portTimer && m_portTimer->isActive()) return;
    const QString exe = coreExecutablePath();
    if (exe.isEmpty()) {
        emit errorOccurred(QStringLiteral("尚未下载陶瓦联机核心"));
        return;
    }
    QDir().mkpath(toolsDir());
    m_portFile = toolsDir() + "/port.json";
    QFile::remove(m_portFile);
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    m_process = new QProcess(this);
    m_process->setProgram(exe);
    m_process->setArguments({"--hmcl", m_portFile});
    m_process->setWorkingDirectory(QFileInfo(exe).absolutePath());
#ifdef Q_OS_WIN
    m_process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= 0x08000000; // CREATE_NO_WINDOW
    });
#endif
    m_process->setStandardOutputFile(toolsDir() + "/core-console.log", QIODevice::Truncate);
    m_process->setStandardErrorFile(toolsDir() + "/core-console.log", QIODevice::Append);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &TerracottaManager::onProcessFinished);
    m_stopping = false;
    m_portTicks = 0;
    setStatus(QStringLiteral("正在启动陶瓦联机核心…"));
    m_process->start();
    if (!m_process->waitForStarted(2000)) {
        const QString detail = m_process->errorString();
        m_process->deleteLater();
        m_process = nullptr;
        const QString message = "无法启动陶瓦联机核心：" + detail;
        setStatus(message);
        emit errorOccurred(message);
        return;
    }
    m_portTimer->start();
}

void TerracottaManager::pollPortFile() {
    ++m_portTicks;
    if (!m_process || m_process->state() == QProcess::NotRunning) {
        m_portTimer->stop();
        return;
    }
    const int port = readPortFile();
    if (port > 0) {
        m_portTimer->stop();
        onPortReady(static_cast<quint16>(port));
        return;
    }
    if (m_portTicks >= 50) { // 10 秒
        m_portTimer->stop();
        shutdownProcess();
        const QString message = QStringLiteral("陶瓦联机核心启动超时（未获取到本地服务端口），请查看日志后重试");
        setStatus(message);
        emit errorOccurred(message);
    }
}

void TerracottaManager::onPortReady(quint16 port) {
    m_port = port;
    m_running = true;
    m_pollFailures = 0;
    m_lastIndex = -1;
    QVariantMap waiting;
    waiting.insert("state", "waiting");
    waiting.insert("index", 0);
    setState(waiting);
    setStatus(QStringLiteral("陶瓦联机核心运行中"));
    emit runningChanged();
    m_pollTimer->start();
    fetchMeta();
    getStateNow();
}

void TerracottaManager::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    const bool wasRunning = m_running;
    const bool expected = m_stopping;
    // 已存在其他陶瓦联机实例（如 HMCL 启动的核心）时，新进程会作为附属进程写出端口后以 0 退出：
    // 直接接入已有实例，而不是当成启动失败。
    if (!expected && !wasRunning && exitCode == 0 && status == QProcess::NormalExit) {
        const int port = readPortFile();
        if (port > 0) {
            m_stopping = false;
            m_attached = true;
            onPortReady(static_cast<quint16>(port));
            setStatus(QStringLiteral("已接入正在运行的陶瓦联机核心"));
            return;
        }
    }
    clearRunningState();
    if (wasRunning || !expected) emit runningChanged();
    if (!expected) {
        m_stopping = false;
        const QString message = QString("陶瓦联机核心已退出（退出码 %1），请查看日志后重试").arg(exitCode);
        setStatus(message);
        emit errorOccurred(message);
    } else {
        m_stopping = false;
    }
}

void TerracottaManager::clearRunningState() {
    m_running = false;
    m_attached = false;
    m_port = 0;
    m_pollFailures = 0;
    m_lastIndex = -1;
    if (m_pollTimer) m_pollTimer->stop();
    if (m_portTimer) m_portTimer->stop();
    if (m_stateReply) {
        QNetworkReply* reply = m_stateReply;
        m_stateReply = nullptr;
        reply->abort();
    }
    if (m_logReply) {
        QNetworkReply* reply = m_logReply;
        m_logReply = nullptr;
        reply->abort();
    }
    QVariantMap waiting;
    waiting.insert("state", "waiting");
    waiting.insert("index", 0);
    setState(waiting);
    if (!m_meta.isEmpty()) {
        m_meta.clear();
        emit metaChanged();
    }
}

QUrl TerracottaManager::apiUrl(const QString& path, const QUrlQuery& query) const {
    QUrl url;
    url.setScheme("http");
    url.setHost("127.0.0.1");
    url.setPort(m_port);
    url.setPath(path);
    if (!query.isEmpty()) url.setQuery(query);
    return url;
}

void TerracottaManager::getStateNow() {
    if (!m_running || m_port == 0 || m_stateReply) return;
    QNetworkRequest request{apiUrl("/state")};
    request.setTransferTimeout(4000);
    QNetworkReply* reply = m_network.get(request);
    m_stateReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (m_stateReply == reply) m_stateReply = nullptr;
        reply->deleteLater();
        if (!m_running) return;
        if (reply->error() != QNetworkReply::NoError) {
            ++m_pollFailures;
            if (m_pollFailures >= 5 && !m_attached && m_process && m_process->state() == QProcess::NotRunning) {
                onProcessFinished(m_process->exitCode(), QProcess::CrashExit);
            }
            return;
        }
        m_pollFailures = 0;
        const QVariantMap state = QJsonDocument::fromJson(reply->readAll()).toVariant().toMap();
        const int index = state.value("index", -1).toInt();
        if (index < 0 || index < m_lastIndex) return; // 忽略过期响应
        m_lastIndex = index;
        setState(state);
    });
}

void TerracottaManager::refreshState() {
    getStateNow();
}

void TerracottaManager::sendControl(const QString& path, const QUrlQuery& query, const QString& failureMessage) {
    const QString target = path;
    QNetworkRequest request{apiUrl(target, query)};
    request.setTransferTimeout(5000);
    QNetworkReply* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, failureMessage]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
        reply->deleteLater();
        if (!ok && !failureMessage.isEmpty()) emit errorOccurred(failureMessage);
    });
}

void TerracottaManager::hostRoom(const QString& room, const QString& player, const QString& publicNode) {
    if (!m_running || m_port == 0) {
        emit errorOccurred(QStringLiteral("请先启动陶瓦联机核心"));
        return;
    }
    const QString node = publicNode.trimmed();
    if (node.contains(QRegularExpression(QStringLiteral("\\s")))) {
        emit errorOccurred(QStringLiteral("公共节点一次只填一个地址（如 udp://boi.de5.net:11010），不能包含空格"));
        return;
    }
    QUrlQuery query;
    const QString roomCode = room.trimmed();
    const QString name = player.trimmed();
    if (!roomCode.isEmpty()) query.addQueryItem("room", roomCode);
    if (!name.isEmpty()) query.addQueryItem("player", name);
    if (!node.isEmpty()) query.addQueryItem("public_nodes", node);
    sendControl("/state/scanning", query, QStringLiteral("创建房间失败：陶瓦联机当前不在待机状态，请稍后重试"));
}

void TerracottaManager::joinRoom(const QString& room, const QString& player, const QString& publicNode) {
    if (!m_running || m_port == 0) {
        emit errorOccurred(QStringLiteral("请先启动陶瓦联机核心"));
        return;
    }
    const QString roomCode = room.trimmed();
    if (roomCode.isEmpty()) {
        emit errorOccurred(QStringLiteral("请先填写房间码（形如 U/XXXX-XXXX-XXXX-XXXX）"));
        return;
    }
    const QString node = publicNode.trimmed();
    if (node.contains(QRegularExpression(QStringLiteral("\\s")))) {
        emit errorOccurred(QStringLiteral("公共节点一次只填一个地址（如 udp://boi.de5.net:11010），不能包含空格"));
        return;
    }
    QUrlQuery query;
    query.addQueryItem("room", roomCode);
    const QString name = player.trimmed();
    if (!name.isEmpty()) query.addQueryItem("player", name);
    if (!node.isEmpty()) query.addQueryItem("public_nodes", node);
    sendControl("/state/guesting", query, QStringLiteral("加入房间失败：房间码格式不正确，或当前不在待机状态"));
}

void TerracottaManager::leaveRoom() {
    if (!m_running || m_port == 0) return;
    sendControl("/state/ide", {}, {});
    QVariantMap waiting;
    waiting.insert("state", "waiting");
    waiting.insert("index", m_lastIndex);
    setState(waiting);
    QTimer::singleShot(150, this, [this]() {
        if (m_running) getStateNow();
    });
}

void TerracottaManager::stop() {
    m_stopping = true;
    if (m_pollTimer) m_pollTimer->stop();
    if (m_portTimer) m_portTimer->stop();
    const bool attached = m_attached;
    if (m_running && m_port != 0 && !attached) {
        // 只关闭由本次启动的核心；接入其他程序（如 HMCL）启动的实例时仅断开管理，不结束对方进程
        QNetworkRequest request{apiUrl("/panic", QUrlQuery("peaceful=true"))};
        request.setTransferTimeout(1500);
        QNetworkReply* reply = m_network.get(request);
        connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
    }
    if (!attached && m_process) {
        QPointer<QProcess> process = m_process;
        QTimer::singleShot(1200, this, [process]() {
            if (process && process->state() != QProcess::NotRunning) process->kill();
        });
    }
    const bool wasRunning = m_running;
    clearRunningState();
    setStatus(attached ? QStringLiteral("已断开连接（已有核心由其他程序启动，仍在运行）")
                       : QStringLiteral("核心已停止"));
    if (wasRunning) emit runningChanged();
}

void TerracottaManager::fetchMeta() {
    if (!m_running || m_port == 0) return;
    QNetworkRequest request{apiUrl("/meta")};
    request.setTransferTimeout(4000);
    QNetworkReply* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (!m_running || reply->error() != QNetworkReply::NoError) return;
        const QVariantMap meta = QJsonDocument::fromJson(reply->readAll()).toVariant().toMap();
        if (meta.isEmpty() || meta == m_meta) return;
        m_meta = meta;
        emit metaChanged();
    });
}

void TerracottaManager::fetchLog() {
    if (m_running && m_port != 0) {
        if (m_logReply) return;
        QNetworkRequest request{apiUrl("/log", QUrlQuery("fetch=true"))};
        request.setTransferTimeout(5000);
        QNetworkReply* reply = m_network.get(request);
        m_logReply = reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            if (m_logReply == reply) m_logReply = nullptr;
            reply->deleteLater();
            QString text = QString::fromUtf8(reply->readAll());
            if (text.trimmed().isEmpty() || reply->error() != QNetworkReply::NoError) text = readLocalLog();
            m_logText = text;
            emit logChanged();
        });
        return;
    }
    m_logText = readLocalLog();
    emit logChanged();
}

QString TerracottaManager::readLocalLog() const {
    QStringList parts;
    QFile console(toolsDir() + "/core-console.log");
    if (console.open(QIODevice::ReadOnly)) {
        parts << QString::fromUtf8(console.readAll());
        console.close();
    }
    QString logRoot = QDir::tempPath() + "/terracotta";
#ifdef Q_OS_MACOS
    logRoot = QDir::homePath() + "/terracotta";
#endif
    const QDir logDir(logRoot);
    if (logDir.exists()) {
        const auto entries = logDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        if (!entries.isEmpty()) {
            QFile appLog(entries.first().absoluteFilePath() + "/application.log");
            if (appLog.open(QIODevice::ReadOnly)) {
                parts << QString::fromUtf8(appLog.readAll());
                appLog.close();
            }
        }
    }
    QString text = parts.join("\n");
    if (text.size() > 200000) text = text.right(200000);
    return text;
}

void TerracottaManager::openCoreFolder() {
    const QString dir = toolsDir();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void TerracottaManager::shutdownProcess() {
    if (!m_process) return;
    if (m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(600)) {
            m_process->kill();
            m_process->waitForFinished(600);
        }
    }
}

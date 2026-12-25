#include "JavaManager.h"
#include "AppPaths.h"
#include "itsl3/JavaRuntime.h"
#include "itsl3/ZipArchive.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <memory>

namespace {
QString javaExecutableName() {
#ifdef Q_OS_WIN
    return "java.exe";
#else
    return "java";
#endif
}

bool samePath(const QString& a, const QString& b) {
#ifdef Q_OS_WIN
    return a.compare(b, Qt::CaseInsensitive) == 0;
#else
    return a == b;
#endif
}

bool copyDirectory(const QString& from, const QString& to) {
    if (!QDir().mkpath(to)) return false;
    QDirIterator it(from, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    bool ok = true;
    while (it.hasNext()) {
        it.next();
        const QString relative = QDir(from).relativeFilePath(it.filePath());
        const QString target = to + "/" + relative;
        if (it.fileInfo().isDir()) {
            ok = QDir().mkpath(target) && ok;
        } else {
            QDir().mkpath(QFileInfo(target).absolutePath());
            ok = QFile::copy(it.filePath(), target) && ok;
        }
    }
    return ok;
}

void removePath(const QString& path) {
    if (path.isEmpty()) return;
    const QFileInfo info(path);
    if (info.isDir()) QDir(path).removeRecursively();
    else QFile::remove(path);
}
} // namespace

JavaManager::JavaManager(QObject* parent) : QObject(parent) {}

QString JavaManager::normalizePath(const QString& path) {
    const QFileInfo info(path.trimmed());
    if (info.exists()) {
        const QString canonical = info.canonicalFilePath();
        if (!canonical.isEmpty()) return canonical;
    }
    return QDir::cleanPath(info.absoluteFilePath());
}

QVariantList JavaManager::list() const {
    QVariantList result;
    for (const auto& entry : m_entries) {
        result.push_back(QVariantMap{
            {"path", entry.path},
            {"version", entry.version},
            {"major", entry.major},
            {"vendor", entry.vendor},
            {"source", entry.source},
            {"is64Bit", entry.is64Bit},
            {"arch", entry.is64Bit ? QStringLiteral("x64") : QStringLiteral("x86")},
            {"managed", isManaged(entry.path)}
        });
    }
    return result;
}

QString JavaManager::runtimeDir(int feature) const {
    return AppPaths::runtimesDir() + "/java-" + QString::number(feature);
}

QString JavaManager::runtimeExecutable(int feature) const {
    return runtimeDir(feature) + "/bin/" + javaExecutableName();
}

bool JavaManager::isManaged(const QString& path) const {
    const QString root = normalizePath(AppPaths::runtimesDir());
    const QString target = normalizePath(path);
#ifdef Q_OS_WIN
    return target.startsWith(root + "/", Qt::CaseInsensitive);
#else
    return target.startsWith(root + "/");
#endif
}

int JavaManager::majorOf(const QString& path) const {
    const QString target = normalizePath(path);
    for (const auto& entry : m_entries) {
        if (samePath(entry.path, target)) return entry.major;
    }
    return 0;
}

QString JavaManager::bestPathFor(int feature) const {
    return bestPathForRange(feature, 999, feature);
}

QString JavaManager::bestPathForRange(int minMajor, int maxMajor, int preferredMajor) const {
    int bestScore = -1;
    QString bestPath;
    for (const auto& entry : m_entries) {
        if (entry.major < minMajor || entry.major > maxMajor || entry.major <= 0) continue;
        const int distance = std::abs(entry.major - preferredMajor);
        int score = 0;
        if (entry.major == preferredMajor) score = entry.is64Bit ? 10000 : 8000;
        else score = (entry.is64Bit ? 5000 : 1000) - distance * 10;
        // 同分时优先官方下载的运行时
        if (isManaged(entry.path)) score += 5;
        if (score > bestScore) {
            bestScore = score;
            bestPath = entry.path;
        }
    }
    return bestPath;
}

bool JavaManager::is64BitOf(const QString& path) const {
    const QString target = normalizePath(path);
    for (const auto& entry : m_entries) {
        if (samePath(entry.path, target)) return entry.is64Bit;
    }
    bool is64 = true;
    probeMajorSync(path, nullptr, nullptr, &is64);
    return is64;
}

int JavaManager::probeMajorSync(const QString& path, QString* version, QString* vendor, bool* is64Bit) const {
    const QFileInfo info(path.trimmed());
    if (path.trimmed().isEmpty() || !info.exists() || !info.isFile()) return 0;
    auto runOnce = [](const QString& exe, const QStringList& args, QString* outText) {
        QProcess process;
#ifdef Q_OS_WIN
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) { args->flags |= 0x08000000; });
#endif
        process.start(exe, args);
        if (!process.waitForStarted(3000)) return false;
        if (!process.waitForFinished(8000)) {
            process.kill();
            process.waitForFinished(500);
            return false;
        }
        *outText = QString::fromLocal8Bit(process.readAllStandardError() + process.readAllStandardOutput());
        return true;
    };
    auto detect64 = [](const QString& text) {
        static const QRegularExpression archRe(QStringLiteral("os\\.arch\\s*=\\s*([^\\s]+)"));
        const auto m = archRe.match(text);
        if (m.hasMatch()) {
            const QString arch = m.captured(1).toLower();
            if (arch == QLatin1String("x86") || arch == QLatin1String("i386") || arch == QLatin1String("i686")) return false;
            return true;
        }
        if (text.contains(QStringLiteral("64-Bit"), Qt::CaseInsensitive)) return true;
        if (text.contains(QStringLiteral("32-Bit"), Qt::CaseInsensitive)) return false;
        return true;
    };
    QString text;
    if (!runOnce(info.absoluteFilePath(), {"-XshowSettings:properties", "-version"}, &text)
        || !itsl3::JavaRuntime::parseVersionOutput(text.toStdString()).valid()) {
        if (!runOnce(info.absoluteFilePath(), {"-version"}, &text)) return 0;
    }
    const auto parsed = itsl3::JavaRuntime::parseVersionOutput(text.toStdString());
    if (!parsed.valid()) return 0;
    if (version) *version = QString::fromStdString(parsed.version);
    if (vendor) *vendor = QString::fromStdString(parsed.vendor);
    if (is64Bit) *is64Bit = detect64(text);
    return parsed.major;
}

void JavaManager::addEntry(const Entry& entry) {
    for (auto& existing : m_entries) {
        if (samePath(existing.path, entry.path)) {
            existing = entry;
            return;
        }
    }
    m_entries.push_back(entry);
}

void JavaManager::sortEntries() {
    std::sort(m_entries.begin(), m_entries.end(), [](const Entry& a, const Entry& b) {
        if (a.major != b.major) return a.major < b.major;
        if (a.source != b.source) return a.source == "已下载";
        return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
    });
}

void JavaManager::setScanning(bool value) {
    if (m_scanning == value) return;
    m_scanning = value;
    emit scanningChanged();
}

void JavaManager::setDownloading(bool value) {
    if (m_downloading == value) return;
    m_downloading = value;
    emit downloadingChanged();
}

void JavaManager::setProgress(int value) {
    value = qBound(0, value, 100);
    if (m_progress == value) return;
    m_progress = value;
    emit progressChanged();
}

void JavaManager::setStatus(const QString& value) {
    if (m_status == value) return;
    m_status = value;
    emit statusChanged();
}

void JavaManager::scan() {
    if (m_scanning) {
        m_rescanQueued = true;
        return;
    }
    m_entries.clear();
    m_candidates.clear();
    m_candidateIndex = 0;
    emit changed();

    QSet<QString> seen;
    const auto addCandidate = [this, &seen](const QString& path, const QString& source) {
        const QFileInfo info(path);
        if (path.trimmed().isEmpty() || !info.exists() || !info.isFile()) return;
        const QString normalized = normalizePath(path);
        const QString key =
#ifdef Q_OS_WIN
            normalized.toLower();
#else
            normalized;
#endif
        if (seen.contains(key)) return;
        seen.insert(key);
        m_candidates.push_back({normalized, source});
    };
    const QString exe = javaExecutableName();

    // 1. 启动器自己下载的运行时（最高优先级）
    const QDir runtimes(AppPaths::runtimesDir());
    for (const auto& name : runtimes.entryList({"java-*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (name.endsWith(".tmp")) continue;
        addCandidate(AppPaths::runtimesDir() + "/" + name + "/bin/" + exe, "已下载");
    }

    // 2. 手动指定的路径
    const QString configured = QSettings(AppPaths::settingsFile(), QSettings::IniFormat)
                                   .value("launch/javaPath").toString().trimmed();
    if (!configured.isEmpty()) addCandidate(configured, "已指定");

    // 3. JAVA_HOME 与 PATH
    const QString javaHome = qEnvironmentVariable("JAVA_HOME").trimmed();
    if (!javaHome.isEmpty()) addCandidate(javaHome + "/bin/" + exe, "JAVA_HOME");
    const QString inPath = QStandardPaths::findExecutable("java");
    if (!inPath.isEmpty()) addCandidate(inPath, "PATH");
    for (const auto& dir : qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts)) {
        addCandidate(QDir(dir.trimmed()).absolutePath() + "/" + exe, "PATH");
    }

    // 4. 各平台常见安装目录
    QStringList roots;
#ifdef Q_OS_WIN
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    for (const auto& base : {programFiles, programFilesX86}) {
        if (base.isEmpty()) continue;
        for (const auto& vendor : {"Java", "Eclipse Adoptium", "Microsoft", "Zulu", "Amazon Corretto", "BellSoft", "AdoptOpenJDK"}) {
            roots << base + "/" + vendor;
        }
    }
    if (!localAppData.isEmpty()) {
        roots << localAppData + "/Programs/Eclipse Adoptium" << localAppData + "/Programs/Microsoft"
              << localAppData + "/Programs/Java";
    }
#elif defined(Q_OS_MACOS)
    roots << "/Library/Java/JavaVirtualMachines" << QDir::homePath() + "/Library/Java/JavaVirtualMachines";
#else
    roots << "/usr/lib/jvm" << "/usr/java" << QDir::homePath() + "/.jdks"
          << QDir::homePath() + "/.sdkman/candidates/java";
#endif
    for (const auto& root : roots) {
        const QDir rootDir(root);
        if (!rootDir.exists()) continue;
        for (const auto& name : rootDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const QString base = root + "/" + name;
#ifdef Q_OS_MACOS
            addCandidate(base + "/Contents/Home/bin/" + exe, "系统扫描");
#else
            addCandidate(base + "/bin/" + exe, "系统扫描");
            addCandidate(base + "/jre/bin/" + exe, "系统扫描");
#endif
        }
        addCandidate(root + "/bin/" + exe, "系统扫描");
    }

    setScanning(true);
    probeNext();
}

void JavaManager::probeNext() {
    if (m_candidateIndex >= m_candidates.size()) {
        sortEntries();
        setScanning(false);
        emit changed();
        emit scanFinished();
        if (m_rescanQueued) {
            m_rescanQueued = false;
            scan();
        }
        return;
    }
    const Candidate candidate = m_candidates.at(m_candidateIndex++);
    auto* process = new QProcess(this);
#ifdef Q_OS_WIN
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) { args->flags |= 0x08000000; });
#endif
    auto* timer = new QTimer(process);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    const auto finish = [this, process, timer, candidate, done](bool ok, bool timedOut) {
        if (*done) return;
        *done = true;
        timer->stop();
        const QByteArray output = process->readAllStandardError() + process->readAllStandardOutput();
        if (timedOut) {
            process->kill();
            process->waitForFinished(300);
        }
        process->deleteLater();
        if (ok) {
            const auto parsed = itsl3::JavaRuntime::parseVersionOutput(output.toStdString());
            if (parsed.valid()) {
                bool is64 = !output.contains("os.arch = x86\n") && !output.contains("os.arch = x86\r")
                            && !output.contains("32-Bit");
                addEntry({candidate.path, QString::fromStdString(parsed.version), parsed.major,
                          QString::fromStdString(parsed.vendor), candidate.source, is64});
                emit changed();
            }
        }
        QTimer::singleShot(0, this, &JavaManager::probeNext);
    };
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [finish](int code, QProcess::ExitStatus status) {
                finish(status == QProcess::NormalExit && code == 0, false);
            });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(false, false);
    });
    connect(timer, &QTimer::timeout, this, [finish]() { finish(false, true); });
    process->start(candidate.path, {"-version"});
    timer->start(5000);
}

void JavaManager::download(int feature) {
    if (feature != 7 && feature != 8 && feature != 11 && feature != 16 && feature != 17 && feature != 21) {
        emit downloadFinished(false, {}, "仅支持下载 Java 7 / 8 / 11 / 16 / 17 / 21 运行时");
        return;
    }
    if (m_downloading) {
        emit downloadFinished(false, {}, "已有 Java 运行时下载任务正在进行");
        return;
    }
    const QString existing = runtimeExecutable(feature);
    if (QFileInfo::exists(existing) && probeMajorSync(existing) == feature) {
        // 已安装且可执行，直接复用，避免重复下载
        Entry entry{normalizePath(existing), {}, feature, "Eclipse Adoptium", "已下载", true};
        QString version, vendor;
        probeMajorSync(existing, &version, &vendor);
        entry.version = version;
        if (!vendor.isEmpty()) entry.vendor = vendor;
        addEntry(entry);
        sortEntries();
        emit changed();
        setDownloading(true);
        setProgress(100);
        setStatus("Java " + QString::number(feature) + " 运行时已安装");
        QTimer::singleShot(0, this, [this, existing]() {
            setDownloading(false);
            emit downloadFinished(true, existing, {});
        });
        return;
    }

    m_downloadFeature = feature;
    setDownloading(true);
    setProgress(0);
    setStatus("正在获取 Java " + QString::number(feature) + " 运行时信息…");

    const QString apiUrl = JavaCatalog::adoptiumUrl(feature, JavaCatalog::currentOs(), JavaCatalog::currentArch());
    QNetworkRequest request{QUrl(apiUrl)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.2.0");
    request.setTransferTimeout(30000);
    auto* reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != m_reply) {
            reply->deleteLater();
            return;
        }
        m_reply = nullptr;
        const QByteArray data = reply->readAll();
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            failDownload("无法获取 Java 运行时信息：" + errorText + "（请检查网络或代理设置）");
            return;
        }
        JavaCatalogAsset asset;
        QString parseError;
        if (!JavaCatalog::parseAdoptium(data, &asset, &parseError)) {
            failDownload(parseError);
            return;
        }
        m_asset = asset;
        m_packageCandidates.clear();
        m_packageCandidates.append(asset.url);
        if (asset.url.startsWith(QStringLiteral("https://github.com/"))) {
            // 直连 GitHub 下载失败时的加速回退源（保留官方 SHA-256 校验）
            m_packageCandidates.append(QStringLiteral("https://gh-proxy.com/") + asset.url);
        }
        m_packageCandidateIndex = 0;
        startPackageDownload();
    });
}

void JavaManager::startPackageDownload() {
    const QString dir = AppPaths::runtimesDir() + "/downloads";
    if (!QDir().mkpath(dir)) {
        failDownload("无法创建下载目录：" + dir);
        return;
    }
    QString name = QFileInfo(m_asset.name).fileName();
    if (name.isEmpty()) name = "java-" + QString::number(m_downloadFeature) + ".zip";
    m_archivePath = dir + "/" + name;
    m_partPath = m_archivePath + ".itsl3-part";
    QFile::remove(m_partPath);
    m_downloadFile = new QFile(m_partPath);
    if (!m_downloadFile->open(QIODevice::WriteOnly)) {
        const QString detail = m_downloadFile->errorString();
        delete m_downloadFile;
        m_downloadFile = nullptr;
        failDownload("无法写入 " + m_partPath + "：" + detail);
        return;
    }
    setStatus("正在下载 Java " + QString::number(m_downloadFeature) + " 运行时…");

    const QString packageUrl = m_packageCandidates.value(m_packageCandidateIndex, m_asset.url);
    if (m_packageCandidateIndex > 0) setStatus("直连下载较慢，正在尝试备用加速源下载 Java " + QString::number(m_downloadFeature) + "…");
    QNetworkRequest request{QUrl(packageUrl)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "itsl3/0.2.0");
    request.setTransferTimeout(60000);
    auto* reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        if (reply == m_reply && m_downloadFile) m_downloadFile->write(reply->readAll());
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 received, qint64 total) {
        if (reply != m_reply) return;
        const qint64 denom = total > 0 ? total : m_asset.size;
        if (denom > 0) setProgress(static_cast<int>(qBound<qint64>(0LL, received * 95 / denom, 95LL)));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (reply != m_reply) {
            reply->deleteLater();
            return;
        }
        m_reply = nullptr;
        const QByteArray rest = reply->readAll();
        if (m_downloadFile && !rest.isEmpty()) m_downloadFile->write(rest);
        const auto error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (m_downloadFile) {
            m_downloadFile->close();
            delete m_downloadFile;
            m_downloadFile = nullptr;
        }
        if (error != QNetworkReply::NoError) {
            if (m_packageCandidateIndex + 1 < m_packageCandidates.size()) {
                ++m_packageCandidateIndex;
                QTimer::singleShot(0, this, [this]() { startPackageDownload(); });
                return;
            }
            failDownload("下载 Java 运行时失败：" + errorText);
            return;
        }
        if (!m_asset.sha256.isEmpty()) {
            QFile check(m_partPath);
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (!check.open(QIODevice::ReadOnly)) {
                failDownload("无法读取已下载的 Java 运行时：" + m_partPath);
                return;
            }
            while (!check.atEnd()) {
                const QByteArray chunk = check.read(1 << 20);
                if (chunk.isEmpty()) break;
                hash.addData(chunk);
            }
            check.close();
            const QString actual = QString::fromLatin1(hash.result().toHex());
            if (actual != m_asset.sha256.toLower()) {
                if (m_packageCandidateIndex + 1 < m_packageCandidates.size()) {
                    ++m_packageCandidateIndex;
                    QTimer::singleShot(0, this, [this]() { startPackageDownload(); });
                    return;
                }
                failDownload("Java 运行时校验失败（SHA-256 不匹配），已删除损坏文件");
                return;
            }
        }
        QFile::remove(m_archivePath);
        if (!QFile::rename(m_partPath, m_archivePath)) {
            failDownload("无法保存 Java 运行时压缩包：" + m_archivePath);
            return;
        }
        setProgress(97);
        setStatus("正在解压 Java " + QString::number(m_downloadFeature) + " 运行时…");
        QTimer::singleShot(0, this, [this]() { extractAndInstall(); });
    });
}

void JavaManager::extractAndInstall() {
    if (!m_downloading) return;
    const QString tmpDir = runtimeDir(m_downloadFeature) + ".tmp";
    QDir(tmpDir).removeRecursively();
    if (!QDir().mkpath(tmpDir)) {
        failDownload("无法创建解压目录：" + tmpDir);
        return;
    }
    if (m_archivePath.endsWith(".zip", Qt::CaseInsensitive)) {
        std::string error;
        const int count = itsl3::ZipArchive::extractAll(m_archivePath.toStdString(), tmpDir.toStdString(), &error);
        if (count <= 0) {
            failDownload("解压 Java 运行时失败" + (error.empty() ? QString() : "：" + QString::fromStdString(error)));
            return;
        }
    } else {
        QProcess tar;
        tar.setProgram("tar");
        tar.setArguments({"-xf", m_archivePath, "-C", tmpDir});
        tar.start();
        if (!tar.waitForStarted(5000)) {
            failDownload("解压 Java 运行时失败：找不到 tar 命令");
            return;
        }
        if (!tar.waitForFinished(180000) || tar.exitStatus() != QProcess::NormalExit || tar.exitCode() != 0) {
            const QString detail = QString::fromLocal8Bit(tar.readAllStandardError()).trimmed();
            tar.kill();
            failDownload("解压 Java 运行时失败" + (detail.isEmpty() ? QString() : "：" + detail));
            return;
        }
    }

    const QString exeName = javaExecutableName();
    QString executable;
    QDirIterator it(tmpDir, {exeName}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (QFileInfo(QFileInfo(path).absolutePath()).fileName() == "bin") {
            executable = path;
            break;
        }
    }
    if (executable.isEmpty()) {
        failDownload("Java 运行时压缩包中未找到 bin/" + exeName);
        return;
    }

    const QString targetDir = runtimeDir(m_downloadFeature);
    if (QFileInfo::exists(targetDir) && !QDir(targetDir).removeRecursively()) {
        failDownload("无法替换旧的 Java 运行时（目录可能正被占用）：" + targetDir);
        return;
    }
    const QString home = QFileInfo(QFileInfo(executable).absolutePath()).absolutePath();
    if (!QDir().rename(home, targetDir) && !copyDirectory(home, targetDir)) {
        failDownload("无法写入 Java 运行时目录：" + targetDir);
        return;
    }
    QDir(tmpDir).removeRecursively();
    const QString finalExe = targetDir + "/bin/" + exeName;
    if (!QFileInfo::exists(finalExe)) {
        failDownload("Java 运行时安装不完整：缺少 " + finalExe);
        return;
    }
    QFile::remove(m_archivePath);
    finishDownload(finalExe);
}

void JavaManager::finishDownload(const QString& path) {
    QString version, vendor;
    const int major = probeMajorSync(path, &version, &vendor);
    if (major <= 0) {
        failDownload("下载的 Java 运行时无法执行：" + path);
        return;
    }
    Entry entry{normalizePath(path), version, major, vendor.isEmpty() ? QStringLiteral("Eclipse Adoptium") : vendor, "已下载", true};
    addEntry(entry);
    sortEntries();
    emit changed();
    setProgress(100);
    setDownloading(false);
    setStatus("Java " + QString::number(major) + " 运行时已就绪");
    emit downloadFinished(true, entry.path, {});
}

void JavaManager::failDownload(const QString& message) {
    if (m_reply) {
        QNetworkReply* reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (m_downloadFile) {
        m_downloadFile->close();
        delete m_downloadFile;
        m_downloadFile = nullptr;
    }
    if (!m_partPath.isEmpty()) removePath(m_partPath);
    if (!m_archivePath.isEmpty()) removePath(m_archivePath);
    if (m_downloadFeature > 0) QDir(runtimeDir(m_downloadFeature) + ".tmp").removeRecursively();
    setDownloading(false);
    setProgress(0);
    setStatus(message);
    emit downloadFinished(false, {}, message);
}

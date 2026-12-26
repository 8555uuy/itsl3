#include "PluginNetScope.h"

#include "PluginContext.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <QUuid>

namespace {

QString cleanErrorText(const QString& s) {
    return s.left(400);
}

} // namespace

PluginNetScope::PluginNetScope(PluginContext* ctx, QObject* parent)
    : QObject(parent), m_context(ctx), m_nam(new QNetworkAccessManager(this)) {
    m_context->addCppDisposer([this]() {
        for (auto it = m_jobs.begin(); it != m_jobs.end(); ++it) {
            if (it->reply) {
                it->reply->disconnect(this);
                it->reply->abort();
            }
            if (it->file) {
                it->file->close();
                delete it->file;
                it->file = nullptr;
            }
        }
        m_jobs.clear();
    });
}

PluginNetScope::~PluginNetScope() = default;

bool PluginNetScope::isHttpUrl(const QUrl& url) {
    return url.isValid() && (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http"))
           && !url.host().isEmpty();
}

void PluginNetScope::reportImmediateError(const std::shared_ptr<QJSValue>& cb, const QString& message) {
    if (!cb || !m_context->engine()) return;
    const std::shared_ptr<QJSValue> cbCopy = cb;
    const QVariantMap payload{{QStringLiteral("ok"), false}, {QStringLiteral("error"), cleanErrorText(message)}, {QStringLiteral("status"), 0}};
    QTimer::singleShot(0, m_context, [ctx = QPointer<PluginContext>(m_context), cbCopy, payload]() {
        if (ctx) ctx->invokeCallback(cbCopy, {payload});
    });
}

QVariantMap PluginNetScope::request(const QVariantMap& options, const QJSValue& callback) {
    const QUrl url(options.value(QStringLiteral("url")).toString().trimmed());
    QString method = options.value(QStringLiteral("method")).toString().trimmed().toUpper();
    if (method.isEmpty()) method = QStringLiteral("GET");
    if (method != QLatin1String("GET") && method != QLatin1String("POST") && method != QLatin1String("PUT")
        && method != QLatin1String("DELETE") && method != QLatin1String("HEAD")) {
        reportImmediateError(std::make_shared<QJSValue>(callback), QStringLiteral("不支持的 HTTP 方法：") + method);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("不支持的 HTTP 方法")}};
    }

    QByteArray body;
    const QVariant bodyVar = options.value(QStringLiteral("body"));
    const int bodyType = bodyVar.metaType().id();
    if (bodyType == QMetaType::QVariantMap || bodyType == QMetaType::QVariantList
        || bodyType == QMetaType::QJsonObject || bodyType == QMetaType::QJsonArray) {
        body = QJsonDocument::fromVariant(bodyVar).toJson(QJsonDocument::Compact);
    } else if (bodyVar.isValid()) {
        body = bodyVar.toString().toUtf8();
    }
    const int timeoutMs = qBound(1000, options.value(QStringLiteral("timeoutMs"), 30000).toInt(), 180000);
    return startJob(method, url, options.value(QStringLiteral("headers")).toMap(), body, timeoutMs, {}, options, callback, {});
}

QVariantMap PluginNetScope::get(const QString& url, const QVariantMap& options, const QJSValue& callback) {
    QVariantMap opts = options;
    opts.insert(QStringLiteral("url"), url);
    opts.insert(QStringLiteral("method"), QStringLiteral("GET"));
    return request(opts, callback);
}

QVariantMap PluginNetScope::post(const QString& url, const QVariantMap& body, const QVariantMap& options,
                                 const QJSValue& callback) {
    QVariantMap opts = options;
    opts.insert(QStringLiteral("url"), url);
    opts.insert(QStringLiteral("method"), QStringLiteral("POST"));
    opts.insert(QStringLiteral("body"), body);
    return request(opts, callback);
}

QVariantMap PluginNetScope::download(const QString& url, const QString& destPath,
                                     const QVariantMap& options,
                                     const QJSValue& progressCallback, const QJSValue& doneCallback) {
    QVariantMap opts = options;
    opts.insert(QStringLiteral("url"), url);
    opts.insert(QStringLiteral("method"), QStringLiteral("GET"));
    return startJob(QStringLiteral("GET"), QUrl(url.trimmed()), options.value(QStringLiteral("headers")).toMap(),
                    {}, qBound(5000, options.value(QStringLiteral("timeoutMs"), 600000).toInt(), 1800000),
                    destPath, opts, doneCallback, progressCallback);
}

QVariantMap PluginNetScope::startJob(const QString& method, const QUrl& url, const QVariantMap& headers,
                                     const QByteArray& body, int timeoutMs, const QString& downloadDest,
                                     const QVariantMap& options, const QJSValue& doneCb,
                                     const QJSValue& progressCb) {
    if (!m_context->hasPermission(QStringLiteral("network.http"))) {
        const QString msg = QStringLiteral("缺少权限 network.http（发起网络请求）");
        m_context->reportPermissionDenied(QStringLiteral("network.http"));
        reportImmediateError(std::make_shared<QJSValue>(doneCb), msg);
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), msg}};
    }
    if (!isHttpUrl(url)) {
        reportImmediateError(std::make_shared<QJSValue>(doneCb), QStringLiteral("URL 不合法或仅支持 http/https：") + url.toString());
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("URL 不合法")}};
    }

    const bool isDownload = !downloadDest.isEmpty();
    QString destAbs;
    if (isDownload) {
        // 沙箱路径校验：必须落在插件私有 data 目录或（已授权时）实例目录内
        destAbs = m_context->resolveWritablePath(downloadDest);
        if (destAbs.isEmpty()) {
            const QString msg = QStringLiteral("下载目标路径超出允许目录，或缺少 files.instanceWrite 权限");
            reportImmediateError(std::make_shared<QJSValue>(doneCb), msg);
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), msg}};
        }
        QDir().mkpath(QFileInfo(destAbs).absolutePath());
    }

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(timeoutMs);
    req.setRawHeader("User-Agent", "itsl3-plugin-net/1.3.0");
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it)
        req.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());

    QByteArray finalBody = body;
    if (isDownload || (method != QLatin1String("GET") && method != QLatin1String("HEAD"))) {
        if (!isDownload && body.size() > 4 * 1024 * 1024) {
            reportImmediateError(std::make_shared<QJSValue>(doneCb), QStringLiteral("请求体超过 4 MiB 限制"));
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("请求体过大")}};
        }
    }

    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    Job job;
    job.download = isDownload;
    job.doneCb = doneCb.isCallable() ? std::make_shared<QJSValue>(doneCb) : nullptr;
    job.progressCb = progressCb.isCallable() ? std::make_shared<QJSValue>(progressCb) : nullptr;
    job.expectedSha1 = options.value(QStringLiteral("sha1")).toString().trimmed().toLower();
    job.expectedSha256 = options.value(QStringLiteral("sha256")).toString().trimmed().toLower();

    if (isDownload) {
        // 先写 .part 临时文件，成功且哈希校验通过后再原子重命名到目标文件
        job.partialPath = destAbs + QStringLiteral(".part-") + id.left(8);
        QFile* f = new QFile(job.partialPath, this);
        if (!f->open(QIODevice::WriteOnly)) {
            delete f;
            reportImmediateError(job.doneCb, QStringLiteral("无法写入下载目标文件：") + f->errorString());
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("无法打开写入文件")}};
        }
        job.file = f;
        job.filePath = destAbs;
    }

    QNetworkReply* reply = nullptr;
    if (method == QLatin1String("POST")) reply = m_nam->post(req, finalBody);
    else if (method == QLatin1String("PUT")) reply = m_nam->put(req, finalBody);
    else if (method == QLatin1String("DELETE")) reply = m_nam->deleteResource(req);
    else if (method == QLatin1String("HEAD")) reply = m_nam->head(req);
    else reply = m_nam->get(req);

    job.reply = reply;
    m_jobs.insert(id, job);

    connect(reply, &QNetworkReply::readyRead, this, [this, id]() {
        auto it = m_jobs.find(id);
        if (it == m_jobs.end() || !it->file) return;
        const QByteArray chunk = it->reply->readAll();
        if (!chunk.isEmpty()) it->file->write(chunk);
    });

    connect(reply, &QNetworkReply::downloadProgress, this, [this, id](qint64 received, qint64 total) {
        auto it = m_jobs.find(id);
        if (it == m_jobs.end()) return;
        if (it->progressCb) m_context->invokeCallback(it->progressCb, {received, total});
    });

    connect(reply, &QNetworkReply::finished, this, [this, id]() { finishJob(id); });
    return {{QStringLiteral("ok"), true}, {QStringLiteral("requestId"), id}};
}

void PluginNetScope::finishJob(const QString& id, bool aborted) {
    auto it = m_jobs.find(id);
    if (it == m_jobs.end()) return;
    Job job = it.value();
    m_jobs.erase(it);

    QNetworkReply* reply = job.reply.data();
    QString errorText;
    int status = 0;
    QByteArray bodyBytes;

    if (reply) {
        status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!aborted && reply->error() != QNetworkReply::NoError)
            errorText = cleanErrorText(reply->errorString());
        if (job.download) {
            const QByteArray chunk = reply->readAll();
            if (job.file && !chunk.isEmpty()) job.file->write(chunk);
        } else {
            bodyBytes = reply->read(8 * 1024 * 1024);
        }
    } else {
        aborted = true;
    }

    bool ok = !aborted && errorText.isEmpty() && (status == 0 || (status >= 200 && status < 300));

    if (job.download && job.file) {
        job.file->flush();
        job.file->close();
        const QString partial = job.partialPath;
        delete job.file;
        if (ok) {
            QFile check(partial);
            if (check.open(QIODevice::ReadOnly)) {
                QCryptographicHash h1(QCryptographicHash::Sha1);
                QCryptographicHash h256(QCryptographicHash::Sha256);
                if (!job.expectedSha1.isEmpty()) {
                    h1.addData(&check);
                    check.seek(0);
                }
                if (!job.expectedSha256.isEmpty()) h256.addData(&check);
                check.close();
                if (!job.expectedSha1.isEmpty()
                    && QString::fromLatin1(h1.result().toHex()).toLower() != job.expectedSha1) {
                    ok = false;
                    errorText = QStringLiteral("下载文件 SHA-1 校验不匹配");
                }
                if (ok && !job.expectedSha256.isEmpty()
                    && QString::fromLatin1(h256.result().toHex()).toLower() != job.expectedSha256) {
                    ok = false;
                    errorText = QStringLiteral("下载文件 SHA-256 校验不匹配");
                }
            }
        }
        if (ok) {
            QFile::remove(job.filePath);
            if (!QFile::rename(partial, job.filePath)) {
                ok = false;
                errorText = QStringLiteral("下载完成但移动文件失败");
            }
        }
        if (!ok) QFile::remove(partial);
    }

    if (reply) reply->deleteLater();

    QVariantMap result;
    result.insert(QStringLiteral("ok"), ok);
    result.insert(QStringLiteral("status"), status);
    if (job.download) {
        result.insert(QStringLiteral("path"), job.filePath);
    } else {
        const QString text = QString::fromUtf8(bodyBytes);
        result.insert(QStringLiteral("body"), text.left(8 * 1024 * 1024));
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
        if (doc.isObject()) result.insert(QStringLiteral("json"), doc.object().toVariantMap());
        else if (doc.isArray()) result.insert(QStringLiteral("json"), doc.array().toVariantList());
    }
    if (!ok) {
        if (aborted && errorText.isEmpty()) errorText = QStringLiteral("请求已取消");
        if (errorText.isEmpty()) errorText = QStringLiteral("HTTP 请求失败（状态码 %1）").arg(status);
        result.insert(QStringLiteral("error"), errorText);
    }

    if (job.doneCb) m_context->invokeCallback(job.doneCb, {result});
}

bool PluginNetScope::cancel(const QString& requestId) {
    auto it = m_jobs.find(requestId);
    if (it == m_jobs.end()) return false;
    QPointer<QNetworkReply> reply = it->reply;
    // 标记由 finished 信号统一走清理；若 abort 未触发 finished 则手动兜底
    if (reply) reply->abort();
    if (m_jobs.contains(requestId)) finishJob(requestId, true);
    return true;
}

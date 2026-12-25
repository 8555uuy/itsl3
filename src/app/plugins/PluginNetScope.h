#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QNetworkReply;
class QNetworkAccessManager;
class QFile;
class PluginContext;

/// ctx.net：异步 HTTP 请求与带进度/哈希校验的文件下载。
/// 所有请求随插件停用自动中止；下载目标路径在 C++ 侧经沙箱目录白名单校验。
class PluginNetScope : public QObject {
    Q_OBJECT
public:
    explicit PluginNetScope(PluginContext* ctx, QObject* parent = nullptr);
    ~PluginNetScope() override;

    Q_INVOKABLE QVariantMap request(const QVariantMap& options, const QJSValue& callback);
    Q_INVOKABLE QVariantMap get(const QString& url, const QVariantMap& options, const QJSValue& callback);
    Q_INVOKABLE QVariantMap post(const QString& url, const QVariantMap& body, const QVariantMap& options,
                                const QJSValue& callback);
    Q_INVOKABLE QVariantMap download(const QString& url, const QString& destPath,
                                    const QVariantMap& options,
                                    const QJSValue& progressCallback, const QJSValue& doneCallback);
    Q_INVOKABLE bool cancel(const QString& requestId);

private:
    struct Job {
        QPointer<QNetworkReply> reply;
        QFile* file = nullptr;
        QString filePath;
        QString partialPath;
        bool download = false;
        QString expectedSha1;
        QString expectedSha256;
        std::shared_ptr<QJSValue> doneCb;
        std::shared_ptr<QJSValue> progressCb;
    };

    QVariantMap startJob(const QString& method, const QUrl& url, const QVariantMap& headers,
                         const QByteArray& body, int timeoutMs, const QString& downloadDest,
                         const QVariantMap& options, const QJSValue& doneCb, const QJSValue& progressCb);
    void finishJob(const QString& id, bool aborted = false);
    void reportImmediateError(const std::shared_ptr<QJSValue>& cb, const QString& message);
    static bool isHttpUrl(const QUrl& url);

    PluginContext* m_context;
    QNetworkAccessManager* m_nam = nullptr;
    QHash<QString, Job> m_jobs;
};

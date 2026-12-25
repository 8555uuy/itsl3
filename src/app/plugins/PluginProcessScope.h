#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

class QProcess;
class PluginContext;

/// ctx.processes：托管外部子进程（如 Java 服务端或联机隧道工具）。
/// 统一通过 program + arguments 启动（不经 shell，避免命令注入与空格转义问题）。
/// 子进程输出按行解析并缓存在有界环形缓冲中；插件停用时自动回收全部子进程。
class PluginProcessScope : public QObject {
    Q_OBJECT
public:
    explicit PluginProcessScope(PluginContext* ctx, QObject* parent = nullptr);
    ~PluginProcessScope() override;

    Q_INVOKABLE QVariantMap start(const QVariantMap& options);
    // Shell 异步执行（process.manage 权限）：/bin/sh -c 或 cmd.exe /c，支持超时与回调 {ok, exitCode, stdout, stderr, timedOut}
    Q_INVOKABLE QString exec(const QString& command, const QJSValue& callback);
    Q_INVOKABLE QString exec(const QString& command, const QVariantMap& options, const QJSValue& callback);
    Q_INVOKABLE bool cancelExec(const QString& taskId);
    Q_INVOKABLE bool write(const QString& id, const QString& text);
    Q_INVOKABLE bool stop(const QString& id, int graceTimeoutMs = 5000);
    Q_INVOKABLE bool kill(const QString& id);
    Q_INVOKABLE bool isRunning(const QString& id) const;
    Q_INVOKABLE QVariantList list() const;
    Q_INVOKABLE QVariantList tailLogs(const QString& id, int maxLines = 300) const;

    Q_INVOKABLE QString onOutput(const QString& processId, const QJSValue& callback); // processId 为空表示订阅全部
    Q_INVOKABLE QString onExit(const QString& processId, const QJSValue& callback);

    /// 获取指定进程的 QProcess（供 C++ 层内部检查），不存在时返回 nullptr
    QProcess* findProcess(const QString& id) const;

private:
    struct ProcessEntry {
        QProcess* process = nullptr;
        QStringList args;
        QString program;
        QString cwd;
        QStringList logBuffer;
        bool stopping = false;
        bool exitNotified = false;
    };

    struct OutputSub { QString processId; std::shared_ptr<QJSValue> fn; };
    struct ExitSub { QString processId; std::shared_ptr<QJSValue> fn; };

    void appendOutput(const QString& id, const QByteArray& data, bool isError, QByteArray* partialLine);
    void emitOutputCallbacks(const QString& id, const QVariantMap& lineInfo);
    void emitExitCallbacks(const QString& id, int exitCode, bool crashed);
    void emitExitCallbacksOnce(const QString& id, int exitCode, bool crashed);
    void cleanupEntry(const QString& id);

    static constexpr int kMaxBufferedLines = 2000;
    PluginContext* m_context;
    QHash<QString, ProcessEntry> m_processes;
    QHash<QString, QByteArray> m_partialStdout;
    QHash<QString, QByteArray> m_partialStderr;
    QList<OutputSub> m_outputSubs;
    struct ExecState;
    QList<ExitSub> m_exitSubs;
    QHash<QString, std::shared_ptr<ExecState>> m_execTasks;
    void finishExecTask(const QString& taskId, int exitCode, bool crashed);
};

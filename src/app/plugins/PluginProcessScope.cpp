#include "PluginProcessScope.h"

#include "PluginContext.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QElapsedTimer>
#include <QDateTime>
#include <QSharedPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

namespace {

QStringList toStringList(const QVariant& v, int maxItems = 256) {
    QStringList out;
    for (const QVariant& item : v.toList()) {
        const QString s = item.toString();
        if (s.contains(QChar('\0'))) continue;
        out.append(s);
        if (out.size() >= maxItems) break;
    }
    return out;
}

} // namespace

struct PluginProcessScope::ExecState {
    QPointer<QProcess> proc;
    QPointer<QTimer> timer;
    std::shared_ptr<QJSValue> cb;
    QByteArray out;
    QByteArray err;
    bool timedOut = false;
    bool finished = false;
    qint64 startMs = 0;
};


PluginProcessScope::PluginProcessScope(PluginContext* ctx, QObject* parent)
    : QObject(parent), m_context(ctx) {
    m_context->addCppDisposer([this]() {
        // 插件停用时回收所有子进程：先 terminate，1.5 秒内未退出的强杀并同步等待释放
        const QList<QProcess*> procs = [this]() {
            QList<QProcess*> list;
            for (const auto& entry : m_processes)
                if (entry.process && entry.process->state() != QProcess::NotRunning) list.append(entry.process);
            return list;
        }();
        for (QProcess* p : procs) {
            p->disconnect(this);
            p->terminate();
        }
        for (QProcess* p : procs) {
            if (!p->waitForFinished(1500)) p->kill();
            p->waitForFinished(1500);
            p->deleteLater();
        }
        m_processes.clear();
        for (auto it = m_execTasks.begin(); it != m_execTasks.end(); ++it) {
            it.value()->finished = true;
            it.value()->cb = nullptr;
            if (it.value()->timer) it.value()->timer->stop();
            if (it.value()->proc) {
                it.value()->proc->disconnect(this);
                it.value()->proc->kill();
                it.value()->proc->deleteLater();
            }
        }
        m_execTasks.clear();
        m_outputSubs.clear();
        m_exitSubs.clear();
    });
}

PluginProcessScope::~PluginProcessScope() = default;

QProcess* PluginProcessScope::findProcess(const QString& id) const {
    auto it = m_processes.constFind(id);
    return it != m_processes.constEnd() ? it->process : nullptr;
}

QVariantMap PluginProcessScope::start(const QVariantMap& options) {
    if (m_context->isDisposed()) return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("插件上下文已释放")}};
    if (!m_context->hasPermission(QStringLiteral("process.manage"))) {
        m_context->reportPermissionDenied(QStringLiteral("process.manage"));
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("缺少 process.manage 权限（运行外部程序）")}};
    }

    const QString id = options.value(QStringLiteral("id")).toString().trimmed();
    if (id.isEmpty() || id.size() > 64 || !QRegularExpression(QStringLiteral("^[A-Za-z0-9_.-]+$")).match(id).hasMatch())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("进程 id 需为 1~64 位字母数字、点、下划线或短横线")}};

    auto existing = m_processes.constFind(id);
    if (existing != m_processes.constEnd() && existing->process
        && existing->process->state() != QProcess::NotRunning)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("同 ID 进程已在运行：") + id}};
    if (existing != m_processes.constEnd()) cleanupEntry(id);

    const QString program = options.value(QStringLiteral("program")).toString().trimmed();
    if (program.isEmpty() || program.contains(QChar('\0')))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("program 不能为空")}};

    QString cwd = options.value(QStringLiteral("cwd")).toString().trimmed();
    if (cwd.isEmpty()) cwd = m_context->pluginDataDir();
    // 工作目录必须在沙箱白名单内（插件私有目录或已授权的实例/插件自建目录）
    const QString safeCwd = m_context->resolveWritablePath(cwd);
    if (safeCwd.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("工作目录超出允许范围或缺少 files.instanceWrite 权限")}};
    QDir().mkpath(safeCwd);

    auto* proc = new QProcess(this);
    proc->setProgram(program);
    proc->setArguments(toStringList(options.value(QStringLiteral("args"))));
    proc->setWorkingDirectory(safeCwd);
    proc->setProcessChannelMode(QProcess::SeparateChannels);

    const QVariantMap envMap = options.value(QStringLiteral("env")).toMap();
    if (!envMap.isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (auto it = envMap.constBegin(); it != envMap.constEnd(); ++it) {
            const QString key = it.key();
            if (key.isEmpty() || key.contains(QLatin1Char('='))) continue;
            env.insert(key, it.value().toString());
        }
        proc->setProcessEnvironment(env);
    }

    ProcessEntry entry;
    entry.process = proc;
    entry.program = program;
    entry.args = proc->arguments();
    entry.cwd = safeCwd;
    m_processes.insert(id, entry);
    m_partialStdout.remove(id);
    m_partialStderr.remove(id);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, id]() {
        auto it = m_processes.find(id);
        if (it != m_processes.end() && it->process)
            appendOutput(id, it->process->readAllStandardOutput(), false, &m_partialStdout[id]);
    });
    connect(proc, &QProcess::readyReadStandardError, this, [this, id]() {
        auto it = m_processes.find(id);
        if (it != m_processes.end() && it->process)
            appendOutput(id, it->process->readAllStandardError(), true, &m_partialStderr[id]);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, id](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            emitExitCallbacksOnce(id, -1, true);
            const QVariantMap info{{QStringLiteral("id"), id}, {QStringLiteral("text"), QStringLiteral("[启动失败：找不到程序或无法执行]")}, {QStringLiteral("isError"), true}};
            emitOutputCallbacks(id, info);
        }
    });
    connect(proc, &QProcess::finished, this, [this, id](int exitCode, QProcess::ExitStatus status) {
        // 冲刷剩余不足一行的尾部输出
        auto it = m_processes.find(id);
        if (it != m_processes.end() && it->process) {
            const QByteArray restOut = it->process->readAllStandardOutput() + m_partialStdout.take(id);
            if (!restOut.isEmpty()) { it->logBuffer.append(QString::fromUtf8(restOut)); emitOutputCallbacks(id, {{QStringLiteral("id"), id}, {QStringLiteral("text"), QString::fromUtf8(restOut)}, {QStringLiteral("isError"), false}}); }
            const QByteArray restErr = it->process->readAllStandardError() + m_partialStderr.take(id);
            if (!restErr.isEmpty()) { it->logBuffer.append(QString::fromUtf8(restErr)); emitOutputCallbacks(id, {{QStringLiteral("id"), id}, {QStringLiteral("text"), QString::fromUtf8(restErr)}, {QStringLiteral("isError"), true}}); }
        }
        emitExitCallbacksOnce(id, exitCode, status == QProcess::CrashExit);
        QTimer::singleShot(0, this, [this, id]() {
            // 进程已退出后清理对象（保留最后日志缓冲供 tailLogs 查询）
            auto it = m_processes.find(id);
            if (it != m_processes.end() && it->process && it->process->state() == QProcess::NotRunning) {
                it->process->deleteLater();
                it->process = nullptr;
            }
        });
    });

    // 纯异步启动：FailedToStart 已由 errorOccurred 统一回调退出事件，不在 UI 线程阻塞 waitForStarted
    proc->start();
    return {{QStringLiteral("ok"), true}, {QStringLiteral("id"), id}, {QStringLiteral("pid"), static_cast<double>(proc->processId())}};
}

void PluginProcessScope::appendOutput(const QString& id, const QByteArray& data, bool isError, QByteArray* partialLine) {
    if (data.isEmpty() || !partialLine) return;
    partialLine->append(data);
    int idx = -1;
    while ((idx = partialLine->indexOf('\n')) >= 0) {
        QByteArray line = partialLine->left(idx);
        partialLine->remove(0, idx + 1);
        if (line.endsWith('\r')) line.chop(1);
        if (line.size() > 16384) line = line.left(16384);

        auto it = m_processes.find(id);
        if (it != m_processes.end()) {
            it->logBuffer.append(QString::fromUtf8(line));
            if (it->logBuffer.size() > kMaxBufferedLines)
                it->logBuffer.removeFirst();
        }
        const QVariantMap info{{QStringLiteral("id"), id}, {QStringLiteral("text"), QString::fromUtf8(line)}, {QStringLiteral("isError"), isError}};
        emitOutputCallbacks(id, info);
    }
    if (partialLine->size() > 32768) {
        // 单行无换行超长保护
        const QByteArray chunk = partialLine->left(32768);
        partialLine->remove(0, 32768);
        const QVariantMap info{{QStringLiteral("id"), id}, {QStringLiteral("text"), QString::fromUtf8(chunk)}, {QStringLiteral("isError"), isError}};
        emitOutputCallbacks(id, info);
    }
}

void PluginProcessScope::emitExitCallbacksOnce(const QString& id, int exitCode, bool crashed) {
    auto it = m_processes.find(id);
    if (it != m_processes.end()) {
        if (it->exitNotified) return;
        it->exitNotified = true;
    }
    emitExitCallbacks(id, exitCode, crashed);
}

void PluginProcessScope::emitOutputCallbacks(const QString& id, const QVariantMap& lineInfo) {
    for (const auto& sub : m_outputSubs)
        if (sub.processId.isEmpty() || sub.processId == id)
            m_context->invokeCallback(sub.fn, {lineInfo});
}

void PluginProcessScope::emitExitCallbacks(const QString& id, int exitCode, bool crashed) {
    const QVariantMap info{{QStringLiteral("id"), id}, {QStringLiteral("exitCode"), exitCode}, {QStringLiteral("crashed"), crashed}};
    for (const auto& sub : m_exitSubs)
        if (sub.processId.isEmpty() || sub.processId == id)
            m_context->invokeCallback(sub.fn, {info});
}

bool PluginProcessScope::write(const QString& id, const QString& text) {
    if (m_context->isDisposed() || text.size() > 65536) return false;
    QProcess* proc = findProcess(id);
    if (!proc || proc->state() != QProcess::Running) return false;
    return proc->write(text.toUtf8()) >= 0;
}

bool PluginProcessScope::stop(const QString& id, int graceTimeoutMs) {
    QProcess* proc = findProcess(id);
    if (!proc || proc->state() == QProcess::NotRunning) return false;
    proc->terminate();
    const int grace = qBound(500, graceTimeoutMs, 30000);
    QTimer::singleShot(grace, this, [this, id]() {
        QProcess* p = findProcess(id);
        if (p && p->state() != QProcess::NotRunning) p->kill();
    });
    return true;
}

bool PluginProcessScope::kill(const QString& id) {
    QProcess* proc = findProcess(id);
    if (!proc || proc->state() == QProcess::NotRunning) return false;
    proc->kill();
    return true;
}

bool PluginProcessScope::isRunning(const QString& id) const {
    QProcess* proc = findProcess(id);
    return proc && proc->state() != QProcess::NotRunning;
}

QVariantList PluginProcessScope::list() const {
    QVariantList out;
    for (auto it = m_processes.constBegin(); it != m_processes.constEnd(); ++it) {
        QProcess* p = it->process;
        const bool running = p && p->state() != QProcess::NotRunning;
        out.append(QVariantMap{
            {QStringLiteral("id"), it.key()},
            {QStringLiteral("pid"), running ? static_cast<double>(p->processId()) : 0.0},
            {QStringLiteral("running"), running},
            {QStringLiteral("program"), it->program},
            {QStringLiteral("cwd"), it->cwd},
            {QStringLiteral("args"), it->args},
        });
    }
    return out;
}

QVariantList PluginProcessScope::tailLogs(const QString& id, int maxLines) const {
    QVariantList out;
    auto it = m_processes.constFind(id);
    if (it == m_processes.constEnd()) return out;
    const int count = qBound(1, maxLines, kMaxBufferedLines);
    const QStringList& buf = it->logBuffer;
    const int start = qMax(0, buf.size() - count);
    for (int i = start; i < buf.size(); ++i) out.append(buf.at(i));
    return out;
}

QString PluginProcessScope::onOutput(const QString& processId, const QJSValue& callback) {
    if (!callback.isCallable()) return {};
    m_outputSubs.append({processId, std::make_shared<QJSValue>(callback)});
    return processId;
}

QString PluginProcessScope::onExit(const QString& processId, const QJSValue& callback) {
    if (!callback.isCallable()) return {};
    m_exitSubs.append({processId, std::make_shared<QJSValue>(callback)});
    return processId;
}

void PluginProcessScope::cleanupEntry(const QString& id) {
    auto it = m_processes.find(id);
    if (it == m_processes.end()) return;
    if (it->process) {
        it->process->disconnect(this);
        if (it->process->state() != QProcess::NotRunning) {
            it->process->kill();
            it->process->waitForFinished(2000);
        }
        it->process->deleteLater();
    }
    m_processes.erase(it);
}

QString PluginProcessScope::exec(const QString& command, const QJSValue& callback) {
    return exec(command, QVariantMap(), callback);
}

QString PluginProcessScope::exec(const QString& command, const QVariantMap& options, const QJSValue& callback) {
    if (m_context->isDisposed() || command.trimmed().isEmpty() || command.contains(QChar('\0'))) return {};
    if (!m_context->hasPermission(QStringLiteral("process.manage"))) {
        m_context->reportPermissionDenied(QStringLiteral("process.manage"));
        return {};
    }
    if (!callback.isCallable()) return {};

    QString cwd = options.value(QStringLiteral("cwd")).toString().trimmed();
    if (cwd.isEmpty()) cwd = m_context->pluginDataDir();
    const QString safeCwd = m_context->resolveWritablePath(cwd);
    if (safeCwd.isEmpty())
        return {};
    QDir().mkpath(safeCwd);

    auto* proc = new QProcess(this);
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
#ifdef Q_OS_WIN
    proc->setProgram(QStringLiteral("cmd.exe"));
    proc->setArguments({QStringLiteral("/c"), command});
#else
    proc->setProgram(QStringLiteral("/bin/sh"));
    proc->setArguments({QStringLiteral("-c"), command});
#endif
    proc->setWorkingDirectory(safeCwd);
    proc->setProcessChannelMode(QProcess::SeparateChannels);

    const QVariantMap envMap = options.value(QStringLiteral("env")).toMap();
    if (!envMap.isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (auto it = envMap.constBegin(); it != envMap.constEnd(); ++it)
            env.insert(it.key(), it.value().toString());
        proc->setProcessEnvironment(env);
    }

    const QString taskId = QUuid::createUuid().toString(QUuid::WithoutBraces).left(16);
    auto state = std::make_shared<ExecState>();
    state->proc = proc;
    state->timer = timer;
    state->cb = std::make_shared<QJSValue>(callback);
    state->startMs = QDateTime::currentMSecsSinceEpoch();
    m_execTasks.insert(taskId, state);

    constexpr int kMaxExecOutput = 4 * 1024 * 1024;
    connect(proc, &QProcess::readyReadStandardOutput, this, [state]() {
        state->out.append(state->proc ? state->proc->readAllStandardOutput() : QByteArray());
        if (state->out.size() > kMaxExecOutput) state->out = state->out.left(kMaxExecOutput);
    });
    connect(proc, &QProcess::readyReadStandardError, this, [state]() {
        state->err.append(state->proc ? state->proc->readAllStandardError() : QByteArray());
        if (state->err.size() > kMaxExecOutput) state->err = state->err.left(kMaxExecOutput);
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, taskId](int exitCode, QProcess::ExitStatus) { finishExecTask(taskId, exitCode, false); });
    connect(proc, &QProcess::errorOccurred, this, [this, taskId](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) finishExecTask(taskId, -1, true);
    });
    connect(timer, &QTimer::timeout, this, [this, taskId, state]() {
        state->timedOut = true;
        if (state->proc) state->proc->kill();
        // 兜底：若 2 秒后仍未退出则直接按超时结束并回收
        QTimer::singleShot(2000, this, [this, taskId]() { finishExecTask(taskId, -1, true); });
    });

    const int timeoutMs = qBound(500, options.value(QStringLiteral("timeoutMs"), 30000).toInt(), 600000);
    timer->start(timeoutMs);
    proc->start();
    return taskId;
}

void PluginProcessScope::finishExecTask(const QString& taskId, int exitCode, bool crashed) {
    auto it = m_execTasks.find(taskId);
    if (it == m_execTasks.end()) return;
    auto state = it.value();
    if (state->finished) return;
    state->finished = true;
    m_execTasks.erase(it);

    if (state->proc) {
        state->out.append(state->proc->readAllStandardOutput());
        state->err.append(state->proc->readAllStandardError());
        if (state->out.size() > 4 * 1024 * 1024) state->out = state->out.left(4 * 1024 * 1024);
        if (state->err.size() > 4 * 1024 * 1024) state->err = state->err.left(4 * 1024 * 1024);
    }
    if (state->timer) { state->timer->stop(); state->timer->deleteLater(); }
    if (state->proc) { state->proc->disconnect(this); state->proc->deleteLater(); }

    const int duration = static_cast<int>(QDateTime::currentMSecsSinceEpoch() - state->startMs);
    const QVariantMap result{
        {QStringLiteral("ok"), !state->timedOut && !crashed && exitCode == 0},
        {QStringLiteral("exitCode"), exitCode},
        {QStringLiteral("stdout"), QString::fromUtf8(state->out)},
        {QStringLiteral("stderr"), QString::fromUtf8(state->err)},
        {QStringLiteral("timedOut"), state->timedOut},
        {QStringLiteral("durationMs"), duration},
    };
    if (state->cb && !m_context->isDisposed()) m_context->invokeCallback(state->cb, {result});
    state->cb.reset();
}

bool PluginProcessScope::cancelExec(const QString& taskId) {
    auto it = m_execTasks.constFind(taskId);
    if (it == m_execTasks.constEnd()) return false;
    if (it.value()->proc) it.value()->proc->kill();
    finishExecTask(taskId, -1, true);
    return true;
}

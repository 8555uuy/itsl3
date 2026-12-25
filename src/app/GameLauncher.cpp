#include "GameLauncher.h"
#include "AppPaths.h"
#include "launch/LaunchHookRegistry.h"
#include "launch/NativesExtractor.h"
#include <QFileInfo>
#include <QProcessEnvironment>

GameLauncher::GameLauncher(QObject* parent) : QObject(parent) {}

GameLauncher::~GameLauncher() {
    detachAll();
}

LaunchCommandResult GameLauncher::buildCommand(const LaunchBuildSpec& spec, QStringList* environmentOverrides) const {
    LaunchCommandResult result = LaunchCommandBuilder::build(spec);
    if (!result.ok) return result;

    QHash<QString, QString> hookEnv;
    if (m_hooks && !m_hooks->isEmpty()) {
        LaunchHookContext hookContext;
        hookContext.versionId = spec.versionId;
        hookContext.gameVersion = spec.gameVersion.isEmpty() ? spec.versionId : spec.gameVersion;
        hookContext.instanceDir = spec.instanceDir;
        hookContext.javaPath = spec.javaPath;
        hookContext.account = spec.account;
        QString hookError;
        if (!m_hooks->applyToArguments(result.arguments, result.mainClass, hookContext, hookError, hookEnv)) {
            result.ok = false;
            result.error = hookError;
            return result;
        }
    }
    if (environmentOverrides) {
        environmentOverrides->clear();
        for (auto it = hookEnv.constBegin(); it != hookEnv.constEnd(); ++it) {
            environmentOverrides->append(it.key() + QLatin1Char('=') + it.value());
        }
    }
    return result;
}

bool GameLauncher::launch(const LaunchBuildSpec& spec) {
    const auto fail = [this](const QString& message) {
        emit startFailed(message);
        return false;
    };
    if (isRunning(spec.versionId)) return fail(QStringLiteral("实例正在运行中，请先关闭当前游戏窗口再启动：") + spec.versionId);

    QString nativesError;
    if (!NativesExtractor::extract(spec.resolvedJson, spec.librariesDir, spec.nativesDir, &nativesError)) {
        return fail(QStringLiteral("游戏本地库（natives）准备失败，请点击“校验并修复文件”后重试：\n") + nativesError);
    }

    // 语言与离线皮肤写入属于启动期副作用，预览/导出脚本不会修改玩家文件
    LaunchCommandBuilder::ensureDefaultLanguage(spec.instanceDir, LaunchCommandBuilder::defaultLanguageCode(spec.resolvedJson));
    if (!spec.offlineSkinPng.trimmed().isEmpty() && QFileInfo::exists(spec.offlineSkinPng)) {
        LaunchCommandBuilder::applyOfflineSkinPack(spec.instanceDir, spec.offlineSkinPng, spec.offlineSkinSlim,
                                                   LaunchCommandBuilder::resourcePackFormat(spec.resolvedJson), nullptr);
    }

    QStringList envOverrides;
    const LaunchCommandResult cmd = buildCommand(spec, &envOverrides);
    if (!cmd.ok) return fail(cmd.error);

    auto session = std::make_shared<Session>();
    session->logPath = AppPaths::logsDir() + QLatin1Char('/') + spec.versionId + QLatin1Char('-')
                       + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss")) + QStringLiteral(".log");
    session->instanceDir = spec.instanceDir;
    session->startedAt = QDateTime::currentDateTime();
    session->logFile.setFileName(session->logPath);
    if (!session->logFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
        return fail(QStringLiteral("无法写入启动日志文件：") + session->logPath);
    }

    auto* process = new QProcess(this);
    session->process = process;
    process->setWorkingDirectory(cmd.workingDirectory);
    if (!envOverrides.isEmpty()) {
        auto env = QProcessEnvironment::systemEnvironment();
        for (const QString& pair : envOverrides) {
            const int eq = pair.indexOf(QLatin1Char('='));
            if (eq > 0) env.insert(pair.left(eq), pair.mid(eq + 1));
        }
        process->setProcessEnvironment(env);
    }
    process->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    // 防止 java.exe 控制台黑窗闪现（stdout/stderr 已由管道捕获到日志文件）
    process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= 0x08000000;
    });
#endif

    connect(process, &QProcess::readyReadStandardOutput, this, [session]() {
        const QByteArray chunk = session->process->readAllStandardOutput();
        if (chunk.isEmpty()) return;
        if (session->logFile.isOpen()) {
            session->logFile.write(chunk);
            session->logFile.flush();
        }
        session->tail.append(chunk);
        if (session->tail.size() > 512 * 1024) session->tail = session->tail.right(512 * 1024);
    });

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, versionId = spec.versionId, session](int exitCode, QProcess::ExitStatus status) {
                finishSession(versionId, session, exitCode, status);
            });
    connect(process, &QProcess::errorOccurred, this,
            [this, versionId = spec.versionId, session](QProcess::ProcessError error) {
                if (error != QProcess::FailedToStart) return;
                const QString logPath = session->logPath;
                if (session->logFile.isOpen()) session->logFile.close();
                m_sessions.remove(versionId);
                session->process->deleteLater();
                emit runningChanged();
                emit startFailed(QStringLiteral("Java 启动失败，请检查 Java 路径与运行时是否正确；日志路径：") + logPath);
            });

    m_sessions.insert(spec.versionId, session);
    connect(process, &QProcess::started, this, [this, versionId = spec.versionId, session]() {
        if (!m_sessions.contains(versionId)) return;
        emit runningChanged();
        emit gameStarted(versionId, session->logPath);
    });
    process->setProgram(cmd.program);
    process->setArguments(cmd.arguments);
    process->start();
    emit runningChanged();
    return true;
}

void GameLauncher::finishSession(const QString& versionId, const std::shared_ptr<Session>& session,
                                 int exitCode, QProcess::ExitStatus status) {
    if (m_detaching.remove(versionId)) return;
    if (!m_sessions.contains(versionId)) return;

    const QByteArray rest = session->process->readAllStandardOutput();
    if (!rest.isEmpty()) {
        if (session->logFile.isOpen()) session->logFile.write(rest);
        session->tail.append(rest);
    }
    if (session->logFile.isOpen()) {
        session->logFile.flush();
        session->logFile.close();
    }

    bool crashed = (status != QProcess::NormalExit) || exitCode != 0;
    const QString logText = QString::fromUtf8(session->tail);
    if (logText.contains(QStringLiteral("Crash report saved to"), Qt::CaseInsensitive)
        || logText.contains(QStringLiteral("This crash report has been saved to"), Qt::CaseInsensitive)) {
        crashed = true;
    }

    m_sessions.remove(versionId);
    session->process->deleteLater();
    emit runningChanged();
    emit gameExited(versionId, exitCode, crashed, session->logPath);
}

bool GameLauncher::isRunning(const QString& versionId) const {
    return m_sessions.contains(versionId);
}

QStringList GameLauncher::runningIds() const {
    return m_sessions.keys();
}

bool GameLauncher::terminate(const QString& versionId) {
    auto it = m_sessions.find(versionId);
    if (it == m_sessions.end()) return false;
    QProcess* process = it.value()->process;
    if (!process) return false;
    process->kill();
    return true;
}

void GameLauncher::detachAll() {
    // 启动器退出时不析构 QProcess（QProcess 析构会 kill 子进程），让游戏独立继续运行
    for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it) {
        QProcess* process = it.value()->process;
        m_detaching.insert(it.key());
        if (process) {
            process->disconnect(this);
            process->setParent(nullptr);
        }
        if (it.value()->logFile.isOpen()) it.value()->logFile.close();
    }
    m_sessions.clear();
}

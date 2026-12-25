#pragma once
#include "launch/LaunchCommandBuilder.h"
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QSet>
#include <memory>

class LaunchHookRegistry;

class GameLauncher : public QObject {
    Q_OBJECT
public:
    explicit GameLauncher(QObject* parent = nullptr);
    ~GameLauncher() override;

    // 非拥有指针：注册表由调用方（Backend）持有并保证生命周期长于 launcher
    void setHookRegistry(LaunchHookRegistry* hooks) { m_hooks = hooks; }
    LaunchHookRegistry* hookRegistry() const { return m_hooks; }

    bool launch(const LaunchBuildSpec& spec);
    bool isRunning(const QString& versionId) const;
    QStringList runningIds() const;
    bool terminate(const QString& versionId);

    // 构建最终命令（含参数构造与启动钩子），供启动预览与导出脚本使用
    LaunchCommandResult buildCommand(const LaunchBuildSpec& spec, QStringList* environmentOverrides = nullptr) const;

    // 启动器自身退出前调用：断开跟踪但不杀死游戏进程，让游戏独立继续运行
    void detachAll();

signals:
    void gameStarted(const QString& versionId, const QString& logPath);
    void gameExited(const QString& versionId, int exitCode, bool crashed, const QString& logPath);
    void startFailed(const QString& message);
    void runningChanged();

private:
    struct Session {
        QProcess* process = nullptr;
        QFile logFile;
        QString logPath;
        QString instanceDir;
        QDateTime startedAt;
        QByteArray tail;
    };

    void finishSession(const QString& versionId, const std::shared_ptr<Session>& session,
                       int exitCode, QProcess::ExitStatus status);

    LaunchHookRegistry* m_hooks = nullptr;
    QHash<QString, std::shared_ptr<Session>> m_sessions;
    QSet<QString> m_detaching;
};

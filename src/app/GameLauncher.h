#pragma once
#include <QHash>
#include <QJsonObject>
#include <QObject>

class LaunchHookRegistry;

class GameLauncher : public QObject {
    Q_OBJECT
public:
    explicit GameLauncher(QObject* parent = nullptr);
    // 非拥有指针：注册表由调用方（Backend）持有并保证生命周期长于 launcher
    void setHookRegistry(LaunchHookRegistry* hooks) { m_hooks = hooks; }
    LaunchHookRegistry* hookRegistry() const { return m_hooks; }
    Q_INVOKABLE bool launch(const QString& versionId, const QJsonObject& account,
                            const QString& javaPath, int memoryMb, int width, int height);

signals:
    void gameStarted(const QString& versionId, const QString& logPath);
    void startFailed(const QString& message);

private:
    static QStringList argumentValues(const QJsonArray& arguments, const QHash<QString, bool>& features);
    LaunchHookRegistry* m_hooks = nullptr;
};

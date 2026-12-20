#pragma once
#include <QHash>
#include <QJsonObject>
#include <QObject>

class GameLauncher : public QObject {
    Q_OBJECT
public:
    explicit GameLauncher(QObject* parent = nullptr);
    Q_INVOKABLE bool launch(const QString& versionId, const QJsonObject& account,
                            const QString& javaPath, int memoryMb, int width, int height);

signals:
    void gameStarted(const QString& versionId, const QString& logPath);
    void startFailed(const QString& message);

private:
    static QStringList argumentValues(const QJsonArray& arguments, const QHash<QString, bool>& features);
};

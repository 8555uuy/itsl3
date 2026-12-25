#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <functional>

struct PluginHostServices {
    QString appVersion;
    std::function<QVariantList()> listInstances;
    std::function<bool(const QString&)> launchInstance;
    std::function<QString()> currentAccountName;
};

/// 暴露给 QML 插件的受控宿主接口（context property 名称：host）。
/// 敏感能力按用户批准的权限逐方法校验；插件不直接拿到 Backend 指针。
class PluginHostApi : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString pluginId READ pluginId CONSTANT)
    Q_PROPERTY(QString pluginName READ pluginName CONSTANT)
    Q_PROPERTY(QString pluginVersion READ pluginVersion CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QStringList permissions READ permissions CONSTANT)

public:
    PluginHostApi(const QString& pluginId, const QString& pluginName, const QString& pluginVersion,
                  const QStringList& grantedPermissions,
                  const QString& storageFilePath, const PluginHostServices& services, QObject* parent = nullptr);

    QString pluginId() const { return m_pluginId; }
    QString pluginName() const { return m_pluginName; }
    QString pluginVersion() const { return m_pluginVersion; }
    QString appVersion() const { return m_services.appVersion; }
    QStringList permissions() const { return m_permissions; }

    Q_INVOKABLE bool hasPermission(const QString& name) const;
    Q_INVOKABLE QVariantList getInstances();
    Q_INVOKABLE bool launchInstance(const QString& instanceId);
    Q_INVOKABLE QString currentAccountName();
    Q_INVOKABLE bool openUrl(const QString& url);

    Q_INVOKABLE QVariant getStorage(const QString& key, const QVariant& fallback = QVariant()) const;
    Q_INVOKABLE bool setStorage(const QString& key, const QVariant& value);

    Q_INVOKABLE void notify(const QString& message);
    Q_INVOKABLE void navigate(const QString& pageId);

signals:
    void noticeRequested(const QString& message, bool error);
    void navigateRequested(const QString& pageId);

private:
    bool requirePermission(const QString& name);
    bool loadStorage();

    QString m_pluginId;
    QString m_pluginName;
    QString m_pluginVersion;
        QStringList m_permissions;
    QString m_storageFilePath;
    PluginHostServices m_services;
    QJsonObject m_storage;
};

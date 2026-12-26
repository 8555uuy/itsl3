#pragma once

#include <QHash>
#include <QJSValue>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class PluginContext;

/// 启动器级命令中枢：插件通过 ctx.commands 注册的命令统一在此索引，供插件互相调用与宿主命令面板展示执行。
class PluginCommandHub : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList commands READ commands NOTIFY commandsChanged)

public:
    explicit PluginCommandHub(QObject* parent = nullptr);

    QVariantList commands() const;
    Q_INVOKABLE QVariantList listCommands() const { return commands(); }
    Q_INVOKABLE QVariantMap executeCommandDetailed(const QString& id, const QVariantList& args = {});
    Q_INVOKABLE QVariant executeCommand(const QString& id, const QVariantList& args = {});

    QString registerCommand(const QString& id, const QVariantMap& options,
                            PluginContext* owner, const QJSValue& fn, QString* error = nullptr);
    bool removeByHandle(const QString& handle);
    void removeAllForPlugin(const QString& pluginId);

signals:
    void commandsChanged();
    void noticeRequested(const QString& message, bool error);

private:
    struct Entry {
        QString handle;
        QString id;
        QString title;
        QString description;
        QString pluginId;
        QPointer<PluginContext> owner;
        std::shared_ptr<QJSValue> fn;
    };
    mutable QMutex m_mutex;
    QHash<QString, Entry> m_entries; // key = handle
};

/// ctx.commands：注册/注销/执行命令，插件上下文销毁时自动注销本插件注册的全部命令。
class PluginCommandScope : public QObject {
    Q_OBJECT
public:
    explicit PluginCommandScope(PluginContext* ctx, PluginCommandHub* sharedHub, QObject* parent = nullptr);

    Q_INVOKABLE QString registerCommand(const QString& id, const QJSValue& handler,
                                        const QVariantMap& options = {});
    Q_INVOKABLE bool removeCommand(const QString& handle);
    Q_INVOKABLE QVariant executeCommand(const QString& id, const QVariantList& args = {});
    Q_INVOKABLE QVariantList listCommands() const;

private:
    PluginContext* m_context;
    QPointer<PluginCommandHub> m_hub;
    QSet<QString> m_handles;
};

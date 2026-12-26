#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class PluginContext;

/// 宿主级声明式 UI 注册中心：持有各插件注册的视图定义、最新组件树、回调引用与页面接管关系。
/// 生命周期由 PluginManager 管理；插件停用时通过 removeViewsByContext 清除全部注册项与 JS 引用。
class PluginUiHub : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList navPages READ navPages NOTIFY navPagesChanged)
    Q_PROPERTY(QVariantList overridePages READ overridePages NOTIFY pageOverridesChanged)
    Q_PROPERTY(QVariantMap pageOverrides READ pageOverrides NOTIFY pageOverridesChanged)
    Q_PROPERTY(int slotRevision READ slotRevision NOTIFY slotItemsChanged)
    Q_PROPERTY(QVariantMap activeDialog READ activeDialog NOTIFY activeDialogChanged)

public:
    explicit PluginUiHub(QObject* parent = nullptr);

    QVariantList navPages() const;
    QVariantList overridePages() const;
    QVariantMap pageOverrides() const;
    int slotRevision() const { return m_slotRevision; }
    QVariantMap activeDialog() const;

    Q_INVOKABLE QVariantList slotItems(const QString& slotName) const;
    Q_INVOKABLE QVariantMap viewTree(const QString& handle) const;
    Q_INVOKABLE bool triggerEvent(const QString& handle, const QString& callbackId, const QVariantList& args = {});

    Q_INVOKABLE void openSlotDialog(const QString& handle, const QVariantMap& props = {});
    Q_INVOKABLE void closeDialog();

    // 一键恢复所有被插件接管的内置页面（禁用全部 override，不卸载插件）
    Q_INVOKABLE int restoreAllOverrides();
    static QStringList overridableBuiltinPages();

    // 以下方法供插件侧 PluginUiScope 调用
    QString registerView(PluginContext* ctx, const QString& kind, const QString& viewKey,
                         const QVariantMap& options, const QString& slotName = {}, const QString& targetPage = {});
    bool updateView(PluginContext* ctx, const QString& handle);
    bool setViewProps(PluginContext* ctx, const QString& handle, const QVariantMap& props);
    bool patchNode(PluginContext* ctx, const QString& handle, const QString& key, const QVariantMap& props);
    bool appendLog(PluginContext* ctx, const QString& handle, const QString& key, const QString& line, int maxLines);
    void removeViewsByContext(PluginContext* ctx);
    static QString routeIdForHandle(const QString& handle);

signals:
    void navPagesChanged();
    void pageOverridesChanged();
    void slotItemsChanged();
    void activeDialogChanged();
    void viewTreeChanged(const QString& handle);
    void nodePatched(const QString& handle, const QString& key, const QVariantMap& props);
    void logAppended(const QString& handle, const QString& key, const QString& line, int maxLines);

private:
    struct ViewEntry {
        QString handle;
        QString pluginId;
        QString kind;         // page / override / slot / dialog
        QString viewKey;
        QString slotName;
        QString targetPage;   // override 时的内置 pageId
        QString routeId;      // 侧边栏页面路由 id（pui:...）
        QString title;
        QString subtitle;
        QString icon;
        QString group;
        QString label;        // 插槽按钮文字
        QPointer<PluginContext> owner;
        std::shared_ptr<QJSValue> renderFn;
        QVariantMap renderProps;
        QVariantMap tree;
        QHash<QString, QStringList> logBuffers; // logView 节点 key -> 当前日志行
        QHash<QString, std::shared_ptr<QJSValue>> callbacks;
    };

    ViewEntry* findOwned(PluginContext* ctx, const QString& handle);
    const ViewEntry* findView(const QString& handle) const;
    ViewEntry* findView(const QString& handle);
    bool renderEntryByHandle(const QString& handle);
    void closeDialogInternal(bool force);
    QVariantMap decorateTreeWithLogs(const ViewEntry& entry) const;

    QList<ViewEntry> m_views; // 数量少（每插件数个视图），列表遍历足够快且指针稳定通过 handle 查找
    QHash<QString, QString> m_pageOverrides; // builtinPageId -> handle
    int m_slotRevision = 0;
    QString m_activeDialogHandle;
    int m_nextPatchCbSeq = 1000000;

    friend class PluginUiScope;
};

/// ctx.ui：受控通知、导航与声明式界面注册/更新。
class PluginUiScope : public QObject {
    Q_OBJECT
public:
    explicit PluginUiScope(PluginContext* ctx, PluginUiHub* hub, QObject* parent = nullptr);

    Q_INVOKABLE void notify(const QString& message, bool error = false);
    Q_INVOKABLE void navigate(const QString& pageId);

    Q_INVOKABLE QString registerPage(const QVariantMap& options);
    Q_INVOKABLE QString overridePage(const QString& builtinPageId, const QVariantMap& options);
    Q_INVOKABLE QString registerSlot(const QString& slotName, const QVariantMap& options);
    Q_INVOKABLE QString openDialog(const QVariantMap& options);
    Q_INVOKABLE bool closeDialog();

    Q_INVOKABLE bool update(const QString& handle);
    Q_INVOKABLE bool setProps(const QString& handle, const QVariantMap& props);
    Q_INVOKABLE bool patchNode(const QString& handle, const QString& key, const QVariantMap& props);
    Q_INVOKABLE bool appendLog(const QString& handle, const QString& key, const QString& line, int maxLines = 2000);
    Q_INVOKABLE QString routeIdFor(const QString& handle) const;

private:
    PluginContext* m_context;
    QPointer<PluginUiHub> m_hub;
};

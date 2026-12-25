#pragma once

#include <QQuickItem>
#include <QUrl>
#include <QVariantMap>

class QQmlComponent;
class QQmlContext;

/// 在独立 QQmlContext 中加载插件入口 QML 的容器。
/// 隔离全局 backend / glassShatter 上下文对象，只提供 host（PluginHostApi）、
/// pluginInfo（清单信息）与可选的 appTheme（主题色板）。
class PluginView : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QObject* hostApi READ hostApi WRITE setHostApi NOTIFY hostApiChanged)
    Q_PROPERTY(QVariantMap pluginInfo READ pluginInfo WRITE setPluginInfo NOTIFY pluginInfoChanged)
    Q_PROPERTY(QObject* themeObject READ themeObject WRITE setThemeObject NOTIFY themeObjectChanged)
    Q_PROPERTY(QObject* pluginContext READ pluginContext WRITE setPluginContext NOTIFY pluginContextChanged)

public:
    explicit PluginView(QQuickItem* parent = nullptr);
    ~PluginView() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl& source);

    QObject* hostApi() const { return m_hostApi; }
    void setHostApi(QObject* api);

    QVariantMap pluginInfo() const { return m_pluginInfo; }
    void setPluginInfo(const QVariantMap& info);

    QObject* themeObject() const { return m_themeObject; }
    void setThemeObject(QObject* theme);

    QObject* pluginContext() const { return m_pluginContext; }
    void setPluginContext(QObject* ctx);

    void componentComplete() override;
    Q_INVOKABLE void reload();

signals:
    void sourceChanged();
    void hostApiChanged();
    void pluginInfoChanged();
    void themeObjectChanged();
    void pluginContextChanged();
    void loaded();
    void loadFailed(const QString& message);

private:
    void clearLoaded();

    QUrl m_source;
    QObject* m_hostApi = nullptr;
    QVariantMap m_pluginInfo;
    QObject* m_themeObject = nullptr;
    QObject* m_pluginContext = nullptr;
    QQmlComponent* m_component = nullptr;
    QQmlContext* m_context = nullptr;
    QQuickItem* m_item = nullptr;
    bool m_completed = false;
};

#include "PluginView.h"
#include "PluginHostApi.h"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQmlProperty>
#include <QPointer>

PluginView::PluginView(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, false);
}

PluginView::~PluginView() {
    clearLoaded();
}

void PluginView::setSource(const QUrl& source) {
    if (m_source == source) return;
    m_source = source;
    emit sourceChanged();
    if (m_completed) reload();
}

void PluginView::setHostApi(QObject* api) {
    if (m_hostApi == api) return;
    m_hostApi = api;
    emit hostApiChanged();
    if (m_completed && m_item) reload();
}

void PluginView::setPluginInfo(const QVariantMap& info) {
    if (m_pluginInfo == info) return;
    m_pluginInfo = info;
    emit pluginInfoChanged();
}

void PluginView::setThemeObject(QObject* theme) {
    if (m_themeObject == theme) return;
    m_themeObject = theme;
    emit themeObjectChanged();
}

void PluginView::componentComplete() {
    QQuickItem::componentComplete();
    m_completed = true;
    if (!m_source.isEmpty()) reload();
}

void PluginView::clearLoaded() {
    if (m_item) {
        m_item->setParentItem(nullptr);
        delete m_item;
        m_item = nullptr;
    }
    delete m_context;
    m_context = nullptr;
    delete m_component;
    m_component = nullptr;
}

void PluginView::setPluginContext(QObject* ctx) {
    if (m_pluginContext == ctx) return;
    m_pluginContext = ctx;
    emit pluginContextChanged();
}

void PluginView::reload() {
    clearLoaded();
    if (!m_completed || m_source.isEmpty()) return;

    QQmlEngine* engine = qmlEngine(this);
    if (!engine) {
        emit loadFailed(QStringLiteral("QML 引擎尚未就绪"));
        return;
    }

    m_component = new QQmlComponent(engine, m_source, QQmlComponent::PreferSynchronous);
    if (m_component->status() != QQmlComponent::Ready) {
        QStringList messages;
        for (const QQmlError& e : m_component->errors()) messages.append(e.toString());
        const QString message = messages.isEmpty()
                                    ? QStringLiteral("QML 编译失败：") + m_source.toLocalFile()
                                    : messages.join(QStringLiteral("\n"));
        clearLoaded();
        emit loadFailed(message);
        return;
    }

    if (auto* host = qobject_cast<PluginHostApi*>(m_hostApi)) host->setQmlEngine(engine);

    // 独立上下文：不继承 Main.qml 的 backend 等上下文对象
    m_context = new QQmlContext(engine, this);
    m_context->setContextProperty(QStringLiteral("host"), m_hostApi);
    m_context->setContextProperty(QStringLiteral("pluginInfo"), m_pluginInfo);
    m_context->setContextProperty(QStringLiteral("appTheme"), m_themeObject);
    if (m_pluginContext) m_context->setContextProperty(QStringLiteral("ctx"), m_pluginContext);
    m_context->setContextProperty(QStringLiteral("backend"), static_cast<QObject*>(nullptr));

    QObject* object = m_component->create(m_context);
    if (!object || m_component->status() == QQmlComponent::Error) {
        QStringList messages;
        for (const QQmlError& e : m_component->errors()) messages.append(e.toString());
        if (object) object->deleteLater();
        clearLoaded();
        emit loadFailed(messages.isEmpty() ? QStringLiteral("插件页面创建失败")
                                          : messages.join(QStringLiteral("\n")));
        return;
    }

    m_item = qobject_cast<QQuickItem*>(object);
    if (!m_item) {
        object->deleteLater();
        clearLoaded();
        emit loadFailed(QStringLiteral("插件入口根元素必须是可视 Item（不能是 QtObject 等非可视化对象）"));
        return;
    }
    m_item->setParent(this);
    m_item->setParentItem(this);
    QQmlProperty::write(m_item, QStringLiteral("anchors.fill"), QVariant::fromValue(static_cast<QQuickItem*>(this)));
    emit loaded();
}

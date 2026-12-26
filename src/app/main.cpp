#include "Backend.h"
#include "GlassShatter.h"
#include "plugins/PluginView.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QFont>
#include <QFontDatabase>
#include <QWindow>
#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {
QIcon buildAppIcon() {
    // 多尺寸图标（16~128px）：避免单张超大尺寸图标超出 X11 属性长度限制，同时保证各 DPI 下清晰
    QIcon icon;
    for (int s : {16, 24, 32, 48, 64, 128})
        icon.addFile(QStringLiteral(":/appicon/app-icon-%1.png").arg(s), QSize(s, s));
    return icon;
}

QString preferredUiFont() {
    const QStringList families = QFontDatabase::families();
#if defined(Q_OS_WIN)
    const QStringList candidates = {"Microsoft YaHei UI", "Microsoft YaHei", "Segoe UI"};
#elif defined(Q_OS_MACOS)
    const QStringList candidates = {"PingFang SC", "Hiragino Sans GB", "Helvetica Neue"};
#else
    const QStringList candidates = {"Noto Sans CJK SC", "Source Han Sans SC", "WenQuanYi Micro Hei", "DejaVu Sans"};
#endif
    for (const auto& name : candidates) {
        if (families.contains(name)) return name;
    }
    return {};
}
} // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    // 应用图标：任务栏、Alt+Tab 与 Windows 窗口图标均取自该图标（exe 另内嵌 .ico 资源）
    app.setWindowIcon(buildAppIcon());
    // 无边框窗口 + 关闭碎裂动画需要窗口带 alpha 通道（缝隙透出桌面）
    QQuickWindow::setDefaultAlphaBuffer(true);
    if (const QString family = preferredUiFont(); !family.isEmpty()) {
        QFont font = app.font();
        font.setFamily(family);
        font.setPixelSize(13);
        font.setHintingPreference(QFont::PreferNoHinting);
        app.setFont(font);
    }
    QCoreApplication::setOrganizationName("itsl3");
    QCoreApplication::setApplicationName("itsl3");
#ifdef ITSL3_VERSION
    QCoreApplication::setApplicationVersion(ITSL3_VERSION);
#else
    QCoreApplication::setApplicationVersion("0.0.0");
#endif

    qmlRegisterType<PluginView>("itsl3.plugins", 1, 0, "PluginView");

    Backend backend;
    backend.setSetting("download/source", backend.setting("download/source", 0));
    // 图片提供器交给 QML 引擎托管（引擎析构时会 delete，必须堆分配）；
    // 动画控制器先于引擎声明，保证引擎先于它析构
    auto* shatterImages = new GlassShatterImages;
    GlassShatter glassShatter(shatterImages);
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("shatter"), shatterImages);
    engine.rootContext()->setContextProperty(QStringLiteral("glassShatter"), &glassShatter);
    engine.rootContext()->setContextProperty("backend", &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app,
                     [](QObject* object, const QUrl&) {
                         auto* window = qobject_cast<QWindow*>(object);
                         if (!window) return;
                         window->setIcon(buildAppIcon());
#ifdef Q_OS_WIN
                         // 无边框窗口在 Windows 11 上默认是直角：向 DWM 申请圆角（旧系统会忽略失败）
                         const HWND hwnd = reinterpret_cast<HWND>(window->winId());
                         if (!hwnd) return;
                         const DWORD corner = 2; // DWMWCP_ROUND
                         // 33 = DWMWA_WINDOW_CORNER_PREFERENCE（Win11 22000+）
                         DwmSetWindowAttribute(hwnd, 33, &corner, sizeof(corner));
#endif
                     }, Qt::QueuedConnection);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("itsl3", "Main");
#else
    // Qt 6.4 及更早版本没有 loadFromModule，直接加载资源中的 QML 入口
    engine.load(QUrl(QStringLiteral("qrc:/itsl3/qml/Main.qml")));
#endif
    return app.exec();
}

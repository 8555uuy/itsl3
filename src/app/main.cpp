#include "Backend.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QFont>
#include <QFontDatabase>

namespace {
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

    Backend backend;
    backend.setSetting("download/source", backend.setting("download/source", 0));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    engine.loadFromModule("itsl3", "Main");
#else
    // Qt 6.4 及更早版本没有 loadFromModule，直接加载资源中的 QML 入口
    engine.load(QUrl(QStringLiteral("qrc:/itsl3/qml/Main.qml")));
#endif
    return app.exec();
}

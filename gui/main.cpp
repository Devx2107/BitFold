#include "BatchController.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QSettings>
#include <QTimer>
#include <QScreen>
int main(int argc, char* argv[]) {
    QQuickStyle::setStyle("FluentWinUI3");
    QQuickStyle::setFallbackStyle("Fusion");
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BitFold");
    QGuiApplication::setApplicationDisplayName("BitFold Installer");
    QGuiApplication::setApplicationVersion("1.0.1");
    QGuiApplication::setOrganizationName("BitFold");
    QSettings settings;
    BatchController controller;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}, {"savedTheme", controller.theme()}});
    engine.loadFromModule("BitFold", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
    if (!window) return 1;
    const bool smokeTest = app.arguments().contains("--smoke-test");
    if (!smokeTest) {
        auto geometry = settings.value("windowGeometry").toRect();
        if (geometry.isValid()) {
            auto* screen = QGuiApplication::screenAt(geometry.center());
            if (!screen) screen = QGuiApplication::primaryScreen();
            if (screen) {
                const auto available = screen->availableGeometry();
                geometry.setSize(geometry.size().boundedTo(available.size()));
                geometry.moveLeft(qBound(available.left(), geometry.left(), available.right()-geometry.width()+1));
                geometry.moveTop(qBound(available.top(), geometry.top(), available.bottom()-geometry.height()+1));
            }
            window->setGeometry(geometry);
        }
        QObject::connect(&app, &QGuiApplication::aboutToQuit, [&] { settings.setValue("windowGeometry", window->geometry()); });
    }
    if (smokeTest) {
        const auto screenshot = qEnvironmentVariable("BITFOLD_SCREENSHOT");
        if (!screenshot.isEmpty()) window->show();
        QTimer::singleShot(500, &app, [window, screenshot, &app] {
            if (!screenshot.isEmpty()) window->grabWindow().save(screenshot);
            app.quit();
        });
    } else {
        window->show();
    }
    return app.exec();
}

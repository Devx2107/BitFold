#include "MainWindow.h"
#include <QApplication>
#include <QTimer>
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("BitFold");
    QApplication::setApplicationVersion("1.0.0");
    QApplication::setOrganizationName("BitFold");
    MainWindow window;
    if (app.arguments().contains("--smoke-test")) {
        window.ensurePolished();
        QTimer::singleShot(100, &app, &QCoreApplication::quit);
    } else {
        window.show();
    }
    return app.exec();
}

#include <QtQuickTest/quicktest.h>
#include <QQuickStyle>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSettings>
#include <QDir>

class UiSetup final : public QObject {
    Q_OBJECT
public slots:
    void applicationAvailable() {
        QCoreApplication::setOrganizationName("BitFoldTests");
        QCoreApplication::setApplicationName("InstallerUiTests");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, QDir::tempPath());
        QQuickStyle::setStyle("FluentWinUI3");
        QQuickStyle::setFallbackStyle("Fusion");
        // The offscreen platform does not discover the native Windows font directory.
        QFontDatabase::addApplicationFont(qEnvironmentVariable("SystemRoot") + "/Fonts/segoeui.ttf");
        QGuiApplication::setFont(QFont("Segoe UI", 9));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(bitfold_ui, UiSetup)
#include "qml_ui_tests.moc"

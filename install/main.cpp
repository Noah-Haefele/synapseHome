#include <QByteArray>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include "src/gui_installer.hpp"
#include "src/file_copier.hpp"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    
    QCoreApplication::setApplicationName(QStringLiteral("synapseHome Installer"));
    qputenv("RESOURCE_NAME", QByteArrayLiteral("synapseHomeInstaller"));
    QGuiApplication::setDesktopFileName(QStringLiteral("synapse-home-installer"));

    auto guiInstaller = new GuiInstaller(&app);
    auto fileCopier = new FileCopier();
    fileCopier->printAppdir();
    fileCopier->setupInstallerIcon();

    // qml singleton
    qmlRegisterSingletonInstance("GuiInstaller", 1, 0, "GuiInstaller", guiInstaller);

    QQmlApplicationEngine engine;
    engine.loadFromModule("sHInstaller", "Main");

    return app.exec();
}

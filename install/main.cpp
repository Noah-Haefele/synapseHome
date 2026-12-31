#include <QByteArray>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <iostream>
#include <string>
#include <unistd.h>

#include "src/gui_installer.hpp"
#include "src/file_copier.hpp"
#include "src/target_user.hpp"
#include "src/installation_verifier.hpp"

int main(int argc, char *argv[])
{
    if (argc == 3 && std::string(argv[1]) == "--install-payload") {
        const QString error = FileCopier::installPayloadAsRoot(argv[2]);
        if (!error.isEmpty()) {
            std::cerr << error.toStdString() << '\n';
            return 1;
        }
        return 0;
    }

    if (::geteuid() == 0) {
        std::cerr
            << "Do not launch the graphical installer as root. Start it as your regular user; "
            << "administrator authorization is requested only when installing into /opt.\n";
        return 1;
    }

    const auto targetUser = synapse::installer::resolveTargetUser();
    if (!targetUser.valid || targetUser.home.empty()) {
        std::cerr << "Could not determine the current user's home directory.\n";
        return 1;
    }

    QGuiApplication app(argc, argv);

    QCoreApplication::setApplicationName(QStringLiteral("synapseHomeInstaller"));
    qputenv("RESOURCE_NAME", QByteArrayLiteral("synapseHomeInstaller"));
    QGuiApplication::setDesktopFileName(QStringLiteral("synapse-home-installer"));

    auto fileCopier = new FileCopier();
    fileCopier->printAppdir();
    fileCopier->setupInstallerIcon();

    auto installationVerifier = new InstallationVerifier();

    auto guiInstaller = new GuiInstaller(*fileCopier, *installationVerifier, &app);

    qmlRegisterUncreatableMetaObject(
        InstallationVerifier::staticMetaObject,
        "sHInstaller",
        1, 0,
        "InstallationVerifier",
        "Enum namespace"
    );

    // qml singleton
    qmlRegisterSingletonInstance("GuiInstaller", 1, 0, "GuiInstaller", guiInstaller);

    QQmlApplicationEngine engine;
    engine.loadFromModule("sHInstaller", "Main");

    return app.exec();
}

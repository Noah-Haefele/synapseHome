#include "service_manager.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <pwd.h>
#include <cstdlib>
#include <iostream>
#include <vector>

QString SystemdServiceManager::configure(
    DeviceType device,
    ServiceSelection selection
) const
{
    const char* user = std::getenv("SUDO_USER");
    if (!user) user = std::getenv("USER");

    const passwd* pw = getpwnam(user);
    const std::filesystem::path homePath = pw ? pw->pw_dir : "/root";

    const QStringList allUnits = {
        "gui-synapsed.service",
        "synapse-ui.service",
        "door-synapsed.service",
    };
    QStringList enabledUnits;

    switch (selection) {
        case ServiceSelection::None:
            break;
        case ServiceSelection::Backend:
            enabledUnits << (device == DeviceType::Gui
                ? "gui-synapsed.service"
                : "door-synapsed.service");
            break;
        case ServiceSelection::BackendAndGui:
            if (device != DeviceType::Gui) {
                return "The GUI service is only available for GUI installations.";
            }
            enabledUnits << "gui-synapsed.service" << "synapse-ui.service";
            break;
    }

    const QString unitDirectory =
        QString::fromStdString(
            (homePath / ".config/systemd/user").string()
        );
    for (const QString& unit : enabledUnits) {
        if (!QFileInfo(unitDirectory + "/" + unit).isFile()) {
            return "The selected systemd unit is missing: " + unit;
        }
    }

    const QString reloadError = runSystemctl({"daemon-reload"});
    if (!reloadError.isEmpty()) {
        return reloadError;
    }

    QStringList errors;
    for (const QString& unit : allUnits) {
        if (!QFileInfo::exists(unitDirectory + "/" + unit) || enabledUnits.contains(unit)) {
            continue;
        }

        const QString error = runSystemctl({"disable", "--now", unit});
        if (!error.isEmpty()) {
            errors << error;
        }
    }

    for (const QString& unit : enabledUnits) {
        const QString error = runSystemctl({"enable", unit});
        if (!error.isEmpty()) {
            errors << error;
        }
    }

    return errors.join('\n');
}

QString SystemdServiceManager::runSystemctl(const QStringList& arguments)
{
    QProcess process;

    QStringList args = arguments;
    args.prepend("--user");

    process.start("systemctl", args);

    if (!process.waitForStarted()) {
        return "Could not start systemctl: " + process.errorString();
    }
    if (!process.waitForFinished()) {
        process.kill();
        process.waitForFinished();
        return "systemctl timed out: " + arguments.join(' ');
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString error = QString("systemctl %1 failed").arg(arguments.join(' '));
        const QString details = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        if (!details.isEmpty()) {
            error += ": " + details;
        }
        return error;
    }

    return {};
}

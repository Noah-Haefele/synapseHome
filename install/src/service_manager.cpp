#include "service_manager.hpp"

#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <pwd.h>
#include <cstdlib>
#include <unistd.h>

QString SystemdServiceManager::configure(
    DeviceType device,
    ServiceSelection selection
) const
{
    const TargetUser target = resolveTargetUser();
    const std::filesystem::path homePath = target.valid ? target.home : std::filesystem::path("/root");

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

    const QString reloadError = runSystemctl(target, {"daemon-reload"});
    if (!reloadError.isEmpty()) {
        return reloadError;
    }

    QStringList errors;
    for (const QString& unit : allUnits) {
        if (!QFileInfo::exists(unitDirectory + "/" + unit) || enabledUnits.contains(unit)) {
            continue;
        }

        const QString error = runSystemctl(target, {"disable", "--now", unit});
        if (!error.isEmpty()) {
            errors << error;
        }
    }

    for (const QString& unit : enabledUnits) {
        const QString error = runSystemctl(target, {"enable", unit});
        if (!error.isEmpty()) {
            errors << error;
        }
    }

    return errors.join('\n');
}

SystemdServiceManager::TargetUser SystemdServiceManager::resolveTargetUser()
{
    const char* name = std::getenv("SUDO_USER");
    if (!name || !*name) name = std::getenv("USER");
    if (!name || !*name) return {};

    errno = 0;
    const passwd* pw = getpwnam(name);
    if (!pw) return {};

    return TargetUser{
        QString::fromLocal8Bit(pw->pw_name),
        pw->pw_uid,
        pw->pw_gid,
        pw->pw_dir ? std::filesystem::path(pw->pw_dir) : std::filesystem::path{},
        true
    };
}

QString SystemdServiceManager::formatRecoveryHint(const SystemdServiceManager::TargetUser& user, const QStringList& arguments)
{
    if (!user.valid || geteuid() == user.uid) {
        return {};
    }

    const QString unit = arguments.size() >= 2 ? arguments.last() : QString("<unit>");
    return QString(
        "\nTry:\n"
        "  1. Log in as %1\n"
        "  2. Fix unit ownership if needed: sudo chown -R %1:%2 %3\n"
        "  3. Retry as %1: systemctl --user %4"
    )
        .arg(user.name)
        .arg(user.gid)
        .arg(QString::fromStdString((user.home / ".config/systemd/user").string()))
        .arg(arguments.join(' '));
}

QString SystemdServiceManager::runSystemctl(const TargetUser& user, const QStringList& arguments)
{
    QStringList args = {"--user"};
    if (geteuid() != user.uid && user.valid) {
        args << ("--machine=" + user.name + "@.host");
    }
    args += arguments;

    QProcess process;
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
        QString err = QString("systemctl %1 failed").arg(arguments.join(' '));
        const QString details = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        if (!details.isEmpty()) err += ": " + details;
        if (geteuid() != user.uid && user.valid) {
            err += formatRecoveryHint(user, arguments);
        }
        return err;
    }

    return {};
}

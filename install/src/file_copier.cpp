#include "file_copier.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <QProcess>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

namespace {

class InstallLock
{
public:
    InstallLock()
    {
        if (::geteuid() == 0) {
            m_fd = ::open("/opt/.synapseHome-install.lock", O_CREAT | O_RDWR, 0600);
            if (m_fd >= 0 && ::flock(m_fd, LOCK_EX) != 0) {
                ::close(m_fd);
                m_fd = -1;
            }
        }
    }

    ~InstallLock()
    {
        if (m_fd >= 0) {
            ::flock(m_fd, LOCK_UN);
            ::close(m_fd);
        }
    }

    bool acquired() const
    {
        return ::geteuid() != 0 || m_fd >= 0;
    }

private:
    int m_fd = -1;
};

}

FileCopier::FileCopier()
    : m_appdirPath(getAppdir())
    , m_targetUser(synapse::installer::resolveTargetUser())
    , m_homePath(m_targetUser.valid ? m_targetUser.home : fs::path{})
    , m_payloadPath(m_appdirPath / "usr/share/synapseHomeInstaller/payload")
    , m_installPath("/opt/synapseHome")
{
}

QString FileCopier::installPayloadAsRoot(std::string_view deviceName)
{
    if (::geteuid() != 0 && ::access("/opt", W_OK | X_OK) != 0) {
        return "Administrator privileges are required to install into /opt.";
    }
    if (deviceName != "guiDevice" && deviceName != "doorDevice") {
        return "Invalid SynapseHome device selection.";
    }
    InstallLock installLock;
    if (!installLock.acquired()) {
        return "Could not lock /opt for a safe installation.";
    }

    const fs::path appdir = getAppdir();
    if (appdir.empty()) {
        return "Could not locate the AppImage payload.";
    }

    const fs::path source =
        appdir / "usr/share/synapseHomeInstaller/payload/synapseHome" / deviceName;
    std::error_code ec;
    if (!fs::is_directory(source, ec) || ec) {
        return "The selected device payload is missing from the AppImage.";
    }
    const fs::path canonicalAppdir = fs::canonical(appdir, ec);
    if (ec) {
        return "Could not resolve the AppImage directory.";
    }
    const fs::path canonicalSource = fs::canonical(source, ec);
    if (ec) {
        return "Could not resolve the selected device payload.";
    }
    const fs::path sourceRelativeToAppdir = canonicalSource.lexically_relative(canonicalAppdir);
    if (sourceRelativeToAppdir.empty() || *sourceRelativeToAppdir.begin() == "..") {
        return "The selected device payload is outside the AppImage.";
    }

    for (fs::recursive_directory_iterator it(source, ec), end; it != end && !ec; it.increment(ec)) {
        const auto status = it->symlink_status(ec);
        if (ec) {
            return "Could not inspect the selected device payload.";
        }
        if (!fs::is_symlink(status)) {
            continue;
        }
        const fs::path resolvedLink = fs::canonical(it->path(), ec);
        if (ec) {
            return "The device payload contains an invalid symbolic link.";
        }
        const fs::path linkRelativeToSource = resolvedLink.lexically_relative(canonicalSource);
        if (linkRelativeToSource.empty() || *linkRelativeToSource.begin() == "..") {
            return "The device payload contains a symbolic link outside the AppImage payload.";
        }
    }
    if (ec) {
        return "Could not inspect the selected device payload.";
    }
    if (!fs::is_directory("/opt", ec) || ec) {
        return "The /opt directory is missing or unavailable.";
    }

    auto makeTemporaryDirectory = [](const std::string& prefix) -> fs::path {
        std::string pattern = prefix + "XXXXXX";
        std::vector<char> writablePattern(pattern.begin(), pattern.end());
        writablePattern.push_back('\0');
        char* result = ::mkdtemp(writablePattern.data());
        return result ? fs::path(result) : fs::path{};
    };

    const fs::path staging = makeTemporaryDirectory("/opt/.synapseHome-stage-");
    if (staging.empty()) {
        return "Could not create a temporary installation directory under /opt.";
    }
    if (!copyDirectory(source, staging)) {
        fs::remove_all(staging, ec);
        return "Could not stage SynapseHome under /opt.";
    }

    auto setPermissions = [](const fs::path& path) {
        std::error_code localEc;
        const auto status = fs::symlink_status(path, localEc);
        if (localEc) {
            return false;
        }
        if (fs::is_symlink(status)) {
            return true;
        }

        fs::perms permissions =
            fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read;
        if (fs::is_directory(status)) {
            permissions |= fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
        } else if ((status.permissions() & fs::perms::owner_exec) != fs::perms::none) {
            permissions |= fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec;
        }
        fs::permissions(path, permissions, fs::perm_options::replace, localEc);
        return !localEc;
    };

    bool permissionsOk = setPermissions(staging);
    for (fs::recursive_directory_iterator it(staging, ec), end; it != end && !ec; it.increment(ec)) {
        permissionsOk = setPermissions(it->path()) && permissionsOk;
    }
    if (ec || !permissionsOk) {
        fs::remove_all(staging, ec);
        return "Could not set safe permissions on the staged installation.";
    }

    const fs::path destination("/opt/synapseHome");
    if (fs::is_symlink(destination, ec)) {
        fs::remove_all(staging, ec);
        return "Refusing to replace /opt/synapseHome because it is a symbolic link.";
    }
    ec.clear();
    const bool hasPreviousInstall = fs::exists(destination, ec);
    if (ec || (hasPreviousInstall && !fs::is_directory(destination, ec))) {
        fs::remove_all(staging, ec);
        return "The existing /opt/synapseHome is not a directory.";
    }

    fs::path backup;
    if (hasPreviousInstall) {
        backup = makeTemporaryDirectory("/opt/.synapseHome-backup-");
        if (backup.empty()) {
            fs::remove_all(staging, ec);
            return "Could not prepare a safe replacement for the existing installation.";
        }
        fs::remove(backup, ec);
        if (ec) {
            fs::remove_all(staging, ec);
            return "Could not prepare the existing installation for replacement.";
        }
        fs::rename(destination, backup, ec);
        if (ec) {
            fs::remove_all(staging, ec);
            return "Could not move the existing installation aside: " +
                QString::fromStdString(ec.message());
        }
    }

    fs::rename(staging, destination, ec);
    if (ec) {
        const QString installError =
            "Could not activate the staged installation: " + QString::fromStdString(ec.message());
        if (hasPreviousInstall) {
            std::error_code rollbackError;
            fs::rename(backup, destination, rollbackError);
            if (rollbackError) {
                return installError + "\nThe previous installation is at " +
                    QString::fromStdString(backup.string()) + ".";
            }
        }
        fs::remove_all(staging, ec);
        return installError;
    }

    if (hasPreviousInstall) {
        fs::remove_all(backup, ec);
        if (ec) {
            return "SynapseHome was installed, but the previous version could not be removed from " +
                QString::fromStdString(backup.string()) + ".";
        }
    }

    if (::geteuid() == 0) {
        const fs::path desktopEntry("/usr/share/applications/synapse-home.desktop");
        if (deviceName == "guiDevice") {
            if (!copyFile(destination / "synapse-ui.desktop", desktopEntry)) {
                return "SynapseHome was installed, but its shared desktop entry could not be created.";
            }

            const std::vector<fs::path> icons = {
                "48x48/synapse-home.png",
                "128x128/synapse-home.png",
                "256x256/synapse-home.png",
                "512x512/synapse-home.png",
                "scalable/synapse-home.svg",
            };
            for (const auto& icon : icons) {
                const fs::path iconSource = destination / "icons" / icon;
                const fs::path iconTarget =
                    fs::path("/usr/share/icons/hicolor") / icon.parent_path() / "apps" / icon.filename();
                if (!copyFile(iconSource, iconTarget)) {
                    return "SynapseHome was installed, but a shared application icon could not be installed.";
                }
            }
        } else {
            fs::remove(desktopEntry, ec);
            if (ec) {
                return "SynapseHome was installed, but the obsolete shared desktop entry could not be removed.";
            }
        }
    }

    return {};
}

QString FileCopier::installSharedPayload(std::string_view deviceName) const
{
    const fs::path source = m_payloadPath / "synapseHome" / deviceName;
    std::ifstream sourceVersion(source / ".synapseHome-build-id");
    std::ifstream installedVersion(m_installPath / ".synapseHome-build-id");
    std::string sourceBuildId;
    std::string installedBuildId;
    std::getline(sourceVersion, sourceBuildId);
    std::getline(installedVersion, installedBuildId);
    bool sharedDesktopReady = true;
    if (deviceName == "guiDevice") {
        sharedDesktopReady = pathExists("/usr/share/applications/synapse-home.desktop");
        for (const fs::path& icon : {
                 fs::path("48x48/apps/synapse-home.png"),
                 fs::path("128x128/apps/synapse-home.png"),
                 fs::path("256x256/apps/synapse-home.png"),
                 fs::path("512x512/apps/synapse-home.png"),
                 fs::path("scalable/apps/synapse-home.svg"),
             }) {
            sharedDesktopReady = pathExists(fs::path("/usr/share/icons/hicolor") / icon) &&
                sharedDesktopReady;
        }
    } else {
        sharedDesktopReady = !pathExists("/usr/share/applications/synapse-home.desktop");
    }
    std::error_code installStatusError;
    const bool sharedDeviceReady =
        !fs::is_symlink(m_installPath, installStatusError) && !installStatusError &&
        pathExists(m_installPath / ".synapseHome-build-id");
    if (sharedDeviceReady && !sourceBuildId.empty() &&
        sourceBuildId == installedBuildId && sharedDesktopReady) {
        return {};
    }

    if (::geteuid() == 0 || ::access("/opt", W_OK | X_OK) == 0) {
        return installPayloadAsRoot(deviceName);
    }

    const char* appImage = std::getenv("APPIMAGE");
    if (!appImage || !*appImage || !fs::is_regular_file(appImage)) {
        return "Could not locate the original AppImage to request administrator authorization.";
    }

    QProcess process;
    process.start("pkexec", {
        "/usr/bin/env",
        "APPIMAGE_EXTRACT_AND_RUN=1",
        QString::fromLocal8Bit(appImage),
        "--install-payload",
        QString::fromUtf8(deviceName.data(), static_cast<qsizetype>(deviceName.size())),
    });
    if (!process.waitForStarted()) {
        return "Could not start pkexec. Install PolicyKit or grant write access to /opt.";
    }
    if (!process.waitForFinished(-1)) {
        process.kill();
        process.waitForFinished();
        return "The administrator-authorized installation did not complete.";
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString details = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        if (details.isEmpty()) {
            details = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
        }
        return details.isEmpty()
            ? "Administrator authorization was canceled or the shared installation failed."
            : details;
    }
    return {};
}

fs::path FileCopier::getAppdir()
{
    std::error_code ec;
    fs::path exe = fs::canonical("/proc/self/exe", ec);
    if (ec) {
        return {};
    }

    for (fs::path candidate = exe.parent_path(); !candidate.empty(); candidate = candidate.parent_path()) {
        ec.clear();
        if (fs::is_directory(candidate / "usr/share/synapseHomeInstaller/payload", ec) && !ec) {
            return candidate;
        }
        if (candidate == candidate.parent_path()) {
            break;
        }
    }

    return {};
}

bool FileCopier::pathExists(const fs::path& path)
{
    std::error_code ec;
    return fs::exists(path, ec) && !ec;
}

bool FileCopier::removePath(const fs::path& path)
{
    std::error_code ec;
    fs::remove_all(path, ec);
    return !ec;
}

bool FileCopier::copyFile(const fs::path& source, const fs::path& destination)
{
    std::error_code ec;

    if (!fs::is_regular_file(source, ec) || ec) {
        std::cerr << "Source file does not exist or is invalid: " << source << '\n';
        return false;
    }

    if (!destination.parent_path().empty()) {
        fs::create_directories(destination.parent_path(), ec);
        if (ec) {
            std::cerr << "Failed to create destination directory: " << ec.message() << '\n';
            return false;
        }
    }

    fs::copy_file(source, destination, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        std::cerr << "File copy failed: " << ec.message() << '\n';
        return false;
    }

    return true;
}

bool FileCopier::copyDirectory(const fs::path& source, const fs::path& destination)
{
    std::error_code ec;

    if (!fs::is_directory(source, ec) || ec) {
        std::cerr << "Source directory does not exist or is invalid: " << source << '\n';
        return false;
    }

    fs::create_directories(destination, ec);
    if (ec) {
        std::cerr << "Failed to create destination directory: " << ec.message() << '\n';
        return false;
    }

    fs::copy(
        source,
        destination,
        fs::copy_options::recursive | fs::copy_options::overwrite_existing,
        ec
    );

    if (ec) {
        std::cerr << "Directory copy failed: " << ec.message() << '\n';
        return false;
    }

    return true;
}

void FileCopier::printAppdir() const
{
    std::cout << "AppDir-Path: " << m_appdirPath << '\n';
}

void FileCopier::setupInstallerIcon()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping installer icon/desktop setup.\n";
        return;
    }

    const fs::path iconBasePath = m_homePath / ".local/share/icons/hicolor";
    const fs::path payloadIconBase = m_payloadPath / "installerApp/icons";
    const std::vector<fs::path> iconSizePaths = {
        "48x48/apps/synapse-home-installer.png",
        "128x128/apps/synapse-home-installer.png",
        "256x256/apps/synapse-home-installer.png",
        "512x512/apps/synapse-home-installer.png",
        "scalable/apps/synapse-home-installer.svg",
    };

    for (const auto& iconSizePath : iconSizePaths) {
        const fs::path absoluteIconPath = iconBasePath / iconSizePath;
        if (!pathExists(absoluteIconPath)) {
            const fs::path payloadIconPath =
                payloadIconBase / (iconSizePath.parent_path().parent_path() / iconSizePath.filename());
            copyFile(payloadIconPath, absoluteIconPath);
        }
    }

    const fs::path desktopPath = m_homePath / ".local/share/applications/synapse-home-installer.desktop";
    if (!pathExists(desktopPath)) {
        const fs::path payloadDesktopPath = m_payloadPath / "installerApp/synapse-home-installer.desktop";
        copyFile(payloadDesktopPath, desktopPath);
    }
}

bool FileCopier::setupGuiDeviceIcons()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI device icon setup.\n";
        return false;
    }

    bool ok = true;
    const fs::path iconBasePath = m_homePath / ".local/share/icons/hicolor";
    const fs::path payloadIconBase = m_payloadPath / "synapseHome/guiDevice/icons";
    const std::vector<fs::path> iconPaths = {
        "48x48/synapse-home.png",
        "128x128/synapse-home.png",
        "256x256/synapse-home.png",
        "512x512/synapse-home.png",
        "scalable/synapse-home.svg",
    };

    for (const auto& iconPath : iconPaths) {
        const fs::path absoluteIconPath =
            iconBasePath / iconPath.parent_path() / "apps" / iconPath.filename();
        if (!pathExists(absoluteIconPath)) {
            ok = copyFile(payloadIconBase / iconPath, absoluteIconPath) && ok;
        }
    }

    return ok;
}

bool FileCopier::setupGuiDeviceDesktopEntry()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI desktop entry setup.\n";
        return false;
    }

    return copyFile(
        m_installPath / "synapse-ui.desktop",
        m_homePath / ".local/share/applications/synapse-ui.desktop"
    );
}

void FileCopier::removeGuiDeviceDesktopEntry()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI desktop entry removal.\n";
        return;
    }

    removePath(m_homePath / ".local/share/applications/synapse-ui.desktop");
}

QString FileCopier::setupDevice(std::string_view deviceName)
{
    if (m_homePath.empty()) {
        return "Could not determine the current user's home directory.";
    }

    const QString sharedInstallError = installSharedPayload(deviceName);
    if (!sharedInstallError.isEmpty()) {
        return sharedInstallError;
    }

    // Keep old unit files available so the service manager can disable them.
    if (deviceName == "guiDevice") {
        if (!copyFile(
            m_installPath / "gui-synapsed.service",
            m_homePath / ".config/systemd/user/gui-synapsed.service"
        )) {
            return "Could not install the GUI backend user service.";
        }
        if (!copyFile(
            m_installPath / "synapse-ui.service",
            m_homePath / ".config/systemd/user/synapse-ui.service"
        )) {
            return "Could not install the GUI user service.";
        }
    } else {
        if (!copyFile(
            m_installPath / "door-synapsed.service",
            m_homePath / ".config/systemd/user/door-synapsed.service"
        )) {
            return "Could not install the door backend user service.";
        }
    }

    return {};
}

QString FileCopier::setupGuiDevice()
{
    const QString error = setupDevice("guiDevice");
    if (!error.isEmpty()) {
        return error;
    }
    if (!setupGuiDeviceIcons() || !setupGuiDeviceDesktopEntry()) {
        return "The device was installed, but desktop icons or the application entry could not be created.";
    }
    return {};
}

QString FileCopier::setupDoorDevice()
{
    const QString error = setupDevice("doorDevice");
    if (!error.isEmpty()) {
        return error;
    }
    removeGuiDeviceDesktopEntry();
    return {};
}

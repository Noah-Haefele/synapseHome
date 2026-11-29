#include "file_copier.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

FileCopier::FileCopier()
    : m_appdirPath(getAppdir())
    , m_homePath(getHomeDir())
    , m_payloadPath(m_appdirPath / "usr/share/synapseHomeInstaller/payload")
    , m_installPath("/opt/synapseHome")
{
}

fs::path FileCopier::getAppdir()
{
    if (const char* envAppdir = std::getenv("APPDIR"); envAppdir && *envAppdir) {
        return fs::path(envAppdir);
    }

    std::error_code ec;
    fs::path exe = fs::canonical("/proc/self/exe", ec);
    if (!ec && exe.has_parent_path() && exe.parent_path().has_parent_path()) {
        return exe.parent_path().parent_path();
    }

    return {};
}

fs::path FileCopier::getHomeDir()
{
    if (const char* envHome = std::getenv("HOME"); envHome && *envHome) {
        return fs::path(envHome);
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

void FileCopier::setupDevice(std::string_view deviceName, std::string_view staleDeviceName)
{
    removePath(m_installPath / staleDeviceName);

    const fs::path payloadDevicePath = m_payloadPath / "synapseHome" / deviceName;
    const fs::path targetDevicePath = m_installPath / deviceName;
    copyDirectory(payloadDevicePath, targetDevicePath);

    // Remove opt-config since it is in .config/synapseHome/
    removePath(m_installPath / "config");

    // Copy the systemd service files for the device and remove the service files for the stale device
    if (deviceName == "guiDevice") {
        removePath(fs::path{"/etc/systemd/system/door-synapsed.service"});

        copyFile(
            payloadDevicePath / "gui-synapsed.service",
            fs::path{"/etc/systemd/system/gui-synapsed.service"}
        );
        copyFile(
            payloadDevicePath / "synapse-ui.service",
            fs::path{"/etc/systemd/system/synapse-ui.service"}
        );
    } else {
        removePath(fs::path{"/etc/systemd/system/gui-synapsed.service"});
        removePath(fs::path{"/etc/systemd/system/synapse-ui.service"});

        copyFile(
            payloadDevicePath / "door-synapsed.service",
            fs::path{"/etc/systemd/system/door-synapsed.service"}
        );
    }
}

void FileCopier::setupGuiDevice()
{
    setupDevice("guiDevice", "doorDevice");
}

void FileCopier::setupDoorDevice()
{
    setupDevice("doorDevice", "guiDevice");
}

#include "file_copier.hpp"
#include <unistd.h>

#include <cstdlib>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

FileCopier::FileCopier()
    : m_appdirPath(getAppdir())
    , m_targetUser(synapse::installer::resolveTargetUser())
    , m_homePath(m_targetUser.valid ? m_targetUser.home : fs::path("/root"))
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

    // Chown
    if (::geteuid() == 0 && m_targetUser.valid) {
        synapse::installer::chownPathRecursive(
            m_homePath / ".local/share",
            m_targetUser.uid,
            m_targetUser.gid
        );
    }
}

void FileCopier::setupGuiDeviceIcons()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI device icon setup.\n";
        return;
    }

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
            copyFile(payloadIconBase / iconPath, absoluteIconPath);
        }
    }

    // Chown
    if (::geteuid() == 0 && m_targetUser.valid) {
        synapse::installer::chownPathRecursive(
            m_homePath / ".local/share",
            m_targetUser.uid,
            m_targetUser.gid
        );
    }
}

void FileCopier::setupGuiDeviceDesktopEntry()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI desktop entry setup.\n";
        return;
    }

    const fs::path desktopPath = m_homePath / ".local/share/applications/synapse-ui.desktop";
    if (!pathExists(desktopPath)) {
        const fs::path payloadDesktopPath =
            m_payloadPath / "synapseHome/guiDevice/synapse-ui.desktop";
        copyFile(payloadDesktopPath, desktopPath);
    }

    // Chown
    if (::geteuid() == 0 && m_targetUser.valid) {
        synapse::installer::chownPathRecursive(
            m_homePath / ".local/share",
            m_targetUser.uid,
            m_targetUser.gid
        );
    }
}

void FileCopier::removeGuiDeviceDesktopEntry()
{
    if (m_homePath.empty()) {
        std::cerr << "HOME is not set; skipping GUI desktop entry removal.\n";
        return;
    }

    removePath(m_homePath / ".local/share/applications/synapse-ui.desktop");
}

void FileCopier::setupDevice(std::string_view deviceName, std::string_view staleDeviceName)
{
    removePath(m_installPath / staleDeviceName);

    const fs::path payloadDevicePath = m_payloadPath / "synapseHome" / deviceName;
    const fs::path targetDevicePath = m_installPath / deviceName;
    copyDirectory(payloadDevicePath, targetDevicePath);

    // Remove opt-config since it is in .config/synapseHome/
    removePath(m_installPath / "config");

    // Keep old unit files available so the service manager can disable them.
    if (deviceName == "guiDevice") {
        copyFile(
            payloadDevicePath / "gui-synapsed.service",
            m_homePath / ".config/systemd/user/gui-synapsed.service"
        );
        copyFile(
            payloadDevicePath / "synapse-ui.service",
            m_homePath / ".config/systemd/user/synapse-ui.service"
        );
    } else {
        copyFile(
            payloadDevicePath / "door-synapsed.service",
            m_homePath / ".config/systemd/user/door-synapsed.service"
        );
    }

    // Chown
    if (::geteuid() == 0 && m_targetUser.valid) {
        synapse::installer::chownPathRecursive(
            m_homePath / ".config/systemd/user",
            m_targetUser.uid,
            m_targetUser.gid
        );
    }
}

void FileCopier::setupGuiDevice()
{
    setupDevice("guiDevice", "doorDevice");
    setupGuiDeviceIcons();
    setupGuiDeviceDesktopEntry();
}

void FileCopier::setupDoorDevice()
{
    setupDevice("doorDevice", "guiDevice");
    removeGuiDeviceDesktopEntry();
}

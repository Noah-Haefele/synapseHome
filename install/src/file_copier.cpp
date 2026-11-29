#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include <cstdlib>
#include "file_copier.hpp"

FileCopier::FileCopier()
{
    m_appdirPath = getAppdir();
}

std::filesystem::path FileCopier::getAppdir()
{
    if (const char* envAppdir = std::getenv("APPDIR"); envAppdir && *envAppdir) {
        return std::filesystem::path(envAppdir);
    }

    std::error_code ec;
    std::filesystem::path exe = std::filesystem::canonical("/proc/self/exe", ec);
    if (!ec && exe.has_parent_path() && exe.parent_path().has_parent_path()) {
        return exe.parent_path().parent_path();
    }

    return {};
}

bool FileCopier::pathExists(const std::filesystem::path& path)
{
    std::error_code ec;
    return std::filesystem::exists(path, ec) && !ec;
}

bool FileCopier::removePath(const std::filesystem::path& path)
{
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    
    return !ec;
}

bool FileCopier::copyFile(
    const std::filesystem::path& source,
    const std::filesystem::path& destination)
{
    std::error_code ec;

    if (!std::filesystem::is_regular_file(source, ec) || ec) {
        std::cerr << "Source file does not exist or is invalid: "
                  << source << '\n';
        return false;
    }

    if (!destination.parent_path().empty()) {
        std::filesystem::create_directories(
            destination.parent_path(), ec
        );

        if (ec) {
            std::cerr << "Failed to create destination directory: "
                      << ec.message() << '\n';
            return false;
        }
    }

    std::filesystem::copy_file(
        source,
        destination,
        std::filesystem::copy_options::overwrite_existing,
        ec
    );

    if (ec) {
        std::cerr << "File copy failed: " << ec.message() << '\n';
        return false;
    }

    return true;
}

bool FileCopier::copyDirectory (
    const std::filesystem::path& source,
    const std::filesystem::path& destination)
{
    std::error_code ec;

    if (!std::filesystem::is_directory(source, ec) || ec) {
        std::cerr << "Source directory does not exist or is invalid: "
                  << source << '\n';
        return false;
    }

    std::filesystem::create_directories(destination, ec);

    if (ec) {
        std::cerr << "Failed to create destination directory: "
                  << ec.message() << '\n';
        return false;
    }

    std::filesystem::copy(
        source,
        destination,
        std::filesystem::copy_options::recursive |
        std::filesystem::copy_options::overwrite_existing,
        ec
    );

    if (ec) {
        std::cerr << "Directory copy failed: "
                  << ec.message() << '\n';
        return false;
    }

    return true;
}

void FileCopier::printAppdir()
{
    std::cout << "AppDir-Path: " << m_appdirPath << "\n";
}

void FileCopier::setupInstallerIcon()
{
    std::filesystem::path iconPath = std::filesystem::path(m_homePath) / ".local/share/icons/hicolor/";
    std::vector<std::filesystem::path> iconSizePaths = {
        "48x48/apps/synapse-home-installer.png",
        "128x128/apps/synapse-home-installer.png",
        "256x256/apps/synapse-home-installer.png",
        "512x512/apps/synapse-home-installer.png",
        "scalable/apps/synapse-home-installer.svg",
    };

    // Copy icons
    for (const auto& iconSizePath : iconSizePaths) {
        std::filesystem::path absolutIconPath = iconPath / iconSizePath;

        std::cout << "IconSizePath: " << iconSizePath << "\n";
        std::cout << "AbsolutIconPath: " << absolutIconPath << "\n";
        
        if (!pathExists(absolutIconPath)) {
            std::filesystem::path payloadIconPath =
                std::filesystem::path(m_appdirPath) /
                "usr/share/synapseHomeInstaller/payload/installerApp/icons/" /
                (iconSizePath.parent_path().parent_path() / iconSizePath.filename());

            copyFile(payloadIconPath, absolutIconPath); 
            std::cout << "payloadIconPath: " << payloadIconPath << "\n";
        }
    }

    // Copy .desktop file
    std::filesystem::path desktopPath = std::filesystem::path(m_homePath) / ".local/share/applications/synapse-home-installer.desktop";
    if (!pathExists(desktopPath)) {
        std::filesystem::path payloadDesktopPath =
            std::filesystem::path(m_appdirPath) /
            "usr/share/synapseHomeInstaller/payload/installerApp/synapse-home-installer.desktop";

        copyFile(payloadDesktopPath, desktopPath);
    }
}

void FileCopier::setupGuiDevice()
{
    std::filesystem::path mainAppPath = "/opt/";
    std::filesystem::path payloadMainAppPath =
        std::filesystem::path(m_appdirPath) /
        "usr/share/synapseHomeInstaller/payload/synapseHome/guiDevice";

    std::filesystem::path targetPath = mainAppPath / "synapseHome";
    std::filesystem::path optConfigPath = targetPath / "config";

    copyDirectory(payloadMainAppPath, targetPath);
    
    // Remove opt-config since it is in .config/synapseHome/
    removePath(optConfigPath);
}

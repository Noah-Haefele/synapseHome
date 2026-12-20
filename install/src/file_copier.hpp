#pragma once

#include <filesystem>
#include <string_view>
#include "target_user.hpp"

class FileCopier
{
public:
    FileCopier();

    void setupInstallerIcon();
    void setupGuiDevice();
    void setupDoorDevice();
    void printAppdir() const;

private:
    static std::filesystem::path getAppdir();
    static std::filesystem::path getHomeDir();
    static bool pathExists(const std::filesystem::path& path);
    static bool removePath(const std::filesystem::path& path);
    static bool copyFile(const std::filesystem::path& source, const std::filesystem::path& destination);
    static bool copyDirectory(const std::filesystem::path& source, const std::filesystem::path& destination);

    void setupGuiDeviceIcons();
    void setupGuiDeviceDesktopEntry();
    void removeGuiDeviceDesktopEntry();
    void setupDevice(std::string_view deviceName, std::string_view staleDeviceName);

    std::filesystem::path m_appdirPath;
    std::filesystem::path m_homePath;
    std::filesystem::path m_payloadPath;
    std::filesystem::path m_installPath;

    synapse::installer::TargetUser m_targetUser;
};

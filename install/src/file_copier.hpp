#pragma once

#include <filesystem>
#include <QString>
#include <string_view>
#include "target_user.hpp"

class FileCopier
{
public:
    FileCopier();

    static QString installPayloadAsRoot(std::string_view deviceName);
    void setupInstallerIcon();
    QString setupGuiDevice();
    QString setupDoorDevice();
    void printAppdir() const;

private:
    static std::filesystem::path getAppdir();
    static bool pathExists(const std::filesystem::path& path);
    static bool removePath(const std::filesystem::path& path);
    static bool copyFile(const std::filesystem::path& source, const std::filesystem::path& destination);
    static bool copyDirectory(const std::filesystem::path& source, const std::filesystem::path& destination);

    bool setupGuiDeviceIcons();
    bool setupGuiDeviceDesktopEntry();
    void removeGuiDeviceDesktopEntry();
    QString installSharedPayload(std::string_view deviceName) const;
    QString setupDevice(std::string_view deviceName);

    std::filesystem::path m_appdirPath;
    synapse::installer::TargetUser m_targetUser;
    std::filesystem::path m_homePath;
    std::filesystem::path m_payloadPath;
    std::filesystem::path m_installPath;
};

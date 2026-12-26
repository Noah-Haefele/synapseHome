#pragma once

#include <filesystem>

namespace fs = std::filesystem;

class InstallationVerifier
{
public:
    InstallationVerifier();

    enum InstallationState {
        OK,
        MISSING,
        DAMAGED,
        OUTDATED,
    };

    InstallationState verifyInstallation();

private:
    fs::path getAppimagePayloadPath();
    bool compareDirectories(const fs::path& a, const fs::path& b);

    fs::path m_appdir;
    bool m_oldVersion;
};

#pragma once

#include <filesystem>

namespace fs = std::filesystem;

class InstallationVerifier
{
public:
    InstallationVerifier();

private:
    fs::path getAppimagePayloadPath();
    bool compareDirectories(const fs::path& a, const fs::path& b);

    fs::path m_appdir;
};

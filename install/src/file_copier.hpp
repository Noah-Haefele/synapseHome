#pragma once

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

class FileCopier
{
public:
    explicit FileCopier();
    
    void setupInstallerIcon();
    void setupGuiDevice();
    void printAppdir();

private:
    std::filesystem::path getAppdir();
    bool pathExists(const std::filesystem::path& path);
    bool removePath(const std::filesystem::path& path);
    bool copyFile(const std::filesystem::path& source, const std::filesystem::path& destination);
    bool copyDirectory(const std::filesystem::path& source, const std::filesystem::path& destination);

    std::filesystem::path m_appdirPath;
    const char* m_homePath = std::getenv("HOME");
};

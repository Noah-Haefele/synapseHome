#include "installation_verifier.hpp"
#include "appdir.hpp"

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <iostream>

namespace fs = std::filesystem;

InstallationVerifier:: InstallationVerifier()
    : m_appdir(getAppdir())
{
    const fs::path optPath = "/opt/synapseHome";
    if (fs::exists(optPath)){
        std::cout << "Software available" << "\n";
        bool result = compareDirectories(getAppimagePayloadPath(), optPath);
        if (result) {
            std::cout << "Software complete!" << "\n";
        } else {
            std::cout << "Software incomplete!" << "\n";
        }
    }
}

fs::path InstallationVerifier::getAppimagePayloadPath()
{
    if (fs::exists("/opt/synapseHome/launchUi")) {
        const fs::path appdirPayloadPath = m_appdir / "usr/share/synapseHomeInstaller/payload/synapseHome/guiDevice";
        return appdirPayloadPath;
    } else {
        const fs::path appdirPayloadPath = m_appdir / "usr/share/synapseHomeInstaller/payload/synapseHome/doorDevice";
        return appdirPayloadPath;
    }
}

bool InstallationVerifier::compareDirectories(const fs::path& a, const fs::path& b)
{
    if (!fs::is_directory(a) || !fs::is_directory(b)) {
        std::cerr << "Directory missing or invalid:\n"
                  << "  Reference: " << a << "\n"
                  << "  Installed: " << b << "\n";
        return false;
    }

    bool oldVersion = false;

    for (const auto& entry : fs::recursive_directory_iterator(a))
    {
        auto relative = entry.path().lexically_relative(a);
        auto target = b / relative;

        if (!fs::exists(target)) {
            std::cerr << "MISSING: " << relative << "\n";
            return false;
        }

        if (entry.is_regular_file())
        {
            if (fs::file_size(entry.path()) != fs::file_size(target)) {
                if (relative == ".synapseHome-build-id") {
                    oldVersion = true;
                    continue;
                }

                std::cerr << "SIZE MISMATCH: " << relative
                          << " (reference: " << fs::file_size(entry.path())
                          << ", installed: " << fs::file_size(target) << ")\n";
                return false;
            }

            std::ifstream fileA(entry.path(), std::ios::binary);
            std::ifstream fileB(target, std::ios::binary);

            if (!fileA || !fileB) {
                std::cerr << "READ ERROR: " << relative << "\n";
                return false;
            }

            if (!std::equal(
                std::istreambuf_iterator<char>(fileA),
                std::istreambuf_iterator<char>(),
                std::istreambuf_iterator<char>(fileB),
                std::istreambuf_iterator<char>()))
            {
                if (relative == ".synapseHome-build-id") {
                    oldVersion = true;
                    continue;
                }

                std::cerr << "CONTENT MISMATCH: " << relative << "\n";
                return false;
            }
        }
    }

    if (oldVersion) {
        std::cout << "OLD VERSION INSTALLED\n";
        return false;
    }

    return true;
}

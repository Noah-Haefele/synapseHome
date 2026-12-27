#include "installation_verifier.hpp"
#include "appdir.hpp"

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

InstallationVerifier:: InstallationVerifier()
    : m_appdir(getAppdir())
    , m_oldVersion(false)
{
    InstallationState state = verifyInstallation();
    switch (state) {
        case InstallationState::OK:
            std::cout << "OK" << "\n";
            break;
        case InstallationState::OUTDATED:
            std::cout << "OUTDATED" << "\n";
            break;
        case InstallationState::DAMAGED:
            std::cout << "DAMAGED" << "\n";
            break;
        case InstallationState::MISSING:
            std::cout << "MISSING" << "\n";
            break;
        default:
            std::cout << "Unknown status in switch(state)" << "\n";
            break;
    }
}

InstallationVerifier::InstallationState InstallationVerifier::verifyInstallation()
{
    const fs::path localMachineAppPath = "/opt/synapseHome";

    if (fs::exists(localMachineAppPath)) {
        if (compareDirectories(getAppimagePayloadPath(), localMachineAppPath)) {
            return InstallationState::OK;
        } else {
            return m_oldVersion
                ? InstallationState::OUTDATED
                : InstallationState::DAMAGED;
        }
    }

    return InstallationState::MISSING;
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

    m_oldVersion = false;

    // First check whether the locally installed version is outdated
    std::ifstream refFile(a / ".synapseHome-build-id");
    std::ifstream instFile(b / ".synapseHome-build-id");
    std::string refId, instId;
    std::getline(refFile, refId);
    std::getline(instFile, instId);

    if (!refId.empty() && refId != instId) {
        m_oldVersion = true;
        return false;
    }

    for (const auto& entry : fs::recursive_directory_iterator(a))
    {
        auto relative = entry.path().lexically_relative(a);
        auto target = b / relative;

        if (relative == ".synapseHome-build-id") {
            continue;
        }

        if (!fs::exists(target)) {
            std::cerr << "MISSING: " << relative << "\n";
            return false;
        }

        if (entry.is_regular_file())
        {
            if (fs::file_size(entry.path()) != fs::file_size(target)) {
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
                std::cerr << "CONTENT MISMATCH: " << relative << "\n";
                return false;
            }
        }
    }

    return true;
}

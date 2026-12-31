#pragma once

#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace fs = std::filesystem;

class InstallationVerifier : public QObject
{
    Q_OBJECT

public:
    InstallationVerifier(QObject *parent = nullptr);

    enum class InstallationState {
        OK,
        OUTDATED,
        DAMAGED,
        MISSING
    };
    Q_ENUM(InstallationState);

    InstallationState verifyInstallation();

private:
    struct ManifestEntry {
        std::string sourceRel;
        std::string target;
        std::uintmax_t size = 0;
        std::string sha256;
    };

    fs::path getAppimagePayloadPath();
    bool loadManifest(const fs::path& manifestPath);
    std::string getBuildIdFromManifest(const fs::path& manifestPath);
    bool checkEntries(const fs::path& home) const;

    fs::path m_appdir;
    bool m_oldVersion = false;
    std::vector<ManifestEntry> m_entries;
};

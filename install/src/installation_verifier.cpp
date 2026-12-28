#include "installation_verifier.hpp"
#include "appdir.hpp"
#include "target_user.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <openssl/evp.h>
#include <array>
#include <fstream>
#include <iostream>
#include <string>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <cstdint>

namespace fs = std::filesystem;

namespace {

std::string sha256File(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return {};

    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return {};
    }

    std::array<char, 65536> buf{};
    while (f.read(buf.data(), buf.size()) || f.gcount() > 0) {
        if (EVP_DigestUpdate(ctx, buf.data(), static_cast<size_t>(f.gcount())) != 1) {
            EVP_MD_CTX_free(ctx);
            return {};
        }
    }

    if (f.bad()) {
        EVP_MD_CTX_free(ctx);
        return {};
    }

    std::array<unsigned char, EVP_MAX_MD_SIZE> out{};
    unsigned int len = 0;

    if (EVP_DigestFinal_ex(ctx, out.data(), &len) != 1) {
        EVP_MD_CTX_free(ctx);
        return {};
    }

    EVP_MD_CTX_free(ctx);

    static constexpr char hex[] = "0123456789abcdef";
    std::string s(len * 2, '0');

    for (unsigned i = 0; i < len; ++i) {
        s[i * 2] = hex[(out[i] >> 4) & 0xF];
        s[i * 2 + 1] = hex[out[i] & 0xF];
    }

    return s;
}

std::string trim(std::string s)
{
    while (!s.empty() &&
           std::isspace(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

std::string readFile(const fs::path& p) {
    std::ifstream f(p);
    if (!f) return {};

    return {
        std::istreambuf_iterator<char>(f),
        std::istreambuf_iterator<char>()
    };
}

} // namespace

InstallationVerifier::InstallationVerifier()
    : m_appdir(getAppdir())
    , m_oldVersion(false)
{
    const InstallationState state = verifyInstallation();
    switch (state) {
        case InstallationState::OK:       std::cout << "The installed system is: OK\n"; break;
        case InstallationState::OUTDATED: std::cout << "The installed system is: OUTDATED\n"; break;
        case InstallationState::DAMAGED:  std::cout << "The installed system is: DAMAGED\n"; break;
        case InstallationState::MISSING:  std::cout << "The installed system is: MISSING\n"; break;
        default:                          std::cerr << "Unknown status in switch(state)\n"; break;
    }
}

fs::path InstallationVerifier::getAppimagePayloadPath()
{
    if (fs::exists("/opt/synapseHome/launchUi")) {
        return m_appdir / "usr/share/synapseHomeInstaller/payload/synapseHome/guiDevice";
    }
    return m_appdir / "usr/share/synapseHomeInstaller/payload/synapseHome/doorDevice";
}

bool InstallationVerifier::loadManifest(const fs::path& manifestPath)
{
    QFile f(QString::fromStdString(manifestPath.string()));
    if (!f.open(QIODevice::ReadOnly)) return false;

    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &error);

    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    const QJsonObject root = doc.object();

    if (!root.value("build_id").isString() ||
        root.value("build_id").toString().isEmpty() ||
        !root.value("entries").isArray())
        return false;

    const QJsonArray entries = root.value("entries").toArray();
    if (entries.isEmpty()) return false;

    m_entries.clear();

    for (const auto& v : entries) {
        if (!v.isObject()) return false;

        const QJsonObject o = v.toObject();

        if (!o.value("source_rel").isString() ||
            !o.value("target").isString() ||
            !o.value("size").isDouble() ||
            !o.value("sha256").isString())
            return false;

        const double size = o.value("size").toDouble();
        const std::string hash = o.value("sha256").toString().toStdString();

        if (size < 0 || size != std::floor(size) ||
            hash.size() != 64 ||
            !std::all_of(hash.begin(), hash.end(), [](unsigned char c) {
                return std::isxdigit(c);
            }))
            return false;

        if (o.value("source_rel").toString().isEmpty() ||
            o.value("target").toString().isEmpty())
            return false;

        m_entries.push_back({
            o.value("source_rel").toString().toStdString(),
            o.value("target").toString().toStdString(),
            static_cast<uintmax_t>(size),
            hash
        });
    }

    return true;
}

std::string InstallationVerifier::getBuildIdFromManifest (const fs::path& manifestPath)
{
    QFile f(QString::fromStdString(manifestPath.string()));
    if (!f.open(QIODevice::ReadOnly)) return "";

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return "";

    const QJsonObject root = doc.object();
    return root.value("build_id").toString().toStdString();
}

bool InstallationVerifier::checkEntries(const fs::path& home) const
{
    for (const auto& e : m_entries) {
        if (e.sourceRel == ".synapseHome-build-id") {
            continue;
        }

        fs::path target = e.target;
        if (e.target.rfind("$HOME/", 0) == 0) {
            if (home.empty()) {
                std::cerr << "HOME_UNRESOLVED: " << e.target << "\n";
                return false;
            }
            target = home / e.target.substr(6);
        }

        std::error_code ec;
        if (fs::is_symlink(target, ec)) {
            std::cerr << "SYMLINK: " << target << "\n";
            return false;
        }
        if (!fs::exists(target, ec) || ec) {
            std::cerr << "MISSING: " << target << "\n";
            return false;
        }

        const auto actualSize = fs::file_size(target, ec);
        if (ec) {
            std::cerr << "SIZE_ERROR: " << target << " (" << ec.message() << ")\n";
            return false;
        }
        if (actualSize != e.size) {
            std::cerr << "SIZE_MISMATCH: " << target
                      << " (expected " << e.size << ", got " << actualSize << ")\n";
            return false;
        }

        const std::string actualHash = sha256File(target);
        if (actualHash.empty()) {
            std::cerr << "HASH_READ_ERROR: " << target << "\n";
            return false;
        }
        if (actualHash != e.sha256) {
            std::cerr << "HASH_MISMATCH: " << target
                      << " (expected " << e.sha256 << ", got " << actualHash << ")\n";
            return false;
        }
    }
    return true;
}

InstallationVerifier::InstallationState InstallationVerifier::verifyInstallation()
{
    const fs::path localMachineAppPath = "/opt/synapseHome";
    if (!fs::exists(localMachineAppPath)) {
        std::cerr << "Installation directory not found: "
              << localMachineAppPath << '\n';
        
        return InstallationState::MISSING;
    }

    m_oldVersion = false;

    const fs::path payload = getAppimagePayloadPath();
    if (!loadManifest(localMachineAppPath / "manifest.json")) {
        std::cerr << "Failed to load installation manifest: "
              << localMachineAppPath / "manifest.json" << '\n';

        return InstallationState::DAMAGED;
    }

    // ID from the .synapseHome-build-id file in the AppImage
    const std::string appimageBuildId = trim(readFile(payload / ".synapseHome-build-id"));
    // ID from the manifest.json file in the AppImage
    const std::string appimageManifestBuildId = getBuildIdFromManifest(payload / "manifest.json");
    // ID from the .synapseHome-build-id file on the local machine (/opt/synapseHome/)
    const std::string instBuildId = trim(readFile(localMachineAppPath / ".synapseHome-build-id"));
    // ID from the manifest.json file on the local machine (/opt/synapseHome/)
    const std::string instManifestBuildId = getBuildIdFromManifest(localMachineAppPath / "manifest.json");

    // The manifest.json and the .synapseHome-build-id should contain a id and
    // should NOT be empty
    if (appimageManifestBuildId.empty() || appimageBuildId.empty()) {
        std::cerr << "The manifest.json or the .synapseHome-build-id file in the AppImage is empty" << '\n'
            << "  The AppImage is damaged or not build succesfully!" << '\n';

        return InstallationState::DAMAGED;
    }
    if (instBuildId.empty() || instManifestBuildId.empty()) {
        std::cerr << "The manifest.json or the .synapseHome-build-id file on your local machine is empty" << '\n';

        return InstallationState::DAMAGED;
    }

    if (appimageManifestBuildId != appimageBuildId) {
        std::cerr << "Build ID mismatch between .synapseHome-build-id and manifest.json in the AppImage!" << '\n'
            << "  The AppImage is damaged or not build succesfully!" << '\n'
            << "  Manifest: " << appimageManifestBuildId << '\n'
            << "  Application: " << appimageBuildId << '\n';

        return InstallationState::DAMAGED;
    }

    if (instBuildId != instManifestBuildId) {
        std::cerr << "Build ID mismatch between .synapseHome-buid-id and manifest.json on your local machine!" << '\n'
            << "  Manifest: " << instManifestBuildId << '\n'
            << "  Application: " << instBuildId << '\n';

        return InstallationState::DAMAGED;
    }

    const auto user = synapse::installer::resolveTargetUser();
    const fs::path home = user.valid ? user.home : fs::path{};

    // Check against the local manifest (/opt/synapseHome/manifest.json)
    if (!checkEntries(home)) {
        return InstallationState::DAMAGED;
    }

    if (instBuildId != appimageBuildId) {
        std::cerr << "Installed version is outdated.\n"
            << "  Installed Build ID: " << instBuildId << '\n'
            << "  This installer's Build ID: " << appimageBuildId << '\n';

        m_oldVersion = true;

        return InstallationState::OUTDATED;
    }

    return InstallationState::OK;
}

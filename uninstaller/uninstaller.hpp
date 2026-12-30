#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace synapse {

struct Options {
    bool purge_desktop = false;
    bool purge_config  = false;
    bool dry_run       = false;
    std::filesystem::path manifest_path = "/opt/synapseHome/manifest.json";
    std::filesystem::path state_dir     = "/var/lib/synapseHome";
    std::filesystem::path wrapper_path  = "$HOME/.local/bin/synapseHome";
};

struct Entry {
    std::string target;
};

struct Report {
    std::vector<std::filesystem::path> removed;
    std::vector<std::filesystem::path> skipped;
    std::vector<std::string> errors;
};

Options parse_args(int argc, char** argv);
Report uninstall(const Options& opts);

} // namespace synapse

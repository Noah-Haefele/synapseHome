#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace synapse {

struct Options {
    bool purge_desktop = false;
    bool purge_config  = false;
    bool dry_run       = false;
    std::string target_user;
    std::filesystem::path manifest_path = "/opt/synapseHome/manifest.json";
    std::filesystem::path state_dir     = "/var/lib/synapseHome";
    std::filesystem::path wrapper_path  = "$HOME/.local/bin/synapse";
};

struct Entry {
    std::string target;
};

struct Report {
    std::filesystem::path target_home;
    std::vector<std::filesystem::path> removed;
    std::vector<std::filesystem::path> moved;
    std::vector<std::filesystem::path> skipped;
    std::vector<std::string> errors;
};

/// Parses CLI arguments into an Options struct or exits on --help.
Options parse_args(int argc, char** argv);

/// Executes the manifest-driven uninstall and returns a summary of actions and errors.
Report uninstall(const Options& opts);

} // namespace synapse

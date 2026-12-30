#include "uninstaller.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

namespace synapse {
namespace fs = std::filesystem;

namespace {

std::vector<Entry> load_targets(const fs::path& manifest) {
    std::ifstream in(manifest, std::ios::binary);
    if (!in) throw std::runtime_error("Failed to open manifest: " + manifest.string());
    std::ostringstream ss;
    ss << in.rdbuf();

    std::vector<Entry> out;
    static const std::regex re(R"#("target"\s*:\s*"([^"]+)")#");
    const std::string data = ss.str();
    for (std::sregex_iterator it(data.begin(), data.end(), re), end; it != end; ++it) {
        out.push_back(Entry{(*it)[1].str()});
    }
    return out;
}

fs::path expand_home(const fs::path& raw) {
    std::string s = raw.string();
    if (s.rfind("$HOME", 0) == 0) {
        const char* home = std::getenv("HOME");
        if (!home || !*home) throw std::runtime_error("HOME is not set");
        s.replace(0, 5, home);
    }
    return fs::path(s).lexically_normal();
}

bool has_segment(const fs::path& p, std::string_view seg) {
    for (const auto& part : p) {
        if (part == seg) return true;
    }
    return false;
}

bool should_keep(const fs::path& target, const Options& opts) {
    const std::string s   = target.generic_string();
    const std::string ext = target.extension().string();

    const bool desktop_or_icon =
        ext == ".desktop" || has_segment(target, "icons") || ext == ".png" || ext == ".svg";
    const bool config_or_state =
        s.find("/.config/synapseHome") != std::string::npos ||
        s.find("/.local/state/synapseHome") != std::string::npos ||
        s.find("/opt/synapseHome/config/") != std::string::npos;

    if (!opts.purge_desktop && desktop_or_icon) return true;
    if (!opts.purge_config  && config_or_state) return true;
    return false;
}

void remove_empty_parents(fs::path dir, const fs::path& stop_at) {
    std::error_code ec;
    while (!dir.empty() && dir != stop_at && fs::exists(dir, ec)) {
        if (!fs::is_empty(dir, ec)) break;
        fs::remove(dir, ec);
        dir = dir.parent_path();
    }
}

fs::path self_exe_path() {
    std::error_code ec;
    auto p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path{} : p.lexically_normal();
}

bool is_under(const fs::path& p, const fs::path& dir) {
    if (p.empty() || dir.empty()) return false;
    const std::string ps = p.generic_string();
    const std::string ds = dir.lexically_normal().generic_string();
    return ps == ds || ps.rfind(ds + "/", 0) == 0;
}

void remove_tree_if_exists(const fs::path& p, bool dry_run, Report& rep) {
    std::error_code ec;
    if (!fs::exists(p, ec) && !fs::is_symlink(p, ec)) return;
    if (!dry_run) {
        fs::remove_all(p, ec);
        if (ec) {
            rep.errors.push_back("Failed to remove " + p.string() + ": " + ec.message());
            return;
        }
    }
    rep.removed.push_back(p);
}

void move_file(const fs::path& from, const fs::path& to, bool is_exe, Report& rep) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::rename(from, to, ec);
    if (ec) {
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            rep.errors.push_back("Failed to copy " + from.string() + " -> " + to.string() + ": " + ec.message());
            return;
        }
        if (is_exe) {
            ::unlink(from.c_str());
        } else {
            fs::remove(from, ec);
        }
    }
    rep.removed.push_back(to);
}

void finalize_state_and_self(const Options& opts,
                             const fs::path& manifest_used,
                             bool is_purge,
                             Report& rep) {
    std::error_code ec;
    const fs::path home           = std::getenv("HOME") ? fs::path(std::getenv("HOME")) : fs::path{};
    const fs::path state_dir      = expand_home(opts.state_dir);
    const fs::path state_manifest = state_dir / "manifest.json";
    const fs::path wrapper        = expand_home(opts.wrapper_path);
    const fs::path self           = self_exe_path();

    const bool self_in_opt   = is_under(self, "/opt/synapseHome");
    const bool self_in_state = is_under(self, state_dir);

    if (is_purge) {
        if (!home.empty()) {
            remove_tree_if_exists(home / ".config/synapseHome", opts.dry_run, rep);
            remove_tree_if_exists(home / ".local/state/synapseHome", opts.dry_run, rep);
        }

        if (fs::exists(manifest_used, ec)) {
            if (!opts.dry_run) fs::remove(manifest_used, ec);
            rep.removed.push_back(manifest_used);
        }
        if (manifest_used != state_manifest && fs::exists(state_manifest, ec)) {
            if (!opts.dry_run) fs::remove(state_manifest, ec);
            rep.removed.push_back(state_manifest);
        }
        if (fs::exists(wrapper, ec) || fs::is_symlink(wrapper, ec)) {
            if (!opts.dry_run) fs::remove(wrapper, ec);
            rep.removed.push_back(wrapper);
        }
        if (self_in_state || self_in_opt) {
            if (!opts.dry_run) ::unlink(self.c_str());
            rep.removed.push_back(self);
        }

        if (!opts.dry_run) {
            remove_empty_parents(fs::path("/opt/synapseHome"), fs::path("/opt"));
            if (fs::is_empty(state_dir, ec)) fs::remove(state_dir, ec);
            remove_empty_parents(state_dir.parent_path(), fs::path("/var"));
        }
    } else {
        if (fs::exists(manifest_used, ec) && manifest_used != state_manifest) {
            if (!opts.dry_run) {
                move_file(manifest_used, state_manifest, false, rep);
            } else {
                rep.removed.push_back(state_manifest);
            }
        }
        if (self_in_opt) {
            const fs::path moved_self = state_dir / self.filename();
            if (!opts.dry_run) {
                move_file(self, moved_self, true, rep);
            } else {
                rep.removed.push_back(moved_self);
            }
        }

        if (!opts.dry_run) {
            remove_empty_parents(fs::path("/opt/synapseHome"), fs::path("/opt"));
        }
    }
}

} // namespace

Options parse_args(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        if (a == "--purge") {
            opts.purge_desktop = opts.purge_config = true;
        } else if (a == "--purge-desktop") {
            opts.purge_desktop = true;
        } else if (a == "--purge-config") {
            opts.purge_config = true;
        } else if (a == "--dry-run") {
            opts.dry_run = true;
        } else if (a == "--manifest" && i + 1 < argc) {
            opts.manifest_path = argv[++i];
        } else if (a == "--state-dir" && i + 1 < argc) {
            opts.state_dir = argv[++i];
        } else if (a == "--wrapper" && i + 1 < argc) {
            opts.wrapper_path = argv[++i];
        } else if (a == "--help" || a == "-h") {
            std::cout
                << "synapse-uninstall - Remove synapseHome using its installation manifest\n\n"
                << "Usage:\n"
                << "  synapse-uninstall [OPTIONS]\n\n"
                << "Default behavior (no flags):\n"
                << "  Removes installed binaries, libraries, assets, and systemd user units\n"
                << "  listed in manifest.json. Moves manifest.json and this uninstaller to\n"
                << "  /var/lib/synapseHome/ so you can run --purge later, and removes\n"
                << "  /opt/synapseHome/ if it becomes empty.\n"
                << "  Keeps desktop integration (.desktop, icons) and config/state files.\n\n"
                << "Options:\n"
                << "  --dry-run                  Show what would be removed/moved without changing anything\n"
                << "  --purge-desktop            Also remove .desktop files and icons (.png, .svg)\n"
                << "  --purge-config             Also remove config and state files\n"
                << "  --purge                    Full uninstall (shortcut for --purge-desktop --purge-config).\n"
                << "                             Also removes ~/.config/synapseHome,\n"
                << "                             ~/.local/state/synapseHome, the wrapper script,\n"
                << "                             manifest.json, this uninstaller itself, and\n"
                << "                             empty /opt/synapseHome and /var/lib/synapseHome dirs.\n"
                << "  --manifest PATH            Path to manifest.json\n"
                << "                             (default: /opt/synapseHome/manifest.json,\n"
                << "                              falls back to <state-dir>/manifest.json)\n"
                << "  --state-dir DIR            Directory used to keep manifest & uninstaller on\n"
                << "                             partial uninstall (default: /var/lib/synapseHome)\n"
                << "  --wrapper PATH             Path to the wrapper script removed on --purge\n"
                << "                             (default: $HOME/.local/bin/synapseHome)\n"
                << "  -h, --help                 Show this help message and exit\n\n"
                << "Examples:\n"
                << "  synapse-uninstall --dry-run          Preview a partial uninstall\n"
                << "  synapse-uninstall                    Uninstall app, keep config & icons\n"
                << "  synapse-uninstall --purge --dry-run  Preview a complete removal\n"
                << "  synapse-uninstall --purge            Remove everything completely\n";
            std::exit(0);
        } else {
            throw std::runtime_error("Unknown option: " + std::string(a));
        }
    }
    return opts;
}

Report uninstall(const Options& opts) {
    Report rep;
    const bool is_purge = opts.purge_desktop && opts.purge_config;

    std::error_code ec;
    fs::path manifest = expand_home(opts.manifest_path);
    const fs::path state_manifest = expand_home(opts.state_dir) / "manifest.json";
    if (!fs::exists(manifest, ec) && fs::exists(state_manifest, ec)) {
        manifest = state_manifest;
    }

    const auto entries  = load_targets(manifest);
    const fs::path home = std::getenv("HOME") ? fs::path(std::getenv("HOME")) : fs::path{};

    for (const auto& e : entries) {
        fs::path target;
        try {
            target = expand_home(e.target);
        } catch (const std::exception& ex) {
            rep.errors.push_back(ex.what());
            continue;
        }

        if (should_keep(target, opts)) {
            rep.skipped.push_back(target);
            continue;
        }

        if (!fs::exists(target, ec) && !fs::is_symlink(target, ec)) continue;

        if (!opts.dry_run && !fs::remove(target, ec)) {
            rep.errors.push_back("Failed to remove " + target.string() + ": " + ec.message());
            continue;
        }
        rep.removed.push_back(target);

        if (!opts.dry_run) {
            const fs::path stop = (!home.empty() && is_under(target, home))
                                      ? home
                                      : fs::path("/opt");
            remove_empty_parents(target.parent_path(), stop);
        }
    }

    finalize_state_and_self(opts, manifest, is_purge, rep);
    return rep;
}

} // namespace synapse

int main(int argc, char** argv) {
    try {
        const auto opts = synapse::parse_args(argc, argv);
        const auto rep  = synapse::uninstall(opts);
        for (const auto& p : rep.removed) {
            std::cout << (opts.dry_run ? "[dry-run] " : "") << p << '\n';
        }
        for (const auto& err : rep.errors) {
            std::cerr << "error: " << err << '\n';
        }
        return rep.errors.empty() ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 2;
    }
}

#include "uninstaller.hpp"

#include <cstdlib>
#include <cerrno>
#include <fstream>
#include <iostream>
#include <optional>
#include <pwd.h>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <sys/types.h>
#include <unistd.h>

namespace synapse {
namespace fs = std::filesystem;

namespace {

struct TargetUser {
    fs::path home;
    std::optional<uid_t> uid;
    std::optional<gid_t> gid;

    static TargetUser from_passwd(const passwd* pw) {
        return {fs::path(pw->pw_dir), pw->pw_uid, pw->pw_gid};
    }
};

std::optional<uid_t> parse_uid_env(const char* name) {
    const char* val = std::getenv(name);
    if (!val || !*val) return std::nullopt;
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(val, &end, 10);
    return (end != val && *end == '\0') ? std::optional<uid_t>(parsed) : std::nullopt;
}

/// Resolves the target user across sudo, pkexec, and su - root shells.
TargetUser resolve_target_user(std::string_view explicit_user) {
    if (!explicit_user.empty()) {
        std::string name(explicit_user);
        if (const passwd* pw = ::getpwnam(name.c_str())) return TargetUser::from_passwd(pw);
        throw std::runtime_error("Unknown target user: " + name);
    }

    // Elevated helpers replace HOME with /root, so recover the invoking UID first.
    for (const char* env : {"PKEXEC_UID", "SUDO_UID"}) {
        if (auto uid = parse_uid_env(env)) {
            if (const passwd* pw = ::getpwuid(*uid)) return TargetUser::from_passwd(pw);
        }
    }

    TargetUser out;
    const uid_t euid = ::geteuid();
    if (const char* env_home = std::getenv("HOME"); env_home && *env_home) {
        const fs::path candidate = fs::path(env_home).lexically_normal();
        if (euid != 0 || candidate != "/root") out.home = candidate;
    }
    if (const passwd* pw = ::getpwuid(euid)) {
        out.uid = pw->pw_uid;
        out.gid = pw->pw_gid;
        if (out.home.empty()) out.home = fs::path(pw->pw_dir);
    }
    return out;
}

/// Extracts manifest target paths via a lightweight JSON field scan.
std::vector<Entry> load_targets(const fs::path& manifest) {
    std::ifstream in(manifest, std::ios::binary);
    if (!in) throw std::runtime_error("Failed to open manifest: " + manifest.string());

    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string data = ss.str();

    std::vector<Entry> out;
    static const std::regex re(R"#("target"\s*:\s*"([^"]+)")#");
    for (std::sregex_iterator it(data.begin(), data.end(), re), end; it != end; ++it) {
        out.push_back(Entry{(*it)[1].str()});
    }
    return out;
}

fs::path expand_home(const fs::path& raw, const fs::path& home) {
    std::string s = raw.string();
    if (s.rfind("$HOME", 0) == 0) {
        if (home.empty()) throw std::runtime_error("Could not resolve target HOME for: " + raw.string());
        s.replace(0, 5, home.string());
    }
    return fs::path(s).lexically_normal();
}

bool is_under(const fs::path& p, const fs::path& dir) {
    if (p.empty() || dir.empty()) return false;
    const std::string ps = p.lexically_normal().generic_string();
    const std::string ds = dir.lexically_normal().generic_string();
    return ps == ds || ps.rfind(ds + "/", 0) == 0;
}

/// Preserves desktop/icon or config/state entries unless the matching purge flag is set.
bool should_keep(const fs::path& target, const Options& opts) {
    const std::string s   = target.generic_string();
    const std::string ext = target.extension().string();
    const bool desktop_or_icon =
        ext == ".desktop" || ext == ".png" || ext == ".svg" || s.find("/icons/") != std::string::npos;
    const bool config_or_state =
        s.find("/.config/synapseHome") != std::string::npos ||
        s.find("/.local/state/synapseHome") != std::string::npos ||
        s.find("/opt/synapseHome/config/") != std::string::npos;
    return (!opts.purge_desktop && desktop_or_icon) || (!opts.purge_config && config_or_state);
}

/// Prunes empty ancestor directories up to, but not including, stop_at.
void remove_empty_parents(fs::path dir, const fs::path& stop_at) {
    std::error_code ec;
    const fs::path norm_stop = stop_at.lexically_normal();
    while (!dir.empty() && dir.lexically_normal() != norm_stop && is_under(dir, norm_stop)) {
        if (!fs::is_directory(dir, ec) || !fs::is_empty(dir, ec)) break;
        fs::remove(dir, ec);
        if (ec) break;
        dir = dir.parent_path();
    }
}

void remove_path(const fs::path& p, bool recursive, bool dry_run, Report& rep) {
    if (p.empty()) return;
    std::error_code ec;
    if (!fs::exists(p, ec) && !fs::is_symlink(p, ec)) return;
    if (!dry_run) {
        recursive ? fs::remove_all(p, ec) : fs::remove(p, ec);
        if (ec) {
            rep.errors.push_back("Failed to remove " + p.string() + ": " + ec.message());
            return;
        }
    }
    rep.removed.push_back(p);
}

/// Moves a file via rename with a copy-unlink fallback across mount boundaries.
void move_file(const fs::path& from, const fs::path& to, bool is_exe, Report& rep) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    if (ec) {
        rep.errors.push_back("Failed to create dir " + to.parent_path().string() + ": " + ec.message());
        return;
    }

    fs::rename(from, to, ec);
    if (ec) {
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            rep.errors.push_back("Failed to copy " + from.string() + " -> " + to.string() + ": " + ec.message());
            return;
        }
        if (is_exe) {
            fs::permissions(to, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                                    fs::perms::others_read | fs::perms::others_exec,
                            fs::perm_options::replace, ec);
        }
        if (::unlink(from.c_str()) != 0) {
            rep.errors.push_back("Copied to " + to.string() + " but failed to remove " + from.string());
            return;
        }
    }
    rep.moved.push_back(to);
}

void print_help() {
    std::cout
        << "synapseHomeUninstaller - Remove synapseHome using its installation manifest\n\n"
        << "Usage: synapseHomeUninstaller [options]\n\n"
        << "Options:\n"
        << "  --dry-run                    Preview changes without modifying disk\n"
        << "  --purge-desktop              Also remove .desktop entries and icons\n"
        << "  --purge-config               Also remove config and state directories\n"
        << "  --purge                      Full uninstall (--purge-desktop + --purge-config)\n"
        << "  --target-user, --user USER   Target account for $HOME expansion (su root fallback)\n"
        << "  --manifest PATH              Manifest path (default: /opt/synapseHome/manifest.json)\n"
        << "  --state-dir DIR              Retained state dir (default: /var/lib/synapseHome)\n"
        << "  --wrapper PATH               CLI wrapper removed on --purge (default: $HOME/.local/bin/synapse)\n"
        << "  -h, --help                   Show this help message and exit\n\n"
        << "Examples for removing everything in different variations depending on the linux-configuration:\n"
        << "  sudo synapse --uninstall --purge\n"
        << "  su -c 'SUDO_USER=noah synapse --uninstall --purge'\n"
        << "  su -c 'synapse --uninstall --target-user noah --purge'\n";
}

std::string escape_json(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\' || c == '"') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

void write_remaining_manifest(const fs::path& out_path, const std::vector<Entry>& remaining, Report& rep) {
    std::error_code ec;
    fs::create_directories(out_path.parent_path(), ec);
    if (ec) {
        rep.errors.push_back("Failed to create dir " + out_path.parent_path().string() + ": " + ec.message());
        return;
    }

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        rep.errors.push_back("Failed to write manifest: " + out_path.string());
        return;
    }

    out << "{\n  \"entries\": [\n";
    for (std::size_t i = 0; i < remaining.size(); ++i) {
        out << "    {\"target\": \"" << escape_json(remaining[i].target) << "\"}";
        out << (i + 1 < remaining.size() ? ",\n" : "\n");
    }
    out << "  ]\n}\n";
    rep.moved.push_back(out_path);
}

/// Purges user/state/wrapper files or moves manifest and binary into state_dir for later.
void finalize_state_and_self(const Options& opts, const TargetUser& user,
                             const fs::path& manifest_used, bool full_purge,
                             const std::vector<Entry>& remaining, Report& rep) {
    std::error_code ec;
    const fs::path state_dir          = expand_home(opts.state_dir, user.home);
    const fs::path state_manifest     = state_dir / "manifest.json";
    const fs::path remaining_manifest = state_dir / "manifest.remaining.json";
    const fs::path wrapper            = expand_home(opts.wrapper_path, user.home);

    fs::path self;
    if (const auto p = fs::read_symlink("/proc/self/exe", ec); !ec) {
        std::string s = p.string();
        constexpr std::string_view suffix = " (deleted)";
        if (s.size() >= suffix.size() &&
            s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0) {
            s.erase(s.size() - suffix.size());
        }
        self = fs::path(s).lexically_normal();
    }

    if (opts.purge_config && !user.home.empty()) {
        remove_path(user.home / ".config/synapseHome", true, opts.dry_run, rep);
        remove_path(user.home / ".local/state/synapseHome", true, opts.dry_run, rep);
    }

    if (full_purge) {
        remove_path(manifest_used, false, opts.dry_run, rep);
        if (manifest_used != state_manifest) remove_path(state_manifest, false, opts.dry_run, rep);
        if (manifest_used != remaining_manifest) remove_path(remaining_manifest, false, opts.dry_run, rep);
        if (!user.home.empty()) remove_path(wrapper, false, opts.dry_run, rep);

        if (!self.empty() && (is_under(self, "/opt/synapseHome") || is_under(self, state_dir))) {
            if (!opts.dry_run) {
                if (::unlink(self.c_str()) != 0 && errno != ENOENT) {
                    rep.errors.push_back("Failed to remove self: " + self.string());
                } else {
                    rep.removed.push_back(self);
                }
            } else {
                rep.removed.push_back(self);
            }
        }

        if (!opts.dry_run) {
            remove_path("/opt/synapseHome", true, false, rep);
            if (fs::is_directory(state_dir, ec) && fs::is_empty(state_dir, ec)) fs::remove(state_dir, ec);
            remove_empty_parents(state_dir.parent_path(), "/var");
        }
        return;
    }

    auto stage = [&](const fs::path& from, const fs::path& to, bool is_exe) {
        if (from.empty() || from == to || (!fs::exists(from, ec) && !fs::is_symlink(from, ec))) return;
        opts.dry_run ? rep.moved.push_back(to) : move_file(from, to, is_exe, rep);
    };
    stage(manifest_used, state_manifest, false);

    if (!opts.dry_run) write_remaining_manifest(remaining_manifest, remaining, rep);
    else rep.moved.push_back(remaining_manifest);

    if (!self.empty() && is_under(self, "/opt/synapseHome")) stage(self, state_dir / self.filename(), true);
    if (!opts.dry_run) remove_empty_parents("/opt/synapseHome", "/opt");
}

} // namespace

Options parse_args(int argc, char** argv) {
    Options opts;
    auto take = [&](int& i, std::string_view flag) -> std::string_view {
        if (i + 1 >= argc) throw std::runtime_error("Missing value for " + std::string(flag));
        return argv[++i];
    };

    for (int i = 1; i < argc; ++i) {
        const std::string_view a = argv[i];
        if      (a == "--purge")                        opts.purge_desktop = opts.purge_config = true;
        else if (a == "--purge-desktop")                opts.purge_desktop = true;
        else if (a == "--purge-config")                 opts.purge_config = true;
        else if (a == "--dry-run")                      opts.dry_run = true;
        else if (a == "--target-user" || a == "--user") opts.target_user = take(i, a);
        else if (a == "--manifest")                     opts.manifest_path = take(i, a);
        else if (a == "--state-dir")                    opts.state_dir = take(i, a);
        else if (a == "--wrapper")                      opts.wrapper_path = take(i, a);
        else if (a == "--help" || a == "-h")            { print_help(); std::exit(0); }
        else                                            throw std::runtime_error("Unknown option: " + std::string(a));
    }
    return opts;
}

Report uninstall(const Options& opts) {
    Report rep;
    const TargetUser user = resolve_target_user(opts.target_user);
    rep.target_home = user.home;

    std::error_code ec;
    fs::path manifest = expand_home(opts.manifest_path, user.home);
    const fs::path state_manifest = expand_home(opts.state_dir, user.home) / "manifest.json";
    if (!fs::exists(manifest, ec) && fs::exists(state_manifest, ec)) manifest = state_manifest;

    std::error_code self_ec;
    fs::path self;
    if (const auto p = fs::read_symlink("/proc/self/exe", self_ec); !self_ec) {
        self = p.lexically_normal();
    }
    const bool keep_self_for_stage =
        !(opts.purge_desktop && opts.purge_config) && !self.empty() && is_under(self, "/opt/synapseHome");

    std::vector<Entry> remaining;
    for (const auto& e : load_targets(manifest)) {
        fs::path target;
        try {
            target = expand_home(e.target, user.home);
        } catch (const std::exception& ex) {
            rep.errors.push_back(ex.what());
            remaining.push_back(e);
            continue;
        }
        if (should_keep(target, opts)) {
            rep.skipped.push_back(target);
            remaining.push_back(e);
            continue;
        }
        const std::size_t errors_before = rep.errors.size();

        if (keep_self_for_stage && target == self) {
            remaining.push_back(e);
            continue;
        }

        remove_path(target, false, opts.dry_run, rep);
        if (!opts.dry_run) {
            if (rep.errors.size() > errors_before) remaining.push_back(e);
            const fs::path stop = (!user.home.empty() && is_under(target, user.home)) ? user.home : fs::path("/opt");
            remove_empty_parents(target.parent_path(), stop);
        }
    }

    finalize_state_and_self(opts, user, manifest, opts.purge_desktop && opts.purge_config, remaining, rep);
    return rep;
}

} // namespace synapse

int main(int argc, char** argv) {
    try {
        const auto opts = synapse::parse_args(argc, argv);
        const auto rep  = synapse::uninstall(opts);
        for (const auto& p : rep.moved)   std::cout << (opts.dry_run ? "[dry-run] move -> " : "move -> ") << p << '\n';
        for (const auto& p : rep.removed) std::cout << (opts.dry_run ? "[dry-run] remove " : "remove ") << p << '\n';
        for (const auto& e : rep.errors)  std::cerr << "error: " << e << '\n';
        return rep.errors.empty() ? 0 : 1;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 2;
    }
}

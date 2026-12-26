#include "appdir.hpp"

#include <filesystem>

namespace fs = std::filesystem;

fs::path getAppdir()
{
    std::error_code ec;
    fs::path exe = fs::canonical("/proc/self/exe", ec);
    if (ec) {
        return {};
    }

    for (fs::path candidate = exe.parent_path(); !candidate.empty(); candidate = candidate.parent_path()) {
        ec.clear();
        if (fs::is_directory(candidate / "usr/share/synapseHomeInstaller/payload", ec) && !ec) {
            return candidate;
        }
        if (candidate == candidate.parent_path()) {
            break;
        }
    }

    return {};
}

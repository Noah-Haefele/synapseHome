#include "target_user.hpp"

#include <cerrno>
#include <cstdlib>
#include <pwd.h>
#include <system_error>
#include <unistd.h>

namespace fs = std::filesystem;

namespace synapse::installer {

TargetUser resolveTargetUser()
{
    const char* name = std::getenv("SUDO_USER");
    if (!name || !*name) {
        name = std::getenv("USER");
    }
    if (!name || !*name) {
        return {};
    }

    errno = 0;
    const passwd* pw = ::getpwnam(name);
    if (!pw) {
        return {};
    }

    return TargetUser{
        pw->pw_name ? std::string(pw->pw_name) : std::string(name),
        pw->pw_uid,
        pw->pw_gid,
        pw->pw_dir ? fs::path(pw->pw_dir) : fs::path{},
        true,
    };
}

bool chownPathRecursive(const fs::path& root, uid_t uid, gid_t gid)
{
    std::error_code ec;
    if (!fs::exists(root, ec) && !fs::is_symlink(root, ec)) {
        return false;
    }

    auto chownOne = [uid, gid](const fs::path& path) {
        std::error_code localEc;
        const std::string nativePath = path.string();
        if (fs::is_symlink(path, localEc)) {
            return ::lchown(nativePath.c_str(), uid, gid) == 0;
        }
        return ::chown(nativePath.c_str(), uid, gid) == 0;
    };

    bool ok = chownOne(root);
    if (fs::is_directory(root, ec)) {
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             it != end;
             it.increment(ec)) {
            if (!chownOne(it->path())) {
                ok = false;
            }
        }
    }

    return ok;
}

}

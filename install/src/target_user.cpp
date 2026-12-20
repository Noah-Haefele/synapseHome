#include "target_user.hpp"

#include <pwd.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace synapse::installer {

TargetUser resolveTargetUser()
{
    const passwd* pw = ::getpwuid(::getuid());
    if (!pw) {
        return {};
    }

    return TargetUser{
        pw->pw_name ? std::string(pw->pw_name) : std::string{},
        pw->pw_uid,
        pw->pw_gid,
        pw->pw_dir ? fs::path(pw->pw_dir) : fs::path{},
        true,
    };
}

}

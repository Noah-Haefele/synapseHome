#pragma once

#include <filesystem>
#include <string>
#include <sys/types.h>

namespace synapse::installer {

struct TargetUser {
    std::string name;
    uid_t uid = 0;
    gid_t gid = 0;
    std::filesystem::path home;
    bool valid = false;
};

TargetUser resolveTargetUser();
bool chownPathRecursive(const std::filesystem::path& root, uid_t uid, gid_t gid);

}

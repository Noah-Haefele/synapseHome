#pragma once

#include <QString>
#include <QStringList>
#include <filesystem>

class SystemdServiceManager
{
public:
    enum class DeviceType {
        Gui,
        Door,
    };

    enum class ServiceSelection {
        None,
        Backend,
        BackendAndGui,
    };

    struct TargetUser {
        QString name;
        uid_t uid = 0;
        gid_t gid = 0;
        std::filesystem::path home;
        bool valid = false;
    };

    QString configure(DeviceType device, ServiceSelection selection) const;

private:
    static TargetUser resolveTargetUser();
    static QString runSystemctl(const TargetUser& user, const QStringList& arguments);
    static QString formatRecoveryHint(const SystemdServiceManager::TargetUser& user, const QStringList& arguments);
};

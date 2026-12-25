#pragma once

#include <QString>
#include <QStringList>
#include <filesystem>
#include "target_user.hpp"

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

    QString configure(DeviceType device, ServiceSelection selection) const;

private:
    static QString runSystemctl(const synapse::installer::TargetUser& user, const QStringList& arguments);
    static QString formatRecoveryHint(const synapse::installer::TargetUser& user, const QStringList& arguments);
};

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

    QString configure(DeviceType device, ServiceSelection selection) const;

private:
    static QString runSystemctl(const QStringList& arguments);
};

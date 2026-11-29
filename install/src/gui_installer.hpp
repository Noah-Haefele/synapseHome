#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>
#include "file_copier.hpp"
#include "systemd_service_manager.hpp"

class GuiInstaller : public QObject
{
    Q_OBJECT

    Q_PROPERTY(
        int currentInstallationPage
        READ currentInstallationPage
        NOTIFY currentInstallationPageChanged
    )

    Q_PROPERTY(
        bool isGuiDevice
        READ isGuiDevice
        NOTIFY deviceTypeChanged
    )

public:
    // Device type selected in the installer
    enum DeviceType {
        GuiDevice,
        DoorDevice,
    };

    // Services selected in the installer
    enum Service {
        None,
        Backend,
        BackendGui,
    };

    explicit GuiInstaller(FileCopier& fileCopier, QObject *parent = nullptr);

    Q_ENUM(DeviceType);
    Q_ENUM(Service);

    Q_INVOKABLE void nextInstallationPage();
    Q_INVOKABLE void installDevice(DeviceType deviceType);
    Q_INVOKABLE QString service(Service service);
    Q_INVOKABLE void finishGuiInstaller();
    Q_INVOKABLE void launchApplication();

    int currentInstallationPage() const;
    bool isGuiDevice() const;

private:
    FileCopier& m_fileCopier;
    SystemdServiceManager m_systemdServiceManager;

    void quitGuiInstaller();

    int m_currentInstallationPage = 1;
    DeviceType m_deviceType = GuiDevice;
    bool m_deviceConfigured = false;

signals:
    void currentInstallationPageChanged();
    void deviceTypeChanged();
};

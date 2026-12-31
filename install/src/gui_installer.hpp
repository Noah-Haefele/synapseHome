#pragma once

#include "file_copier.hpp"
#include "service_manager.hpp"
#include "installation_verifier.hpp"

#include <QObject>
#include <QtQml/qqmlregistration.h>

class GuiInstaller : public QObject
{
    Q_OBJECT

    Q_PROPERTY(
        int currentInstallationPage
        READ currentInstallationPage
        NOTIFY currentInstallationPageChanged
    )

    Q_PROPERTY(
        InstallationVerifier::InstallationState installationState
        READ installationState
        NOTIFY installationStateChanged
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

    explicit GuiInstaller(FileCopier& fileCopier, InstallationVerifier& installationVerifier, QObject *parent = nullptr);

    Q_ENUM(DeviceType);
    Q_ENUM(Service);

    Q_INVOKABLE void nextInstallationPage();
    Q_INVOKABLE QString installDevice(DeviceType deviceType);
    Q_INVOKABLE QString service(Service service);
    Q_INVOKABLE void finishGuiInstaller();
    Q_INVOKABLE void launchApplication();

    int currentInstallationPage() const;
    bool isGuiDevice() const;
    InstallationVerifier::InstallationState installationState();

private:
    FileCopier& m_fileCopier;
    SystemdServiceManager m_systemdServiceManager;
    InstallationVerifier& m_installationVerifier;

    void quitGuiInstaller();

    int m_currentInstallationPage = 1;
    DeviceType m_deviceType = GuiDevice;
    bool m_deviceConfigured = false;

signals:
    void currentInstallationPageChanged();
    void installationStateChanged();
    void deviceTypeChanged();
};

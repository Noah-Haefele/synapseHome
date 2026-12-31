#include "gui_installer.hpp"
#include "installation_verifier.hpp"

#include "file_copier.hpp"
#include <iostream>
#include <QCoreApplication>

GuiInstaller::GuiInstaller(FileCopier& fileCopier, InstallationVerifier& installationVerifier, QObject *parent)
    : m_fileCopier(fileCopier)
    , m_installationVerifier(installationVerifier)
    , QObject(parent)
{
}

void GuiInstaller::nextInstallationPage()
{
    m_currentInstallationPage++;
    emit currentInstallationPageChanged();
}

QString GuiInstaller::installDevice(GuiInstaller::DeviceType deviceType)
{
    if (!m_deviceConfigured || m_deviceType != deviceType) {
        QString error;
        switch (deviceType) {
            case GuiDevice:
                error = m_fileCopier.setupGuiDevice();
                break;
            case DoorDevice:
                error = m_fileCopier.setupDoorDevice();
                break;
        }
        if (!error.isEmpty()) {
            return error;
        }

        m_deviceType = deviceType;
        m_deviceConfigured = true;
        emit deviceTypeChanged();
    }
    return {};
}

QString GuiInstaller::service(GuiInstaller::Service service)
{
    const auto device = m_deviceType == GuiDevice
        ? SystemdServiceManager::DeviceType::Gui
        : SystemdServiceManager::DeviceType::Door;
    const auto selection = [service] {
        switch (service) {
            case None:
                return SystemdServiceManager::ServiceSelection::None;
            case Backend:
                return SystemdServiceManager::ServiceSelection::Backend;
            case BackendGui:
                return SystemdServiceManager::ServiceSelection::BackendAndGui;
        }
        return SystemdServiceManager::ServiceSelection::None;
    }();

    if (m_deviceType == DoorDevice && service == BackendGui) {
        return "The GUI service is only available for GUI installations.";
    }

    const QString error = m_systemdServiceManager.configure(device, selection);
    if (!error.isEmpty()) {
        std::cerr << error.toStdString() << '\n';
        return error;
    }

    return {};
}

InstallationVerifier::InstallationState GuiInstaller::installationState()
{
    return m_installationVerifier.verifyInstallation();
}

void GuiInstaller::finishGuiInstaller()
{
    GuiInstaller::quitGuiInstaller();
}

void GuiInstaller::launchApplication()
{
    GuiInstaller::quitGuiInstaller();
}

int GuiInstaller::currentInstallationPage() const
{
    return m_currentInstallationPage;
}

bool GuiInstaller::isGuiDevice() const
{
    if (m_deviceType == GuiDevice) {
        return true;
    }
    return false;
}

void GuiInstaller::quitGuiInstaller()
{
    QCoreApplication::quit();
}

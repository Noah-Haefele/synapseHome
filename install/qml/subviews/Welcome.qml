import QtQuick
import sHInstaller
import GuiInstaller
import "../components"

Rectangle {
    property int installationState
    color: Theme.colors.primaryBackground

    readonly property var stateTexts: ({
        [InstallationVerifier.InstallationState.OK]: {
            title: "Welcome back to synapseHome",
            description: "A working installation of synapseHome was found.",
            info: "Your installation is up to date. You can continue using synapseHome, configure a separate installation or uninstall the existing version.",
            next: "Click Reinstall to install the version provided by your AppImage, or Remove to uninstall synapseHome.",
            button: "Reinstall",
        },

        [InstallationVerifier.InstallationState.MISSING]: {
            title: "Welcome to synapseHome",
            description: "This wizard will guide you through installing synapseHome.",
            info: "You will be able to select your device type, configure the required services and customize your installation.",
            next: "Click Next to get started.",
            button: "Next",
        },

        [InstallationVerifier.InstallationState.DAMAGED]: {
            title: "Installation needs repair",
            description: "An existing installation of synapseHome was found, but some files appear to be missing or damaged.",
            info: "To restore functionality, you can reinstall synapseHome or remove the existing installation.",
            next: "Click Reinstall to restore your installation, or Remove to uninstall synapseHome.",
            button: "Reinstall",
        },

        [InstallationVerifier.InstallationState.OUTDATED]: {
            title: "Update synapseHome",
            description: "An older version of synapseHome was found.",
            info: "You can update your existing installation to the version provided by your AppImage. Your installation settings will be preserved where possible.",
            next: "Click Update to install the latest version available in your AppImage, or Remove to uninstall synapseHome.",
            button: "Update"
        }
    })

    readonly property var currentTexts: stateTexts[installationState] || stateTexts[InstallationVerifier.MISSING]

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 30
        width: parent.width * 0.75

        spacing: 18

        Text {
            text: currentTexts.title
            font.pixelSize: 30
            font.weight: Font.DemiBold
            color: Theme.colors.text
        }

        Rectangle {
            width: 55
            height: 4
            color: Theme.colors.blue
            radius: 2
        }

        Text {
            width: parent.width
            text: currentTexts.description
            font.pixelSize: 16
            color: Theme.colors.secondaryText
            wrapMode: Text.WordWrap
        }

        Text {
            width: parent.width
            text: currentTexts.info
            font.pixelSize: 15
            color: Theme.colors.tertiaryText
            wrapMode: Text.WordWrap
            lineHeight: 1.3
        }

        Text {
            width: parent.width
            text: currentTexts.next
            font.pixelSize: 14
            font.weight: Font.Medium
            color: Theme.colors.tex
            wrapMode: Text.WordWrap
        }
    }

    Row {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 35
        anchors.bottomMargin: 30

        spacing: 12
        
        ModernButton {
            text: currentTexts.button
            symbol: {
                switch (currentTexts.button) {
                    case "Next": "\u2192"; break;
                    case "Reinstall": "\u27F3"; break;
                    case "Update": "\u21BB"; break;
                    default: ""; break;
                }
            }
            textColor: Theme.colors.oppositeText

            backgroundColor: Theme.colors.primaryAccent
            width: 140
            height: 48

            onClicked: GuiInstaller.nextInstallationPage()
        }

        // Auxilary button (Uninstall-button only)
        ModernButton {
            visible: installationState != InstallationVerifier.InstallationState.MISSING
            
            text: "Remove"
            symbol: "\u{1F5D1}"
            textColor: Theme.colors.oppositeText

            backgroundColor: Theme.colors.red
            width: 140
            height: 48
        }
    }
}

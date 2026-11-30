// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "../theme"
import "../components"
ColumnLayout {
    id: settings
    objectName: "settingsPage"
    property int category: 0
    spacing: 14
    Label { text: qsTr("Settings"); color: Theme.text; font.pixelSize: 28; font.weight: Font.DemiBold }
    Label { text: qsTr("Make the launcher yours. Changes are saved automatically."); color: Theme.muted; font.pixelSize: 13; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: [qsTr("Game"), qsTr("Launcher"), qsTr("Integrations"), qsTr("Advanced")]
            ActionButton {
                required property string modelData
                required property int index
                text: modelData
                primary: settings.category === index
                implicitHeight: 36
                implicitWidth: Math.max(100, contentItem.implicitWidth + 28)
                font.pixelSize: 13
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData
                Accessible.description: settings.category === index ? qsTr("Selected settings section") : qsTr("Open settings section")
                onClicked: { settings.category = index; settingsScroll.contentItem.contentY = 0 }
            }
        }
        Item { Layout.fillWidth: true }
    }
    ScrollView {
        id: settingsScroll
        clip: true
        Layout.fillWidth: true; Layout.fillHeight: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 16
            Card {
                visible: settings.category === 0
                Layout.fillWidth: true; implicitHeight: directoryLayout.implicitHeight + 40
                ColumnLayout {
                    id: directoryLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 12
                    Label { text: qsTr("Game installation"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Choose your Modern Warfare 2 (2009) installation."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 12
                        Input { text: launcher.gameDirectory; readOnly: true; Layout.fillWidth: true; Layout.minimumWidth: 0; Accessible.name: qsTr("Game directory") }
                        ActionButton { text: qsTr("Browse…"); enabled: !launcher.busy; onClicked: folder.open() }
                        ActionButton { text: qsTr("Find in Steam"); enabled: !launcher.busy; onClicked: launcher.detectGames() }
                    }
                    SelectInput {
                        visible: launcher.detectedGames.length > 0; Layout.fillWidth: true
                        model: launcher.detectedGames; currentIndex: -1
                        displayText: qsTr("Choose a detected Steam installation…")
                        enabled: !launcher.busy; onActivated: launcher.useDetectedGame(currentIndex)
                        Accessible.name: qsTr("Detected game installations")
                    }
                    Label { text: launcher.containsGame ? qsTr("Game files found.") : qsTr("Choose a folder containing iw4mp.exe."); color: launcher.containsGame ? Theme.accent : Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        ActionButton { text: qsTr("Open directory"); implicitHeight: 32; font.pixelSize: 12; onClicked: launcher.openDirectory() }
                    }
                }
            }
            Card {
                visible: settings.category === 1
                Layout.fillWidth: true; implicitHeight: updateLayout.implicitHeight + 40
                ColumnLayout {
                    id: updateLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { text: qsTr("Launcher updates"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: launcherUpdates.status; textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    TransferProgress { visible: launcherUpdates.busy; Layout.fillWidth: true; value: launcherUpdates.progress; indeterminate: launcherUpdates.progress === 0 }
                    RowLayout {
                        ActionButton { text: qsTr("Check for updates"); enabled: !launcher.busy && !launcherUpdates.busy && launcherUpdates.version !== ""; onClicked: launcherUpdates.check() }
                        ActionButton { text: qsTr("Install update and restart"); visible: launcherUpdates.available; enabled: !launcher.busy; primary: true; onClicked: launcherUpdates.install() }
                        ActionButton { text: qsTr("Cancel"); visible: launcherUpdates.busy; onClicked: launcherUpdates.cancel() }
                    }
                }
            }
            Card {
                visible: settings.category === 2
                Layout.fillWidth: true; implicitHeight: integrationLayout.implicitHeight + 40
                ColumnLayout {
                    id: integrationLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { text: qsTr("Steam and server links"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Open website server links in this launcher, or add both clients to your Steam library with their artwork."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 8
                        ActionButton { text: qsTr("Use launcher for iw4x links"); enabled: !launcher.busy; onClicked: launcher.registerProtocol() }
                        ActionButton { text: qsTr("Add clients to Steam"); enabled: launcher.containsGame && !launcher.busy; onClicked: steamDialog.open() }
                        ActionButton { text: qsTr("Use GUI for game-triggered updates"); visible: Qt.platform.os === "windows"; enabled: launcher.containsGame && !launcher.busy; onClicked: bridgeDialog.open() }
                    }
                }
            }
            Card {
                visible: settings.category === 1
                Layout.fillWidth: true; implicitHeight: 82
                RowLayout {
                    anchors.fill: parent; anchors.margins: 20
                    Label { text: qsTr("Home background"); color: Theme.text; Layout.fillWidth: true }
                    SelectInput { Layout.preferredWidth: 190; model: launcher.homeMapNames; currentIndex: launcher.homeMapIds.indexOf(launcher.homeMap); onActivated: launcher.homeMap = launcher.homeMapIds[currentIndex]; Accessible.name: qsTr("Home background map") }
                }
            }
            Card {
                visible: settings.category === 1
                Layout.fillWidth: true; implicitHeight: backgroundsLayout.implicitHeight + 40
                ColumnLayout {
                    id: backgroundsLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { text: qsTr("Optional 3D backgrounds"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: heroMap.packStatus; textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    TransferProgress { visible: heroMap.downloading; Layout.fillWidth: true; value: heroMap.downloadProgress }
                    RowLayout {
                        ActionButton { text: qsTr("Download 3D backgrounds"); visible: !heroMap.packInstalled; enabled: heroMap.downloadAvailable && !heroMap.downloading; onClicked: heroMap.downloadPack() }
                        ActionButton { text: qsTr("Cancel download"); visible: heroMap.downloading; onClicked: heroMap.cancelDownload() }
                    }
                }
            }
            Card {
                visible: settings.category === 3
                Layout.fillWidth: true; implicitHeight: catalogueSettings.implicitHeight + 40
                ColumnLayout {
                    id: catalogueSettings
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { text: qsTr("Mod catalogue"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Choose the catalogue used to discover mods. New entries appear automatically."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Input { text: launcher.modCatalogueUrl; placeholderText: qsTr("https://raw.githubusercontent.com/owner/iw4x-mod-catalogue/main/catalog.json"); Layout.fillWidth: true; font.pixelSize: 12; enabled: !launcher.busy && !launcher.modCatalogueLoading; onEditingFinished: launcher.modCatalogueUrl = text; Accessible.name: qsTr("Mod catalogue URL") }
                    Label { text: launcher.modCatalogueStatus; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }
            }
            Card {
                visible: settings.category === 3
                Layout.fillWidth: true; implicitHeight: advancedLayout.implicitHeight + 40
                ColumnLayout {
                    id: advancedLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    enabled: !launcher.busy
                    spacing: 10
                    Label { text: qsTr("Network and launch options"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Game download proxy"); color: Theme.text; font.pixelSize: 13 }
                    Input { text: launcher.proxy; placeholderText: qsTr("http://host:port or socks5://host:port"); Layout.fillWidth: true; implicitHeight: 36; font.pixelSize: 12; echoMode: TextInput.PasswordEchoOnEdit; onEditingFinished: launcher.proxy = text; Accessible.name: qsTr("Game downloads proxy") }
                    Label { text: qsTr("Optional. Applies to game downloads."); color: Theme.muted; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Label { text: qsTr("Launch arguments"); color: Theme.text; font.pixelSize: 13; Layout.topMargin: 6 }
                    Input { text: launcher.launchArguments; placeholderText: qsTr("e.g. +set com_maxfps 144"); Layout.fillWidth: true; implicitHeight: 36; font.pixelSize: 12; onEditingFinished: launcher.launchArguments = text; Accessible.name: qsTr("Launch arguments") }
                    Label { text: qsTr("Additional game commands. Quote arguments that contain spaces."); color: Theme.muted; font.pixelSize: 12; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                }
            }
            Card {
                visible: settings.category === 0
                Layout.fillWidth: true; implicitHeight: preferences.implicitHeight + 40
                ColumnLayout {
                    id: preferences
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    enabled: !launcher.busy; spacing: 12
                    Label { text: qsTr("Launch preferences"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Preferred client"); color: Theme.muted; Layout.fillWidth: true }
                        SelectInput { Layout.preferredWidth: 190; model: [qsTr("IW4x · x86"), qsTr("IW4x (mm) · x64")]; currentIndex: launcher.architecture; onActivated: launcher.architecture = currentIndex; Accessible.name: qsTr("Preferred client") }
                        Label { text: qsTr("Downloads"); color: Theme.muted }
                        SpinBox { from: 1; to: 99; value: launcher.jobs; implicitHeight: 36; onValueModified: launcher.jobs = value; Accessible.name: qsTr("Parallel download limit") }
                    }
                    CheckBox { text: qsTr("Check for updates before Play"); font.family: Theme.fontFamily; font.pixelSize: 12; checked: launcher.updateBeforePlay; onToggled: launcher.updateBeforePlay = checked }
                    CheckBox { text: qsTr("Include x86 prereleases"); font.family: Theme.fontFamily; font.pixelSize: 12; checked: launcher.prerelease; onToggled: launcher.prerelease = checked }
                    Label { text: qsTr("Update / repair always checks the selected client and its required files. Server Join uses x86."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: (launcherUpdates.version ? qsTr("IW4x Launcher %1").arg(launcherUpdates.version) : qsTr("IW4x Launcher")) + " · GPL-3.0-or-later"; color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true }
        ActionButton { text: qsTr("View logs"); implicitHeight: 32; font.pixelSize: 12; onClicked: launcher.openLogs() }
    }
    FolderDialog { id: folder; title: qsTr("Locate Modern Warfare 2"); onAccepted: launcher.inspectDirectory(selectedFolder) }
    Dialog {
        id: bridgeDialog; objectName: "bridgeIntegrationDialog"; parent: Overlay.overlay; anchors.centerIn: parent
        title: qsTr("Use GUI for game updates?"); modal: true; width: Math.min(440, parent.width - 40)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ColumnLayout { Label { Layout.fillWidth: true; text: qsTr("Install a small helper in your selected game folder so game-triggered updates open this GUI. Any existing launcher is backed up first. Close the game before continuing."); wrapMode: Text.WordWrap; color: Theme.text } }
        onAccepted: launcher.installGameBridge()
    }
    Dialog {
        id: steamDialog; objectName: "steamIntegrationDialog"; parent: Overlay.overlay; anchors.centerIn: parent
        title: qsTr("Add clients to Steam?"); modal: true; width: Math.min(440, parent.width - 40)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ColumnLayout { Label { Layout.fillWidth: true; text: qsTr("Steam may need to close and restart to save library entries. Save anything you are doing in Steam first. A Steam session that started this launcher will be left running."); wrapMode: Text.WordWrap; color: Theme.text } }
        onAccepted: launcher.addSteamShortcuts()
    }
}

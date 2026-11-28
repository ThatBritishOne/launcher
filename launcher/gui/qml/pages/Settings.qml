// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "../theme"
import "../components"
ColumnLayout {
    spacing: 16
    Label { text: qsTr("Settings"); color: Theme.text; font.pixelSize: 28; font.weight: Font.DemiBold }
    Label { text: qsTr("Your game, your way."); color: Theme.muted; font.pixelSize: 14 }
    ScrollView {
        Layout.fillWidth: true; Layout.fillHeight: true
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 16
            Card {
                Layout.fillWidth: true; implicitHeight: directoryLayout.implicitHeight + 40
                ColumnLayout {
                    id: directoryLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 12
                    Label { text: qsTr("Game installation"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Select your Steam copy of Modern Warfare 2 (2009), containing iw4mp.exe."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 12
                        Input { text: launcher.gameDirectory; readOnly: true; Layout.fillWidth: true; Layout.minimumWidth: 0; Accessible.name: qsTr("Game directory") }
                        ActionButton { text: qsTr("Browse…"); enabled: !launcher.busy; onClicked: folder.open() }
                    }
                    Label { text: launcher.containsGame ? qsTr("iw4mp.exe found. Steam ownership has not been checked.") : qsTr("iw4mp.exe was not found in this directory."); color: launcher.containsGame ? Theme.accent : Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        ActionButton { text: qsTr("Open directory"); implicitHeight: 32; font.pixelSize: 12; onClicked: launcher.openDirectory() }
                        Label { text: qsTr("Settings are saved automatically."); color: Theme.muted; font.pixelSize: 12 }
                    }
                }
            }
            Card {
                Layout.fillWidth: true; implicitHeight: 82
                RowLayout {
                    anchors.fill: parent; anchors.margins: 20
                    Label { text: qsTr("Home background"); color: Theme.text; Layout.fillWidth: true }
                    SelectInput { Layout.preferredWidth: 190; model: launcher.homeMapNames; currentIndex: launcher.homeMapIds.indexOf(launcher.homeMap); onActivated: launcher.homeMap = launcher.homeMapIds[currentIndex]; Accessible.name: qsTr("Home background map") }
                }
            }
            Card {
                Layout.fillWidth: true; implicitHeight: catalogueSettings.implicitHeight + 40
                ColumnLayout {
                    id: catalogueSettings
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { text: qsTr("Mod catalogue"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    Label { text: qsTr("Raw HTTPS JSON URL from your mod repository. Catalogue changes appear without a launcher update."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Input { text: launcher.modCatalogueUrl; placeholderText: qsTr("https://raw.githubusercontent.com/owner/iw4x-mod-catalogue/main/catalog.json"); Layout.fillWidth: true; font.pixelSize: 12; enabled: !launcher.busy && !launcher.modCatalogueLoading; onEditingFinished: launcher.modCatalogueUrl = text; Accessible.name: qsTr("Mod catalogue URL") }
                    Label { text: launcher.modCatalogueStatus; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }
            }
            Card {
                Layout.fillWidth: true; implicitHeight: preferences.implicitHeight + 40
                ColumnLayout {
                    id: preferences
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    enabled: !launcher.busy; spacing: 12
                    Label { text: qsTr("Client preferences"); color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: qsTr("Preferred client"); color: Theme.muted; Layout.fillWidth: true }
                        SelectInput { Layout.preferredWidth: 190; model: [qsTr("IW4x · x86"), qsTr("IW4x (mm) · x64")]; currentIndex: launcher.architecture; onActivated: launcher.architecture = currentIndex; Accessible.name: qsTr("Preferred client") }
                        Label { text: qsTr("Downloads"); color: Theme.muted }
                        SpinBox { from: 1; to: 99; value: launcher.jobs; implicitHeight: 36; onValueModified: launcher.jobs = value; Accessible.name: qsTr("Parallel download limit") }
                    }
                    Input { text: launcher.launchArguments; placeholderText: qsTr("Launch arguments (quote arguments containing spaces)"); Layout.fillWidth: true; implicitHeight: 36; font.pixelSize: 12; onEditingFinished: launcher.launchArguments = text; Accessible.name: qsTr("Launch arguments") }
                    CheckBox { text: qsTr("Check for updates before Play"); font.family: Theme.fontFamily; font.pixelSize: 12; checked: launcher.updateBeforePlay; onToggled: launcher.updateBeforePlay = checked }
                    CheckBox { text: qsTr("Include x86 prereleases"); font.family: Theme.fontFamily; font.pixelSize: 12; checked: launcher.prerelease; onToggled: launcher.prerelease = checked }
                    Label { text: qsTr("Update / repair always checks the selected client and its required files. Server Join uses x86."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("Launcher %1 · GPL-3.0-or-later").arg(launcher.version); color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true }
        ActionButton { text: qsTr("View logs"); implicitHeight: 32; font.pixelSize: 12; onClicked: launcher.openLogs() }
    }
    FolderDialog { id: folder; title: qsTr("Locate Modern Warfare 2"); onAccepted: launcher.inspectDirectory(selectedFolder) }
}

// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
ColumnLayout {
    id: page
    property bool active: false
    property bool catalogue: false
    objectName: "modsPage"
    property string removalId: ""
    onActiveChanged: if (active) { launcher.refreshMods(); launcher.refreshCatalogue() }
    spacing: 16
    RowLayout {
        Layout.fillWidth: true
        ColumnLayout {
            spacing: 5
            Label { text: qsTr("Mods"); color: Theme.text; font.pixelSize: 28; font.weight: Font.DemiBold }
            Label { text: qsTr("Make the game your own."); color: Theme.muted; font.pixelSize: 14 }
        }
        Item { Layout.fillWidth: true }
        ActionButton { text: qsTr("Open mods folder"); enabled: launcher.containsGame && !launcher.busy; onClicked: launcher.openModsDirectory() }
        ActionButton { text: qsTr("Refresh"); enabled: !launcher.busy && !launcher.modCatalogueLoading; onClicked: { launcher.refreshMods(); launcher.refreshCatalogue(true) } }
    }
    Card {
        Layout.fillWidth: true
        implicitHeight: summary.implicitHeight + 36
        RowLayout {
            id: summary
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 18 }
            spacing: 16
            ColumnLayout {
                Layout.fillWidth: true; spacing: 6
                Label { text: launcher.activeMod ? qsTr("Enabled: %1").arg(launcher.activeModName) : qsTr("Mods disabled"); textFormat: Text.PlainText; color: launcher.activeMod ? Theme.accent : Theme.text; font.pixelSize: 17; Layout.fillWidth: true; elide: Text.ElideRight }
                Label { text: qsTr("Your choice applies on the next Play. IW4x loads one full mod folder at a time."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }
            ActionButton { text: qsTr("Disable mod"); enabled: launcher.activeMod !== "" && !launcher.busy; onClicked: launcher.activeMod = "" }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true; spacing: 6
        Label { text: qsTr("Mod profiles"); color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold }
        Label { text: qsTr("Save your enabled mod and launch arguments for this game folder. Camo selections are managed separately."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            SelectInput { id: profiles; model: launcher.modProfiles; Layout.fillWidth: true; Layout.minimumWidth: 0; Accessible.name: qsTr("Saved mod profile") }
            ActionButton { text: qsTr("Apply"); implicitHeight: 36; enabled: profiles.currentIndex >= 0 && !launcher.busy; onClicked: launcher.loadModProfile(profiles.currentText) }
            ActionButton { text: qsTr("Save new..."); implicitHeight: 36; enabled: !launcher.busy; onClicked: profileDialog.open() }
            ActionButton { text: qsTr("Delete"); implicitHeight: 36; enabled: profiles.currentIndex >= 0 && !launcher.busy; onClicked: launcher.deleteModProfile(profiles.currentText) }
        }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 8
        ActionButton { text: qsTr("Installed (%1)").arg(launcher.mods.length); primary: !page.catalogue; implicitHeight: 34; font.pixelSize: 12; onClicked: page.catalogue = false }
        ActionButton { text: qsTr("Catalogue (%1)").arg(launcher.modCatalog.length); primary: page.catalogue; implicitHeight: 34; font.pixelSize: 12; onClicked: page.catalogue = true }
        Item { Layout.fillWidth: true }
    }
    Label { visible: page.catalogue; text: launcher.modCatalogueStatus; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    ActionButton { visible: launcher.modCatalogueDownloading; text: qsTr("Cancel download"); implicitHeight: 32; onClicked: launcher.cancelModDownload() }
    Label { visible: launcher.modsMessage !== ""; text: launcher.modsMessage; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    Card {
        Layout.fillWidth: true; Layout.fillHeight: true
        clip: true
        ListView {
            id: list
            visible: !page.catalogue
            anchors.fill: parent; anchors.margins: 8
            clip: true; spacing: 2
            model: launcher.mods
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool selected: modelData.kind !== "camo-library" && launcher.activeMod === modelData.name
                width: list.width; height: 68; radius: 6
                color: selected ? "#172515" : "transparent"
                RowLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Label { text: row.modelData.displayName || row.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 14; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: row.modelData.path; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                    Label { visible: row.selected; text: qsTr("ENABLED"); color: Theme.accent; font.pixelSize: 10; font.letterSpacing: 1 }
                    ActionButton {
                        text: row.modelData.kind === "camo-library" ? qsTr("Configure") : launcher.activeMod === row.modelData.name ? qsTr("Disable") : qsTr("Enable")
                        implicitHeight: 34; implicitWidth: 82; primary: !row.selected; enabled: !launcher.busy
                        onClicked: {
                            if (row.modelData.kind === "camo-library") launcher.configureCatalogMod(row.modelData.catalogId)
                            else launcher.activeMod = launcher.activeMod === row.modelData.name ? "" : row.modelData.name
                        }
                        Accessible.name: text + " " + (row.modelData.displayName || row.modelData.name)
                    }
                    ActionButton {
                        text: qsTr("Uninstall"); visible: row.modelData.managed === true
                        implicitHeight: 34; enabled: !launcher.busy
                        onClicked: { page.removalId = row.modelData.catalogId; removalDialog.open() }
                    }
                }
            }
            ColumnLayout {
                anchors.centerIn: parent; width: Math.min(parent.width - 40, 440)
                visible: list.count === 0; spacing: 12
                Label { text: launcher.containsGame ? qsTr("No mods installed yet") : qsTr("Choose your game directory first"); color: Theme.text; font.pixelSize: 18; Layout.alignment: Qt.AlignHCenter }
                Label { text: launcher.containsGame ? qsTr("Place each mod in its own folder inside mods, then press Refresh. For example: mods/my_mod/mod.ff.") : qsTr("Set the installation directory in Settings to find your installed mods."); color: Theme.muted; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true }
            }
        }
        ListView {
            id: catalogueList
            visible: page.catalogue
            anchors.fill: parent; anchors.margins: 8
            clip: true; spacing: 8
            model: launcher.modCatalog
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: packageRow
                required property var modelData
                width: catalogueList.width; height: packageLayout.implicitHeight + 32
                radius: 6; color: Theme.background
                ColumnLayout {
                    id: packageLayout
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: packageRow.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 18; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: packageRow.modelData.updateAvailable ? qsTr("Installed %1 / available %2").arg(packageRow.modelData.installedVersion).arg(packageRow.modelData.version) : packageRow.modelData.version; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12 }
                    }
                    Label { text: packageRow.modelData.author + " / " + packageRow.modelData.category; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: packageRow.modelData.description; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 13; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    Label { text: packageRow.modelData.instructions; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Label { text: packageRow.modelData.source; color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        ActionButton {
                            text: packageRow.modelData.kind === "camo-library" ? (packageRow.modelData.installed ? qsTr("Configure") : qsTr("Install")) : !packageRow.modelData.installed ? qsTr("Install") : launcher.activeMod === packageRow.modelData.folder ? qsTr("Disable") : qsTr("Enable")
                            implicitHeight: 34; implicitWidth: 82; primary: launcher.activeMod !== packageRow.modelData.folder
                            enabled: launcher.containsGame && !launcher.busy && !launcher.modCatalogueLoading
                            onClicked: {
                                if (!packageRow.modelData.installed) launcher.installCatalogMod(packageRow.modelData.id)
                                else if (packageRow.modelData.kind === "camo-library") launcher.configureCatalogMod(packageRow.modelData.id)
                                else launcher.activeMod = launcher.activeMod === packageRow.modelData.folder ? "" : packageRow.modelData.folder
                            }
                        }
                        ActionButton {
                            text: qsTr("Update"); implicitHeight: 34; implicitWidth: 82; primary: true
                            visible: packageRow.modelData.updateAvailable
                            enabled: launcher.containsGame && !launcher.busy && !launcher.modCatalogueLoading
                            onClicked: launcher.updateCatalogMod(packageRow.modelData.id)
                        }
                        ActionButton {
                            text: qsTr("Uninstall"); implicitHeight: 34
                            visible: packageRow.modelData.managed; enabled: !launcher.busy
                            onClicked: { page.removalId = packageRow.modelData.id; removalDialog.open() }
                        }
                    }
                }
            }
        }
    }
    Label { text: qsTr("Compatible client-side add-ons in userraw can run together. This page selects one full mod folder; Server Join uses the server mod."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    Dialog {
        id: removalDialog
        objectName: "modRemovalDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        title: qsTr("Uninstall mod?")
        modal: true; width: Math.min(420, parent.width - 40)
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; text: qsTr("Close the game before uninstalling. Removing a camo pack also restores its applied textures. Modified files will be kept."); color: Theme.text; wrapMode: Text.WordWrap }
        }
        onAccepted: launcher.uninstallCatalogMod(page.removalId)
    }
    Dialog {
        id: profileDialog; parent: Overlay.overlay; anchors.centerIn: parent
        title: qsTr("Save mod profile"); modal: true; width: Math.min(400, parent.width - 40)
        standardButtons: Dialog.Save | Dialog.Cancel
        onOpened: { profileName.text = ""; profileName.forceActiveFocus() }
        contentItem: Input { id: profileName; placeholderText: qsTr("Profile name"); maximumLength: 60; Accessible.name: qsTr("Mod profile name") }
        onAccepted: launcher.saveModProfile(profileName.text)
    }
}

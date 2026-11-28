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
    onActiveChanged: if (active) launcher.refreshMods()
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
        ActionButton { text: qsTr("Refresh"); enabled: !launcher.busy; onClicked: launcher.refreshMods() }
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
                Label { text: launcher.activeMod ? qsTr("Enabled: %1").arg(launcher.activeMod) : qsTr("Mods disabled"); textFormat: Text.PlainText; color: launcher.activeMod ? Theme.accent : Theme.text; font.pixelSize: 17; Layout.fillWidth: true; elide: Text.ElideRight }
                Label { text: qsTr("Your choice applies on the next Play. IW4x loads one full mod folder at a time."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            }
            ActionButton { text: qsTr("Disable mod"); enabled: launcher.activeMod !== "" && !launcher.busy; onClicked: launcher.activeMod = "" }
        }
    }
    Label { visible: launcher.modsMessage !== ""; text: launcher.modsMessage; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    Card {
        Layout.fillWidth: true; Layout.fillHeight: true
        clip: true
        ListView {
            id: list
            anchors.fill: parent; anchors.margins: 8
            clip: true; spacing: 2
            model: launcher.mods
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width; height: 68; radius: 6
                color: launcher.activeMod === modelData.name ? "#172515" : "transparent"
                RowLayout {
                    anchors.fill: parent; anchors.margins: 12; spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Label { text: row.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 14; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: row.modelData.path; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                    Label { visible: launcher.activeMod === row.modelData.name; text: qsTr("ENABLED"); color: Theme.accent; font.pixelSize: 10; font.letterSpacing: 1 }
                    ActionButton { text: launcher.activeMod === row.modelData.name ? qsTr("Disable") : qsTr("Enable"); implicitHeight: 34; implicitWidth: 82; primary: launcher.activeMod !== row.modelData.name; enabled: !launcher.busy; onClicked: launcher.activeMod = launcher.activeMod === row.modelData.name ? "" : row.modelData.name; Accessible.name: text + " " + row.modelData.name }
                }
            }
            ColumnLayout {
                anchors.centerIn: parent; width: Math.min(parent.width - 40, 440)
                visible: list.count === 0; spacing: 12
                Label { text: launcher.containsGame ? qsTr("No mods installed yet") : qsTr("Choose your game directory first"); color: Theme.text; font.pixelSize: 18; Layout.alignment: Qt.AlignHCenter }
                Label { text: launcher.containsGame ? qsTr("Place each mod in its own folder inside mods, then press Refresh. For example: mods/my_mod/mod.ff.") : qsTr("Set the installation directory in Settings to find your installed mods."); color: Theme.muted; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true }
            }
        }
    }
    Label { text: qsTr("Compatible client-side add-ons in userraw can run together. This page selects one full mod folder; Server Join uses the server mod."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
}

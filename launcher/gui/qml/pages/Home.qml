// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
Item {
    id: home
    property bool active: false
    property bool animated: true
    signal showSettings()
    signal showMods()
    ColumnLayout {
        width: Math.min(parent.width, 1320)
        height: parent.height
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 16
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                spacing: 5
                Label { text: qsTr("Your next match starts here."); color: Theme.text; font.pixelSize: 26; font.weight: Font.DemiBold }
                Label { text: qsTr("Modern Warfare 2. Reimagined by the community."); color: Theme.muted; font.pixelSize: 14 }
            }
            Item { Layout.fillWidth: true }
        }
        Rectangle {
            Layout.fillWidth: true
            id: hero
            objectName: "homeHero"
            Layout.preferredHeight: Math.max(250, Math.min(420, width * 0.4))
            Layout.minimumHeight: 240
            Layout.maximumHeight: 420
            color: Theme.surface
            radius: Theme.radius
            clip: true
            Image { anchors.fill: parent; source: heroMap.fallbackSource; fillMode: Image.PreserveAspectCrop; asynchronous: true }
            Loader {
                id: scene
                anchors.fill: parent
                asynchronous: true
                active: hero3dAvailable
                source: "../components/MapBackdrop.qml"
                visible: status === Loader.Ready && heroMap.ready
                opacity: visible ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 400 } }
                onLoaded: item.moving = Qt.binding(() => home.active && home.animated && heroMotionAllowed && Window.active && !launcher.busy)
            }
            Rectangle { anchors.fill: parent; color: "#20000000" }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient { GradientStop { position: 0; color: "#00101215" } GradientStop { position: 0.4; color: "#10101215" } GradientStop { position: 1; color: "#ed101215" } }
            }
            Row {
                anchors { top: parent.top; right: parent.right; margins: 18 }
                spacing: 10
                SelectInput { width: 155; implicitHeight: 30; font.pixelSize: 12; model: launcher.homeMapNames; currentIndex: launcher.homeMapIds.indexOf(launcher.homeMap); onActivated: launcher.homeMap = launcher.homeMapIds[currentIndex]; Accessible.name: qsTr("Home background map") }
                ActionButton { text: home.animated ? qsTr("Pause scene") : qsTr("Animate scene"); visible: scene.visible && heroMotionAllowed; implicitHeight: 28; font.pixelSize: 11; onClicked: home.animated = !home.animated }
            }
            ColumnLayout {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 30 }
                spacing: 12
                Image { source: "qrc:/artwork/logo.png"; Layout.preferredWidth: 180; Layout.preferredHeight: 60; fillMode: Image.PreserveAspectFit; horizontalAlignment: Image.AlignLeft }
                Label { text: qsTr("THE CLASSIC. WITHOUT LIMITS."); color: Theme.text; font.pixelSize: 12; font.letterSpacing: 2 }
                Label { text: qsTr("Dedicated servers. Custom maps. A community that keeps playing."); color: "#ced3cb"; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 14 }
            }
        }
        Card {
            Layout.fillWidth: true
            implicitHeight: 174
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 20; spacing: 14
                RowLayout {
                    Layout.fillWidth: true; spacing: 12
                    SelectInput {
                        model: [qsTr("IW4x · x86"), qsTr("IW4x (mm) · x64")]
                        currentIndex: launcher.architecture
                        enabled: !launcher.busy
                        Layout.preferredWidth: 180
                        Accessible.name: qsTr("Selected client")
                        onActivated: launcher.architecture = currentIndex
                    }
                    Label { text: launcher.clientVersion ? qsTr("Version %1").arg(launcher.clientVersion) : launcher.clientInstalled ? qsTr("Installed · version not recorded") : qsTr("Not installed"); textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                    ActionButton { text: qsTr("Update / repair"); implicitHeight: 36; font.pixelSize: 12; visible: launcher.containsGame; enabled: !launcher.busy; onClicked: launcher.update() }
                }
                RowLayout {
                    Layout.fillWidth: true; spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 4
                        Label { text: launcher.busy ? launcher.status : !launcher.containsGame ? qsTr("Set up your game directory") : launcher.clientInstalled ? qsTr("Ready to play") : qsTr("Install your selected client"); textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 17; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: !launcher.containsGame ? qsTr("Requires the Steam version of Modern Warfare 2 (2009).") : launcher.updateBeforePlay ? qsTr("Updates are installed before launching.") : qsTr("Play without checking for updates."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    }
                    ActionButton { text: !launcher.containsGame ? qsTr("Locate game") : launcher.clientInstalled ? qsTr("Play") : qsTr("Install"); primary: true; implicitWidth: 132; enabled: !launcher.busy; onClicked: launcher.containsGame ? launcher.play() : showSettings() }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: launcher.activeMod ? qsTr("Mod: %1").arg(launcher.activeMod) : qsTr("Mods disabled"); textFormat: Text.PlainText; color: launcher.activeMod ? Theme.accent : Theme.muted; font.pixelSize: 12; Layout.fillWidth: true; elide: Text.ElideRight }
                    ActionButton { text: qsTr("Manage mods"); implicitHeight: 28; font.pixelSize: 11; onClicked: home.showMods() }
                }
            }
        }
        Item { Layout.fillHeight: true; Layout.minimumHeight: 0 }
        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("BUILT FOR THE COMMUNITY"); color: Theme.muted; font.pixelSize: 10; font.letterSpacing: 2 }
            Item { Layout.fillWidth: true }
        }
    }
}

// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
ColumnLayout {
    spacing: 16
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("Downloads"); color: Theme.text; font.pixelSize: 28; font.weight: Font.DemiBold }
        Item { Layout.fillWidth: true }
        ActionButton { text: qsTr("View logs"); implicitHeight: 36; onClicked: launcher.openLogs() }
        ActionButton { text: qsTr("Cancel"); visible: launcher.canCancel; implicitHeight: 36; onClicked: launcher.cancelOperation() }
        ActionButton { text: qsTr("Play offline"); visible: launcher.clientInstalled && !launcher.busy; implicitHeight: 36; onClicked: launcher.playOffline() }
        ActionButton { text: qsTr("Retry"); primary: true; visible: launcher.error.length > 0 && !launcher.busy; onClicked: launcher.retry() }
    }
    Card {
        Layout.fillWidth: true; implicitHeight: summary.implicitHeight + 40
        ColumnLayout {
            id: summary
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 12
            Label { text: launcher.status || qsTr("No active downloads"); textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 20; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Label { text: launcher.operationClient || qsTr("Install or update a client from Home to get started."); color: Theme.muted; font.pixelSize: 12 }
            TransferProgress { Layout.fillWidth: true; value: launcher.progress; indeterminate: launcher.busy && !launcher.progressText; visible: launcher.busy || launcher.status.length > 0 }
            RowLayout {
                Layout.fillWidth: true
                Label { text: launcher.progressText; color: Theme.muted; font.pixelSize: 12 }
                Item { Layout.fillWidth: true }
                Label { text: launcher.speed + (launcher.eta ? qsTr(" · %1 remaining").arg(launcher.eta) : ""); color: Theme.muted; font.pixelSize: 12 }
            }
            Label { text: launcher.error; textFormat: Text.PlainText; color: "#e4b785"; visible: text.length > 0; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        }
    }
    ListView {
        Layout.fillWidth: true; Layout.preferredHeight: Math.min(contentHeight, 180)
        visible: launcher.transfers.length > 0; clip: true; model: launcher.transfers
        ScrollBar.vertical: ScrollBar {}
        delegate: Item {
            required property var modelData
            width: ListView.view.width; height: 52
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 6; spacing: 7
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label { text: modelData.bytes; color: Theme.muted; font.pixelSize: 11 }
                }
                TransferProgress { value: modelData.progress; Layout.fillWidth: true }
            }
        }
    }
    Card {
        Layout.fillWidth: true; Layout.fillHeight: true
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 20; spacing: 12
            Label { text: qsTr("Activity"); color: Theme.muted; font.pixelSize: 12 }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                model: launcher.messages; spacing: 8
                ScrollBar.vertical: ScrollBar {}
                delegate: Label { required property string modelData; text: modelData; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; width: ListView.view.width; wrapMode: Text.WordWrap }
                onCountChanged: positionViewAtEnd()
            }
        }
    }
}

// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
Dialog {
    id: control
    property string message
    modal: true
    anchors.centerIn: parent
    width: Math.min(460, parent.width - 48)
    padding: 24
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle { color: Theme.surface; radius: 12; border.color: Theme.border }
    header: Label { text: control.title; color: Theme.text; font.pixelSize: 21; font.bold: true; padding: 24; bottomPadding: 0 }
    contentItem: ColumnLayout {
        spacing: 24
        Label { text: control.message; textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 14 }
        ActionButton { text: qsTr("Got it"); primary: true; Layout.alignment: Qt.AlignRight; onClicked: control.close() }
    }
    onOpened: forceActiveFocus()
}

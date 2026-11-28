// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "../theme"
Button {
    id: control
    property int column: 0
    objectName: "serverSort" + column
    readonly property bool selected: serverBrowser.sortColumn === column
    implicitHeight: 34
    leftPadding: 0; rightPadding: 0
    Accessible.name: text + (selected ? (serverBrowser.sortDescending ? qsTr(", descending") : qsTr(", ascending")) : "") + qsTr(". Click to sort")
    onClicked: serverBrowser.sort(column)
    background: Rectangle {
        radius: 4; color: control.hovered ? Theme.raised : "transparent"
        border.color: control.activeFocus ? Theme.accent : "transparent"
    }
    contentItem: Row {
        spacing: 7
        Text { text: control.text; color: control.selected ? Theme.text : Theme.muted; font.family: control.font.family; font.pixelSize: 10; font.weight: Font.DemiBold; font.letterSpacing: 0.8; anchors.verticalCenter: parent.verticalCenter }
        Text { text: serverBrowser.sortDescending ? "\u25be" : "\u25b4"; visible: control.selected; color: Theme.accent; font.family: control.font.family; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
    }
}

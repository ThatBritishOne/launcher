// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "../theme"
Button {
    id: control
    property bool primary: false
    implicitHeight: 44
    implicitWidth: Math.max(100, contentItem.implicitWidth + 36)
    hoverEnabled: true
    font.pixelSize: 14
    font.weight: Font.DemiBold
    contentItem: Text {
        text: control.text
        font: control.font
        color: !control.enabled ? Theme.muted : control.primary ? "#101509" : Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 6
        color: !control.enabled ? Theme.raised : control.down ? "#6c961b" : control.primary ? (control.hovered ? "#9bd52b" : Theme.accent) : (control.hovered ? "#30363d" : Theme.raised)
        border.color: control.activeFocus ? Theme.accent : control.primary ? "transparent" : Theme.border
        border.width: control.activeFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: 120 } }
    }
}

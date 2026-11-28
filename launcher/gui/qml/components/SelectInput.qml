// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "../theme"
ComboBox {
    id: control
    implicitHeight: 36
    font.pixelSize: 12
    leftPadding: 12
    rightPadding: 30
    contentItem: Text {
        text: control.displayText; font: control.font; color: Theme.text
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 6; color: control.hovered ? Theme.raised : Theme.surface
        border.color: control.activeFocus ? Theme.accent : Theme.border
    }
    indicator: Canvas {
        x: control.width - 23; y: (control.height - height) / 2
        width: 10; height: 6
        onPaint: {
            const ctx = getContext("2d"); ctx.strokeStyle = "#9aa1a9"; ctx.lineWidth = 1.5
            ctx.moveTo(1, 1); ctx.lineTo(5, 5); ctx.lineTo(9, 1); ctx.stroke()
        }
    }
    delegate: ItemDelegate {
        id: option
        required property var modelData
        required property int index
        width: control.width; height: 34
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: option.modelData; color: option.highlighted ? Theme.accent : Theme.text
            font: control.font; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
        }
        background: Rectangle { radius: 4; color: option.highlighted || option.hovered ? Theme.raised : "transparent" }
    }
    popup: Popup {
        y: control.height + 4
        width: control.width; padding: 5
        implicitHeight: Math.min(contentItem.implicitHeight + 10, 320)
        background: Rectangle { color: Theme.surface; border.color: Theme.border; radius: 7 }
        contentItem: ListView {
            clip: true; implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
    }
}

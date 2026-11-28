// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
ActionButton {
    id: control
    property int navigationIcon: 0
    Accessible.name: text
    leftPadding: 16
    rightPadding: 16
    topPadding: 0
    bottomPadding: 0
    contentItem: RowLayout {
        spacing: 10
        Canvas {
            id: symbol
            Layout.minimumWidth: 18; Layout.maximumWidth: 18
            Layout.minimumHeight: 18; Layout.maximumHeight: 18
            Layout.alignment: Qt.AlignVCenter
            property color ink: !control.enabled ? Theme.muted : control.primary ? "#101509" : Theme.text
            onInkChanged: requestPaint()
            onPaint: {
                const c = getContext("2d")
                c.reset(); c.scale(width / 24, height / 24)
                c.strokeStyle = ink; c.lineWidth = 1.6
                c.lineCap = "round"; c.lineJoin = "round"
                c.beginPath()
                if (control.navigationIcon === 0) {
                    c.moveTo(3, 10); c.lineTo(12, 3); c.lineTo(21, 10)
                    c.moveTo(5, 9); c.lineTo(5, 21); c.lineTo(10, 21)
                    c.lineTo(10, 14); c.lineTo(14, 14); c.lineTo(14, 21)
                    c.lineTo(19, 21); c.lineTo(19, 9)
                } else if (control.navigationIcon === 1) {
                    c.roundedRect(3, 3, 18, 7, 1.5, 1.5)
                    c.roundedRect(3, 14, 18, 7, 1.5, 1.5)
                    c.moveTo(7, 6.5); c.lineTo(7.1, 6.5)
                    c.moveTo(7, 17.5); c.lineTo(7.1, 17.5)
                    c.moveTo(12, 6.5); c.lineTo(17, 6.5)
                    c.moveTo(12, 17.5); c.lineTo(17, 17.5)
                } else if (control.navigationIcon === 2) {
                    c.moveTo(12, 3); c.lineTo(12, 15)
                    c.moveTo(7, 10); c.lineTo(12, 15); c.lineTo(17, 10)
                    c.moveTo(4, 16); c.lineTo(4, 21); c.lineTo(20, 21); c.lineTo(20, 16)
                } else if (control.navigationIcon === 3) {
                    c.moveTo(4, 5); c.lineTo(9, 5)
                    c.bezierCurveTo(7, 0, 17, 0, 15, 5)
                    c.lineTo(20, 5); c.lineTo(20, 10)
                    c.bezierCurveTo(15, 8, 15, 18, 20, 16)
                    c.lineTo(20, 21); c.lineTo(4, 21); c.lineTo(4, 16)
                    c.bezierCurveTo(9, 18, 9, 8, 4, 10); c.closePath()
                } else {
                    for (let i = 0; i < 32; ++i) {
                        const angle = i * Math.PI / 16 - Math.PI / 2
                        const radius = i % 4 === 0 || i % 4 === 3 ? 10 : 8
                        const x = 12 + radius * Math.cos(angle), y = 12 + radius * Math.sin(angle)
                        if (i === 0) c.moveTo(x, y); else c.lineTo(x, y)
                    }
                    c.closePath(); c.moveTo(16, 12); c.arc(12, 12, 4, 0, Math.PI * 2)
                }
                c.stroke()
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            text: control.text; font: control.font
            color: symbol.ink; elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
    }
}

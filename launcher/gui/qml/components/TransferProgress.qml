// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "../theme"
ProgressBar {
    id: control
    implicitHeight: 6
    background: Rectangle { color: Theme.raised; radius: 3 }
    contentItem: Item {
        // The loading segment travels beyond both ends of the track.
        clip: true
        Rectangle {
            width: control.indeterminate ? parent.width * 0.25 : control.visualPosition * parent.width
            x: control.indeterminate ? travel * parent.width : 0
            property real travel: -0.25
            height: parent.height
            radius: 3
            color: Theme.accent
            Behavior on width { NumberAnimation { duration: 180 } }
            NumberAnimation on travel { from: -0.25; to: 1; duration: 1200; loops: Animation.Infinite; running: control.indeterminate && control.visible }
        }
    }
}

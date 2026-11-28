// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "../theme"
TextField {
    id: control
    implicitHeight: 44
    color: Theme.text
    placeholderTextColor: Theme.muted
    selectionColor: Theme.accent
    selectedTextColor: Theme.background
    font.pixelSize: 14
    padding: 12
    background: Rectangle {
        radius: 6
        color: Theme.background
        border.color: control.activeFocus ? Theme.accent : Theme.border
    }
}

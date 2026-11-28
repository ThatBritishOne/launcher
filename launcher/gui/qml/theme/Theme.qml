// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
QtObject {
    readonly property string fontFamily: Qt.platform.os === "windows" ? "Segoe UI" : "Noto Sans"
    readonly property color background: "#101215"
    readonly property color surface: "#191c20"
    readonly property color raised: "#23272c"
    readonly property color border: "#30353b"
    readonly property color accent: "#89BD24"
    readonly property color text: "#f1f3ed"
    readonly property color muted: "#9aa1a9"
    readonly property int radius: 10
    readonly property int spacing: 24
}

// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "theme"
import "components"
import "pages"
ApplicationWindow {
    id: window
    width: 1180; height: 780
    minimumWidth: 940; minimumHeight: 680
    visible: true
    title: qsTr("IW4x Launcher")
    color: Theme.background
    palette.window: Theme.surface
    palette.base: Theme.background
    palette.button: Theme.raised
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.windowText: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.background
    flags: Qt.Window | Qt.FramelessWindowHint
    font.family: Theme.fontFamily
    property int page: 0
    onClosing: (event) => {
        if (launcher.busy) {
            event.accepted = false
            operationDialog.message = launcher.canCancel ? qsTr("Cancel the operation on the Downloads page before closing, or minimise the launcher while it works.") : qsTr("Please let the current operation finish before closing. Launcher update downloads can be cancelled in Settings.")
            operationDialog.open()
        }
    }
    function toggleMaximized() { visibility === Window.Maximized ? showNormal() : showMaximized() }
    Shortcut { sequence: "Ctrl+1"; onActivated: window.page = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: window.page = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: window.page = 2 }
    Shortcut { sequence: "Ctrl+4"; onActivated: window.page = 3 }
    Shortcut { sequence: "Ctrl+5"; onActivated: window.page = 4 }
    header: Rectangle {
        height: 48; color: Theme.surface
        MouseArea {
            anchors.fill: parent
            onPressed: window.startSystemMove()
            onDoubleClicked: window.toggleMaximized()
        }
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 20; spacing: 0
            Image { source: "qrc:/artwork/icon.png"; Layout.preferredWidth: 22; Layout.preferredHeight: 22; fillMode: Image.PreserveAspectFit }
            Label { text: qsTr("IW4x Launcher"); color: Theme.muted; font.pixelSize: 12; leftPadding: 12 }
            Item { Layout.fillWidth: true }
            ActionButton { visible: launcherUpdates.available; text: qsTr("Launcher update available"); implicitHeight: 28; font.pixelSize: 11; onClicked: window.page = 4 }
            Repeater {
                model: [qsTr("Minimise"), qsTr("Maximise or restore"), qsTr("Close")]
                delegate: Button {
                    id: caption
                    required property int index
                    required property string modelData
                    implicitWidth: 48; implicitHeight: 48
                    Accessible.name: modelData
                    ToolTip.visible: hovered
                    ToolTip.text: modelData
                    background: Rectangle { color: caption.hovered ? (caption.index === 2 ? "#ac3434" : Theme.raised) : "transparent" }
                    contentItem: Item {
                        Canvas {
                            anchors.centerIn: parent; width: 12; height: 12
                            onPaint: {
                                const ctx = getContext("2d"); ctx.strokeStyle = "#f1f3ed"; ctx.lineWidth = 1
                                if (caption.index === 0) {ctx.moveTo(1, 6); ctx.lineTo(11, 6)}
                                else if (caption.index === 1) {ctx.rect(1, 1, 10, 10)}
                                else {ctx.moveTo(1, 1); ctx.lineTo(11, 11); ctx.moveTo(11, 1); ctx.lineTo(1, 11)}
                                ctx.stroke()
                            }
                        }
                    }
                    onClicked: index === 0 ? window.showMinimized() : index === 1 ? window.toggleMaximized() : window.close()
                }
            }
        }
    }
    RowLayout {
        anchors.fill: parent; spacing: 0
        Rectangle {
            Layout.preferredWidth: 190; Layout.fillHeight: true; color: Theme.surface
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 20; spacing: 10
                Image { source: "qrc:/artwork/logo.png"; Layout.fillWidth: true; Layout.preferredHeight: 65; fillMode: Image.PreserveAspectFit }
                Label { text: qsTr("LAUNCHER"); color: Theme.muted; font.pixelSize: 10; font.letterSpacing: 3; Layout.alignment: Qt.AlignHCenter; bottomPadding: 28 }
                Repeater {
                    model: [qsTr("Home"), qsTr("Servers"), qsTr("Downloads"), qsTr("Mods"), qsTr("Settings")]
                    delegate: NavigationButton {
                        navigationIcon: index
                        required property int index
                        required property string modelData
                        text: modelData; Layout.fillWidth: true
                        primary: window.page === index
                        onClicked: window.page = index
                    }
                }
                Item { Layout.fillHeight: true }
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
                Label { text: qsTr("COMMUNITY MADE"); color: Theme.muted; font.pixelSize: 9; font.letterSpacing: 1.5; topPadding: 12 }
            }
        }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.minimumWidth: 0
            Layout.margins: 28
            currentIndex: window.page
            Home { Layout.minimumWidth: 0; active: window.page === 0; onShowSettings: window.page = 4; onShowMods: window.page = 3 }
            Servers { Layout.minimumWidth: 0; active: window.page === 1 }
            Downloads { Layout.minimumWidth: 0 }
            Mods { Layout.minimumWidth: 0; active: window.page === 3 }
            Settings { Layout.minimumWidth: 0 }
        }
    }
    InfoDialog { id: operationDialog; parent: Overlay.overlay; title: qsTr("IW4x Launcher") }
    Connections {
        target: launcher
        function onOperationStarted() { window.page = 2 }
        function onAttentionNeeded(message) { operationDialog.message = message; operationDialog.open() }
    }
    CamoWindow {}
    // Native resize operations retain window-manager snapping and scaling.
    Repeater {
        model: [Qt.TopEdge, Qt.BottomEdge, Qt.LeftEdge, Qt.RightEdge,
                Qt.TopEdge | Qt.LeftEdge, Qt.TopEdge | Qt.RightEdge,
                Qt.BottomEdge | Qt.LeftEdge, Qt.BottomEdge | Qt.RightEdge]
        delegate: MouseArea {
            required property int modelData
            readonly property bool edgeleft: (modelData & Qt.LeftEdge) !== 0
            readonly property bool edgeright: (modelData & Qt.RightEdge) !== 0
            readonly property bool edgetop: (modelData & Qt.TopEdge) !== 0
            readonly property bool edgebottom: (modelData & Qt.BottomEdge) !== 0
            readonly property bool corner: (edgeleft || edgeright) && (edgetop || edgebottom)
            parent: window.contentItem
            z: 10
            enabled: window.visibility !== Window.Maximized
            x: edgeright ? parent.width - width : 0
            y: edgetop ? -48 : edgebottom ? parent.height - height : -40
            width: edgeleft || edgeright ? (corner ? 10 : 5) : parent.width
            height: edgetop || edgebottom ? (corner ? 10 : 5) : parent.height + 40
            cursorShape: corner ? ((edgeleft && edgetop) || (edgeright && edgebottom) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor) : edgeleft || edgeright ? Qt.SizeHorCursor : Qt.SizeVerCursor
            onPressed: window.startSystemResize(modelData)
        }
    }
}

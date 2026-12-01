// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"
ColumnLayout {
    id: page
    property bool active: false
    property string selectedMode: ""
    readonly property int mapWidth: 104
    readonly property int modeWidth: width > 820 ? 148 : 126
    readonly property int playersWidth: 72
    readonly property int actionsWidth: 142
    spacing: 12
    onActiveChanged: if (active && serverNetworkEnabled && !serverBrowser.updated && !serverBrowser.loading) serverBrowser.refresh()
    function applyFilters() {
        serverBrowser.filter(search.text, selectedMode, occupied.checked)
    }
    RowLayout {
        Layout.fillWidth: true
        ColumnLayout {
            spacing: 5
            Label { text: qsTr("Server browser"); color: Theme.text; font.pixelSize: 26; font.weight: Font.DemiBold }
            Label { text: qsTr("%1 servers · %2 players online").arg(serverBrowser.total).arg(serverBrowser.players); color: Theme.muted; font.pixelSize: 12 }
        }
        Item { Layout.fillWidth: true }
        ActionButton { text: serverBrowser.loading ? qsTr("Refreshing…") : qsTr("Refresh"); implicitHeight: 36; font.pixelSize: 12; enabled: !serverBrowser.loading; onClicked: serverBrowser.refresh() }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 8
        Repeater {
            model: [qsTr("All servers"), qsTr("Favourites"), qsTr("Recent")]
            ActionButton {
                required property string modelData
                required property int index
                text: modelData; primary: serverBrowser.collection === index
                implicitHeight: 32; font.pixelSize: 12
                onClicked: serverBrowser.collection = index
            }
        }
        Item { Layout.fillWidth: true }
        ActionButton { text: qsTr("Import game favourites"); visible: serverBrowser.collection === 1; implicitHeight: 32; font.pixelSize: 12; enabled: launcher.containsGame; onClicked: serverBrowser.importGameFavourites(launcher.gameDirectory) }
        ActionButton { text: qsTr("Clear recent"); visible: serverBrowser.collection === 2; implicitHeight: 32; font.pixelSize: 12; onClicked: serverBrowser.clearRecent() }
        ActionButton { text: qsTr("Join a friend"); implicitHeight: 32; font.pixelSize: 12; enabled: !launcher.busy; onClicked: friendDialog.open() }
    }
    Label {
        visible: serverBrowser.collection === 2 || (serverBrowser.collection === 1 && serverBrowser.importStatus.length > 0)
        text: serverBrowser.collection === 2 ? qsTr("Recent tracks joins launched here. Joins made inside the game are not recorded.") : serverBrowser.importStatus
        textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Input { id: search; placeholderText: qsTr("Search servers, maps or addresses"); implicitHeight: 36; font.pixelSize: 12; Layout.fillWidth: true; Layout.minimumWidth: 0; onTextChanged: page.applyFilters(); Accessible.name: qsTr("Search servers") }
        SelectInput {
            id: modes; Layout.preferredWidth: 180
            model: [qsTr("All modes")].concat(serverBrowser.modes)
            onActivated: { page.selectedMode = currentIndex > 0 ? currentText : ""; page.applyFilters() }
            Accessible.name: qsTr("Game mode")
        }
        CheckBox {
            id: occupied; text: qsTr("Has players"); implicitHeight: 36
            leftPadding: 0; rightPadding: 0
            onToggled: page.applyFilters()
            indicator: Rectangle {
                x: 0; y: (occupied.height - height) / 2; width: 16; height: 16; radius: 4
                color: occupied.checked ? Theme.accent : Theme.surface
                border.color: occupied.activeFocus ? Theme.accent : Theme.border
                Text { anchors.centerIn: parent; text: "\u2713"; visible: occupied.checked; color: Theme.background; font.pixelSize: 12 }
            }
            contentItem: Text {
                text: occupied.text; leftPadding: 24; color: Theme.muted
                font.family: occupied.font.family; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter
            }
        }
    }
    Label {
        visible: serverBrowser.error.length > 0
        text: serverBrowser.error + (serverBrowser.total > 0 ? qsTr(" Showing the previous list.") : "")
        color: "#e4b785"; wrapMode: Text.WordWrap; Layout.fillWidth: true
    }
    Card {
        Layout.fillWidth: true; Layout.fillHeight: true; clip: true
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 1; spacing: 0
            RowLayout {
                Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 24; spacing: 12
                SortHeading { text: qsTr("SERVER"); column: 1; Layout.fillWidth: true; Layout.minimumWidth: 0 }
                SortHeading { text: qsTr("MAP"); column: 2; Layout.preferredWidth: page.mapWidth }
                SortHeading { text: qsTr("MODE"); column: 3; Layout.preferredWidth: page.modeWidth }
                SortHeading { text: qsTr("PLAYERS"); column: 0; Layout.preferredWidth: page.playersWidth }
                Item { Layout.preferredWidth: page.actionsWidth }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
            ListView {
                id: list; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                model: serverBrowser.servers
                spacing: 0
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width - 12; height: 52
                    color: mouse.hovered ? Theme.raised : index % 2 ? "#1c1f23" : "transparent"
                    HoverHandler { id: mouse }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#24292e" }
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12; spacing: 12
                        ColumnLayout {
                            Layout.fillWidth: true; Layout.minimumWidth: 0; spacing: 3
                            Label { text: row.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 13; font.weight: Font.Medium; elide: Text.ElideRight; Layout.fillWidth: true; ToolTip.visible: mouse.hovered; ToolTip.text: text }
                            Label { text: row.modelData.address + (row.modelData.mod ? " · " + row.modelData.mod : ""); textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 10; elide: Text.ElideRight; Layout.fillWidth: true }
                        }
                        Label { text: row.modelData.map; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 12; elide: Text.ElideRight; Layout.preferredWidth: page.mapWidth; Layout.maximumWidth: page.mapWidth }
                        Label { text: row.modelData.mode; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 12; elide: Text.ElideRight; Layout.preferredWidth: page.modeWidth; Layout.maximumWidth: page.modeWidth }
                        ColumnLayout {
                            Layout.preferredWidth: page.playersWidth; spacing: 2
                            Label { text: row.modelData.players + " / " + row.modelData.capacity; color: row.modelData.players > 0 ? Theme.accent : Theme.muted; font.pixelSize: 12 }
                            Label { text: (row.modelData.bots === 1 ? qsTr("%1 bot") : qsTr("%1 bots")).arg(row.modelData.bots); visible: row.modelData.bots > 0; color: Theme.muted; font.pixelSize: 10 }
                        }
                        RowLayout {
                            Layout.preferredWidth: page.actionsWidth; spacing: 6
                            ActionButton { text: row.modelData.favourite ? "\u2605" : "\u2606"; implicitWidth: 32; Layout.preferredWidth: 32; implicitHeight: 30; primary: row.modelData.favourite; Accessible.name: row.modelData.favourite ? qsTr("Remove favourite") : qsTr("Save favourite"); onClicked: serverBrowser.toggleFavourite(row.modelData.address) }
                            ActionButton {
                                text: qsTr("Copy"); implicitWidth: 48; Layout.preferredWidth: 48; implicitHeight: 28; font.pixelSize: 11
                                Accessible.name: qsTr("Copy address for %1").arg(row.modelData.name)
                                onClicked: { serverBrowser.copyAddress(row.modelData.address); notice.text = qsTr("Copied %1").arg(row.modelData.address); noticeTimer.restart() }
                            }
                            ActionButton {
                                id: join
                                enabled: !launcher.busy
                                text: qsTr("Join"); implicitWidth: 48; Layout.preferredWidth: 48; implicitHeight: 28; font.pixelSize: 11
                                contentItem: Text { text: join.text; color: Theme.accent; font: join.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                                background: Rectangle { radius: 5; color: join.hovered ? "#2c391d" : "#20271b"; border.color: join.activeFocus ? Theme.accent : "#3b4b29" }
                                Accessible.name: qsTr("Join %1").arg(row.modelData.name)
                                onClicked: serverBrowser.join(row.modelData.address)
                            }
                        }
                    }
                }
            }
        }
        ColumnLayout {
            anchors.centerIn: parent; width: parent.width - 64; visible: serverBrowser.servers.length === 0
            spacing: 12
            Label { text: serverBrowser.loading ? qsTr("Finding servers…") : serverBrowser.error ? qsTr("Server list unavailable") : serverBrowser.collection === 1 ? qsTr("No favourites to show") : serverBrowser.collection === 2 ? qsTr("No recent servers to show") : serverBrowser.total > 0 ? qsTr("No matching servers") : qsTr("No servers to show"); color: Theme.text; font.pixelSize: 21; Layout.alignment: Qt.AlignHCenter }
            Label { text: serverBrowser.collection === 1 ? qsTr("Save servers with the star button. Check your filters if a favourite is missing.") : serverBrowser.collection === 2 ? qsTr("Servers appear here after a successful game launch. Check your filters if one is missing.") : serverBrowser.total > 0 ? qsTr("Try another search or change your filters.") : qsTr("Refresh to get the latest list from the IW4x master server."); color: Theme.muted; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("%1 of %2 servers").arg(serverBrowser.servers.length).arg(serverBrowser.total); color: Theme.muted; font.pixelSize: 11 }
        Label { text: serverBrowser.updated ? qsTr("· Updated %1 · IW4x x86").arg(serverBrowser.updated) : qsTr("· IW4x x86"); color: Theme.muted; font.pixelSize: 11 }
        Item { Layout.fillWidth: true }
        Label { id: notice; color: Theme.accent; font.pixelSize: 11; textFormat: Text.PlainText }
    }
    Timer { id: noticeTimer; interval: 4000; onTriggered: notice.text = "" }
    Connections {
        target: serverBrowser
        function onChanged() {
            const index = page.selectedMode ? modes.model.indexOf(page.selectedMode) : 0
            modes.currentIndex = Math.max(0, index)
            if (index < 0) { page.selectedMode = ""; page.applyFilters() }
        }
    }
    Dialog {
        id: friendDialog; parent: Overlay.overlay; anchors.centerIn: parent
        title: qsTr("Join a friend's server"); modal: true; width: Math.min(460, parent.width - 40)
        onOpened: { friendError.text = ""; friendAddress.forceActiveFocus() }
        contentItem: ColumnLayout {
            spacing: 12
            Label { text: qsTr("Ask your friend to copy their server address from the server browser and send it to you."); color: Theme.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Input { id: friendAddress; Layout.fillWidth: true; placeholderText: qsTr("Server address or iw4x:// link"); Accessible.name: qsTr("Friend's server address") }
            Label { id: friendError; color: "#e4b785"; visible: text.length > 0; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            RowLayout {
                Item { Layout.fillWidth: true }
                ActionButton { text: qsTr("Cancel"); onClicked: friendDialog.close() }
                ActionButton { text: qsTr("Join"); primary: true; enabled: !launcher.busy; onClicked: { if (serverBrowser.joinFriend(friendAddress.text)) friendDialog.close(); else friendError.text = qsTr("Enter a valid host:port address, for example example.com:28960.") } }
            }
        }
    }
}

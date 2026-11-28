// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import "../theme"
import "../components"

ApplicationWindow {
    id: window
    objectName: "camoConfigurationWindow"
    width: 1160; height: 840
    minimumWidth: 900; minimumHeight: 650
    title: qsTr("Configure camos — %1").arg(camoConfigurator.title)
    color: Theme.background
    font.family: Theme.fontFamily
    visible: camoConfigurator.opened
    onClosing: camoConfigurator.close()
    onVisibleChanged: if (visible) { selectedSlot = 0; search = ""; group = "All sets" }
    property int selectedSlot: 0
    property string search: ""
    property string group: "All sets"
    readonly property var slots: [qsTr("Desert"), qsTr("Woodland"), qsTr("Digital"), qsTr("Urban"), qsTr("Blue Tiger"), qsTr("Red Tiger"), qsTr("Arctic"), qsTr("Fall")]
    property var groups: ["All sets"].concat(camoConfigurator.camos.map(c => c.group).filter((g, i, all) => all.indexOf(g) === i))
    property var filtered: camoConfigurator.camos.filter(c => (group === "All sets" || c.group === group) && c.name.toLowerCase().includes(search.toLowerCase()))
    property var original: camoConfigurator.originals[selectedSlot] || {name: slots[selectedSlot], thumbnailUrl: ""}
    property var replacement: camo(camoConfigurator.selections[selectedSlot])
    function camo(id) {
        for (let entry of camoConfigurator.camos) if (entry.id === id) return entry
        return {name: "", thumbnailUrl: ""}
    }
    function appliedName(index) {
        const id = camoConfigurator.appliedSelections[index]
        return camo(id).name || qsTr("Original %1").arg(slots[index])
    }
    WeaponWindow {
        preview: camoConfigurator.weaponPreview
        camoName: window.replacement.name
    }
    Connections {
        target: camoConfigurator
        function onChanged() {
            if (camoConfigurator.weaponPreview.opened && camoConfigurator.opened)
                camoConfigurator.previewWeapon(window.selectedSlot)
        }
    }
    onSelectedSlotChanged: if (camoConfigurator.weaponPreview.opened) camoConfigurator.previewWeapon(selectedSlot)
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 12
        Label { text: qsTr("Choose your eight favourites"); color: Theme.text; font.pixelSize: 25; font.weight: Font.DemiBold; Layout.fillWidth: true }
        Label { text: qsTr("Start with a complete set or mix individual camos. Changes stay in this window until you press Apply."); color: Theme.muted; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true; spacing: 12
            Label { text: qsTr("Preset"); color: Theme.text; font.pixelSize: 12 }
            SelectInput {
                objectName: "camoPresetSelector"
                Layout.preferredWidth: 250
                model: camoConfigurator.presets.map(p => p.name)
                currentIndex: camoConfigurator.presets.findIndex(p => p.id === camoConfigurator.selectedPreset)
                displayText: camoConfigurator.selectedPreset || qsTr("Custom mix — choose a preset")
                enabled: !launcher.busy
                onActivated: index => {
                    camoConfigurator.choosePreset(camoConfigurator.presets[index].id)
                    window.group = camoConfigurator.presets[index].name
                }
                Accessible.name: qsTr("Choose a preset for all eight slots")
            }
            Label { text: qsTr("Then customise any slot below"); color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
            Label { text: camoConfigurator.dirty ? qsTr("Unapplied changes") : qsTr("Matches applied choices"); color: camoConfigurator.dirty ? Theme.accent : Theme.muted; font.pixelSize: 11 }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 16
            ColumnLayout {
                Layout.preferredWidth: 245; Layout.maximumWidth: 245; Layout.minimumWidth: 215; Layout.fillHeight: true; spacing: 8
                Label { text: qsTr("1. Choose a game slot"); color: Theme.text; font.pixelSize: 14 }
                ListView {
                    id: slotList
                    Layout.fillWidth: true; Layout.fillHeight: true
                    model: window.slots; spacing: 6; clip: true
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property string modelData
                        required property int index
                        width: slotList.width - 8; height: 51; radius: 6
                        color: window.selectedSlot === index ? "#243219" : Theme.surface
                        border.color: window.selectedSlot === index ? Theme.accent : Theme.border
                        Column {
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                            spacing: 4
                            Label { text: modelData; color: window.selectedSlot === index ? Theme.accent : Theme.text; font.pixelSize: 12 }
                            Label { text: window.camo(camoConfigurator.selections[index]).name; width: parent.width; elide: Text.ElideRight; color: Theme.muted; font.pixelSize: 10; textFormat: Text.PlainText }
                        }
                        Button {
                            anchors.fill: parent
                            background: Item {}
                            contentItem: Item {}
                            onClicked: window.selectedSlot = index
                            Accessible.name: modelData + ": " + window.camo(camoConfigurator.selections[index]).name
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("%1: original → replacement").arg(window.slots[window.selectedSlot]); color: Theme.text; font.pixelSize: 14; Layout.fillWidth: true }
                    ActionButton {
                        text: qsTr("Preview")
                        implicitHeight: 32; font.pixelSize: 12
                        enabled: hero3dAvailable
                        onClicked: camoConfigurator.previewWeapon(window.selectedSlot)
                        ToolTip.visible: hovered && !enabled
                        ToolTip.text: qsTr("Weapon preview requires the 3D renderer")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    objectName: "camoComparison"
                    Layout.fillHeight: false
                    Layout.preferredHeight: window.height < 740 ? 120 : 160
                    Layout.maximumHeight: window.height < 740 ? 120 : 160
                    Layout.minimumHeight: 110
                    spacing: 10
                    Card {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 200
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 5
                            Label { text: qsTr("Original game camo"); color: Theme.muted; font.pixelSize: 11 }
                            Item {
                                Layout.fillWidth: true; Layout.fillHeight: true
                                Image { anchors.fill: parent; source: window.original.thumbnailUrl; fillMode: Image.PreserveAspectFit }
                                Label { anchors.centerIn: parent; width: parent.width; visible: !window.original.thumbnailUrl; text: qsTr("Original preview unavailable"); color: Theme.muted; font.pixelSize: 11; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
                            }
                            Label { text: window.original.name; color: Theme.text; font.pixelSize: 11 }
                        }
                    }
                    Label { text: "→"; color: Theme.accent; font.pixelSize: 22 }
                    Card {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 200
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 10; spacing: 5
                            Label { text: qsTr("After applying"); color: Theme.accent; font.pixelSize: 11 }
                            Image { source: window.replacement.thumbnailUrl; Layout.fillWidth: true; Layout.fillHeight: true; fillMode: Image.PreserveAspectFit }
                            Label { text: window.replacement.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                        }
                    }
                }
                Label { text: qsTr("Currently applied: %1").arg(window.appliedName(window.selectedSlot)); textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: 11; Layout.fillWidth: true; elide: Text.ElideRight }
                RowLayout {
                    Layout.fillWidth: true
                    Input { Layout.fillWidth: true; placeholderText: qsTr("Search %1 camos").arg(camoConfigurator.camos.length); text: window.search; onTextChanged: window.search = text; Accessible.name: qsTr("Search individual camos") }
                    SelectInput { Layout.preferredWidth: 155; model: window.groups; currentIndex: window.groups.indexOf(window.group); onActivated: index => window.group = window.groups[index]; Accessible.name: qsTr("Filter camo set") }
                }
                GridView {
                    id: grid
                    objectName: "camoChoiceGrid"
                    Layout.minimumHeight: 112
                    Layout.fillWidth: true; Layout.fillHeight: true
                    clip: true; cellWidth: width / 3; cellHeight: 112
                    model: window.filtered
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property var modelData
                        width: grid.cellWidth - 8; height: grid.cellHeight - 8; radius: 6
                        color: Theme.surface
                        border.color: camoConfigurator.selections[window.selectedSlot] === modelData.id ? Theme.accent : Theme.border
                        ColumnLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 5
                            Image { source: modelData.thumbnailUrl; Layout.fillWidth: true; Layout.fillHeight: true; fillMode: Image.PreserveAspectFit }
                            Label { text: modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: 10; Layout.fillWidth: true; elide: Text.ElideRight }
                        }
                        Button {
                            anchors.fill: parent
                            background: Item {}
                            contentItem: Item {}
                            onClicked: camoConfigurator.choose(window.selectedSlot, modelData.id)
                            Accessible.name: qsTr("Assign %1 to %2").arg(modelData.name).arg(window.slots[window.selectedSlot])
                        }
                    }
                }
            }
        }
        Label { text: camoConfigurator.message; textFormat: Text.PlainText; color: camoConfigurator.failed ? "#ef9292" : Theme.accent; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        Label { text: qsTr("Close IW4x before applying, then start it again. Original previews are read from your game files when available."); color: Theme.muted; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true; spacing: 10
            ActionButton { text: qsTr("Pack defaults"); enabled: !launcher.busy; onClicked: camoConfigurator.useDefaults() }
            ActionButton { text: qsTr("Restore originals"); enabled: !launcher.busy; onClicked: camoConfigurator.restore() }
            Item { Layout.fillWidth: true }
            ActionButton { text: qsTr("Close"); onClicked: camoConfigurator.close() }
            ActionButton { text: qsTr("Apply camos"); primary: true; enabled: !launcher.busy && camoConfigurator.dirty; onClicked: camoConfigurator.apply() }
        }
    }
}

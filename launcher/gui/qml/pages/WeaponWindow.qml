// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick3D
import "../theme"
import "../components"

ApplicationWindow {
    id: window
    objectName: "camoWeaponWindow"
    required property var preview
    property string camoName: ""
    width: 1000; height: 700
    minimumWidth: 700; minimumHeight: 500
    title: qsTr("UMP45 camo preview")
    color: Theme.background
    visible: preview.opened
    onClosing: preview.close()
    property real brightness: 1.8
    property real yaw: 20
    property real pitch: -12
    property real distance: 130
    function resetView() { yaw = 20; pitch = -12; distance = 130 }
    onVisibleChanged: if (visible) resetView()
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 20; spacing: 12
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                Label { text: qsTr("MW2 UMP45"); color: Theme.text; font.pixelSize: 24; font.bold: true }
                Label { text: window.camoName; color: Theme.accent; font.pixelSize: 13; textFormat: Text.PlainText }
            }
            Label { text: qsTr("Brightness"); color: Theme.muted; font.pixelSize: 12 }
            Slider {
                objectName: "camoPreviewBrightness"
                Layout.preferredWidth: 140
                from: 0.6; to: 3; value: window.brightness
                onMoved: window.brightness = value
                Accessible.name: qsTr("Preview lighting brightness")
            }
            ActionButton { text: qsTr("Reset view"); enabled: preview.ready; onClicked: window.resetView() }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.fillHeight: true
            color: "#151b24"; radius: 8; border.color: Theme.border
            Loader {
                anchors.fill: parent
                active: preview.ready && hero3dAvailable
                sourceComponent: Component {
                    View3D {
                        objectName: "camoWeaponView"
                        environment: SceneEnvironment {
                            backgroundMode: SceneEnvironment.Color
                            clearColor: "#151b24"
                            antialiasingMode: SceneEnvironment.MSAA
                            antialiasingQuality: SceneEnvironment.High
                        }
                        PerspectiveCamera { fieldOfView: 35; z: window.distance; clipNear: 1; clipFar: 1000 }
                        DirectionalLight { eulerRotation: Qt.vector3d(-35, -30, 0); brightness: 1.8 * window.brightness; ambientColor: "#b8b8b8" }
                        DirectionalLight { eulerRotation: Qt.vector3d(15, 140, 0); brightness: 1.0 * window.brightness }
                        DirectionalLight { eulerRotation: Qt.vector3d(0, 0, 0); brightness: 0.6 * window.brightness }
                        Node {
                            eulerRotation: Qt.vector3d(window.pitch, window.yaw, 0)
                            Model {
                                geometry: preview.geometry
                                materials: PrincipledMaterial {
                                    baseColorMap: Texture { textureData: preview.textureData; generateMipmaps: true; mipFilter: Texture.Linear }
                                    roughness: 0.65
                                    metalness: 0.05
                                    cullMode: Material.NoCulling
                                }
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                anchors.centerIn: parent; width: parent.width - 60
                visible: !preview.ready
                Label { text: preview.message; color: Theme.muted; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true }
            }
            MouseArea {
                anchors.fill: parent; enabled: preview.ready
                property real lastX: 0
                property real lastY: 0
                onPressed: mouse => {lastX = mouse.x; lastY = mouse.y}
                onPositionChanged: mouse => {
                    if (pressed) {
                        window.yaw += (mouse.x - lastX) * 0.5
                        window.pitch = Math.max(-85, Math.min(85, window.pitch + (mouse.y - lastY) * 0.5))
                        lastX = mouse.x; lastY = mouse.y
                    }
                }
                onWheel: wheel => window.distance = Math.max(65, Math.min(300, window.distance - wheel.angleDelta.y / 15))
                onDoubleClicked: window.resetView()
            }
        }
        Label { text: preview.ready ? preview.message : qsTr("The weapon preview is included with the launcher."); color: Theme.muted; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        RowLayout {
            Label { text: qsTr("Drag to rotate | Scroll to zoom | Double-click to reset"); color: Theme.muted; font.pixelSize: 12; Layout.fillWidth: true }
            ActionButton { text: qsTr("Close"); onClicked: preview.close() }
        }
    }
}

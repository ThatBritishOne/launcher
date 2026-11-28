// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick3D
View3D {
    id: view
    property bool moving: false
    property real seconds: 45
    readonly property var shot: heroMap.shot
    readonly property var grade: shot.grade || ({})
    function vector(a) { return a ? Qt.vector3d(a[0], a[1], a[2]) : Qt.vector3d(0, 0, 0) }
    readonly property real phase: seconds / (shot.period || 220) * Math.PI * 2
    readonly property real angle: ((shot.heading || 0) + (shot.arc ? shot.arc[0] + (shot.arc[1] - shot.arc[0]) * (0.5 - 0.5 * Math.cos(phase)) : 0)) * Math.PI / 180
    readonly property real distance: (shot.radius || 130) - (shot.wobble || 0) * Math.sin(phase * 2)
    readonly property vector3d sunlight: vector(shot.sun ? shot.sun.dir : null)
    readonly property vector3d sunColor: shot.sun && grade.sunTint ? Qt.vector3d(shot.sun.color[0] * grade.sunTint[0], shot.sun.color[1] * grade.sunTint[1], shot.sun.color[2] * grade.sunTint[2]) : Qt.vector3d(1, 1, 1)
    camera: camera
    explicitTextureWidth: Math.min(2560, Math.ceil(width * Math.min(Screen.devicePixelRatio, 1.5)))
    explicitTextureHeight: Math.ceil(explicitTextureWidth * height / Math.max(1, width))
    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.Color
        clearColor: "#51555a"
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.Medium
        tonemapMode: SceneEnvironment.TonemapModeNone
    }
    Node { id: target; position: view.vector(view.shot.target) }
    PerspectiveCamera {
        id: camera
        position: Qt.vector3d(target.x + view.distance * Math.sin(view.angle), (view.shot.height || 0) + (view.shot.bob || 0) * Math.sin(view.phase + 1.3), target.z + view.distance * Math.cos(view.angle))
        lookAtNode: target
        clipNear: 0.5; clipFar: 20000
        fieldOfView: 38
    }
    Repeater3D {
        model: heroMap.surfaces
        delegate: Model {
            required property var modelData
            geometry: modelData.geometry
            castsShadows: false; receivesShadows: false
            materials: MapMaterial { surface: modelData; grade: view.grade; sunDirection: view.sunlight; sunColor: view.sunColor }
        }
    }
    Model {
        source: "#Sphere"
        position: camera.position
        scale: Qt.vector3d(120, 120, 120)
        castsShadows: false; receivesShadows: false
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unshaded
            cullMode: CustomMaterial.FrontFaceCulling
            depthDrawMode: CustomMaterial.NeverDepthDraw
            property TextureInput panorama: TextureInput { texture: Texture { source: heroMap.assetBase + "/tex/sky.png"; tilingModeHorizontal: Texture.Repeat } }
            property real exposure: view.grade.exposure || 1
            property real skyExposure: view.grade.skyExposure || 1
            property real skyFog: view.grade.skyFog || 0
            property vector3d fogColor: view.vector(view.grade.fogColor)
            property vector3d fogSunColor: view.vector(view.grade.fogSunColor)
            property vector3d sunDirection: view.sunlight
            property real skyYaw: view.grade.skyYaw || 0
            vertexShader: "qrc:/qml/shaders/sky.vert"
            fragmentShader: "qrc:/qml/shaders/sky.frag"
        }
    }
    objectName: "mapBackdrop"
    Timer { interval: 33; repeat: true; running: view.moving; onTriggered: view.seconds = (view.seconds + 0.033) % 220 }
    Connections { target: heroMap; function onMapChanged() { view.seconds = 45; heroMap.load() } }
    Component.onCompleted: heroMap.load()
}

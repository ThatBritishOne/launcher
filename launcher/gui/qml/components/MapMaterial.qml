// Copyright (c) the IW4x authors (see the AUTHORS file).
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick3D
CustomMaterial {
    id: material
    required property var surface
    required property var grade
    property vector3d sunDirection
    property vector3d sunColor
    property real lmScale: grade.lmScale || 0.6
    property real sunScale: grade.sunScale === undefined ? 3.4 : grade.sunScale
    property real exposure: grade.exposure || 1.3
    property real fogDensity: grade.fogDensity || 0
    property real fogHeight: grade.fogHeight || 0
    property real modelLight: grade.modelLight === undefined ? 1 : grade.modelLight
    property vector3d ambient: grade.ambient ? Qt.vector3d(...grade.ambient) : Qt.vector3d(0.25, 0.28, 0.34)
    property vector3d fogColor: grade.fogColor ? Qt.vector3d(...grade.fogColor) : Qt.vector3d(0.11, 0.13, 0.17)
    property vector3d fogSunColor: grade.fogSunColor ? Qt.vector3d(...grade.fogSunColor) : Qt.vector3d(0.85, 0.6, 0.35)
    property int kind: surface.kind
    property bool hasTexture: surface.texture !== ""
    property bool lightmapped: surface.lightmap >= 0
    property vector3d tint: surface.tint
    property TextureInput colorTexture: TextureInput {
        enabled: material.hasTexture
        texture: Texture { source: material.surface.texture; generateMipmaps: true; mipFilter: Texture.Linear; tilingModeHorizontal: Texture.Repeat; tilingModeVertical: Texture.Repeat }
    }
    property TextureInput bakedTexture: TextureInput {
        enabled: material.lightmapped
        texture: Texture { source: material.lightmapped ? heroMap.assetBase + "/tex/lm" + Math.max(0, material.surface.lightmap) + ".png" : "" }
    }
    property TextureInput sunTexture: TextureInput {
        enabled: material.lightmapped
        texture: Texture { source: material.lightmapped ? heroMap.assetBase + "/tex/lm" + Math.max(0, material.surface.lightmap) + "p.png" : "" }
    }
    shadingMode: CustomMaterial.Unshaded
    cullMode: CustomMaterial.NoCulling
    depthDrawMode: kind === 3 || kind === 4 || kind === 5 || kind === 6 ? CustomMaterial.NeverDepthDraw : CustomMaterial.OpaqueOnlyDepthDraw
    sourceBlend: kind === 3 ? CustomMaterial.Zero : kind === 4 ? CustomMaterial.One : kind === 5 || kind === 6 ? CustomMaterial.SrcAlpha : CustomMaterial.NoBlend
    destinationBlend: kind === 3 ? CustomMaterial.SrcColor : kind === 4 ? CustomMaterial.One : kind === 5 || kind === 6 ? CustomMaterial.OneMinusSrcAlpha : CustomMaterial.NoBlend
    vertexShader: "qrc:/qml/shaders/map.vert"
    fragmentShader: "qrc:/qml/shaders/map.frag"
}

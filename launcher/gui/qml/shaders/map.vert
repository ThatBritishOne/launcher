// Adapted from iw4x/website www/hero/scene.js. GPL-3.0-or-later.
VARYING vec2 texcoord;
VARYING vec2 lightcoord;
VARYING vec3 worldNormal;
VARYING vec3 worldPosition;
void MAIN() {
    // Qt's image rows use GL orientation; the bundle has D3D/top-left UVs.
    texcoord = vec2(UV0.x, 1.0 - UV0.y);
    lightcoord = vec2(UV1.x, 1.0 - UV1.y);
    worldNormal = NORMAL;
    worldPosition = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}

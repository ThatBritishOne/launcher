// GPL-3.0-or-later. Panorama orientation follows iw4x/website's hero renderer.
VARYING vec3 direction;
void MAIN() {
    direction = VERTEX;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}

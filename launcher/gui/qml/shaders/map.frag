// Adapted from iw4x/website www/hero/scene.js. GPL-3.0-or-later.
VARYING vec2 texcoord;
VARYING vec2 lightcoord;
VARYING vec3 worldNormal;
VARYING vec3 worldPosition;
vec3 displayColor(vec3 x) {
    x *= exposure;
    x = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    return pow(x, vec3(1.0 / 2.2));
}
void MAIN() {
    vec4 c = hasTexture ? texture(colorTexture, texcoord) : vec4(1.0);
    if (kind == 1 && c.a < 0.5) discard;
    vec3 sunDir = normalize(sunDirection);
    vec3 n = normalize(worldNormal);
    if (!gl_FrontFacing) n = -n;
    float ndl = max(dot(n, sunDir), 0.0);
    vec3 light;
    if (lightmapped)
        light = texture(bakedTexture, lightcoord).rgb * (2.0 * lmScale) + sunColor * texture(sunTexture, lightcoord).r * ndl * sunScale;
    else if (kind == 2 || kind == 4 || kind == 7)
        light = vec3(1.0);
    else
        light = (ambient * (0.75 + 0.25 * n.y) + sunColor * ndl * sunScale * 0.6) * modelLight;
    vec3 color = pow(c.rgb, vec3(2.2)) * tint * light;
    if (kind == 3) color = pow(c.rgb, vec3(2.2));
    vec3 ray = worldPosition - CAMERA_POSITION;
    float distance = max(length(ray), 0.001);
    float heightFade = exp(-max(worldPosition.y - fogHeight, 0.0) * 0.004);
    float fog = 1.0 - exp(-distance * fogDensity * mix(0.35, 1.0, heightFade));
    vec3 haze = mix(fogColor, fogSunColor, pow(max(dot(ray / distance, sunDir), 0.0), 6.0));
    if (kind == 3) color = mix(color, vec3(1.0), fog);
    else if (kind == 4) color *= c.a * (1.0 - fog);
    else color = mix(color, haze, fog);
    FRAGCOLOR = vec4(displayColor(color), kind == 5 || kind == 6 ? c.a : 1.0);
}

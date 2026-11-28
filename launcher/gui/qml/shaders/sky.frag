// GPL-3.0-or-later. Panorama orientation follows iw4x/website's hero renderer.
VARYING vec3 direction;
void MAIN() {
    vec3 d = normalize(direction);
    vec2 uv = vec2((atan(-d.z, d.x) + skyYaw) / 6.2831853 + 0.5, 0.5 + asin(clamp(d.y, -1.0, 1.0)) / 3.1415927);
    vec3 color = pow(texture(panorama, uv).rgb, vec3(2.2)) * skyExposure;
    vec3 haze = mix(fogColor, fogSunColor, pow(max(dot(d, normalize(sunDirection)), 0.0), 6.0));
    color = mix(color, haze, skyFog * (1.0 - smoothstep(-0.02, 0.2, d.y)));
    color *= exposure;
    color = clamp((color * (2.51 * color + 0.03)) / (color * (2.43 * color + 0.59) + 0.14), 0.0, 1.0);
    FRAGCOLOR = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}

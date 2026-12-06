#ifndef LUMA_WATER_SURFACE_COMMON_GLSL
#define LUMA_WATER_SURFACE_COMMON_GLSL
// Shared by the Waterscape water surfaces (ocean/Ocean.frag,
// waterscape/ShallowWater.frag): noise for foam and ripples, the bubble-wall
// foam lace and the sky seen in a reflected direction. Include after
// lighting_common.glsl (SkyInDirection reads the frame's lighting set).

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
               mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
// Cellular noise: 1 on the walls between cells, 0 in their centres (the
// lace of bubble walls that foam is made of).
float bubbleWalls(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    float f1 = 8.0, f2 = 8.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) {
            vec2 o = vec2(x, y);
            vec2 d = o + hash22(i + o) - f;
            float dd = dot(d, d);
            if (dd < f1) { f2 = f1; f1 = dd; } else if (dd < f2) { f2 = dd; }
        }
    return 1.0 - smoothstep(0.0, 0.35, sqrt(f2) - sqrt(f1));
}

// Sky seen in a reflected direction: the same atmosphere as the background
// (sky_atmosphere.glsl) without the sun disk (the GGX lobe adds the sun).
vec3 SkyInDirection(vec3 dir) {
    AtmosphereParams p = lighting.atmo;
    p.sunDisk.y = 0.0;
    dir.y = max(dir.y, 0.0);  // reflections below the horizon see the horizon
    vec3 camPos = lighting.camPos.xyz;
    return RenderSkyRadiance(camPos + normalize(dir + vec3(0.0, 0.002, 0.0)) * 1000.0, camPos, p);
}

#endif

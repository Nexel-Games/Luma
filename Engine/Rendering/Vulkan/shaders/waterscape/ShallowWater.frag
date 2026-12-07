#version 450
#extension GL_GOOGLE_include_directive : require
#include "ShallowWaterDraw.glsl"
#include "waterscape/WaterscapeOptics.glsl"
// Scene lighting from the frame's lighting set (set 1), as the ocean.
#include "sky_atmosphere.glsl"
#define LUMA_LIGHTING_SET 1
#define LUMA_LIGHTING_BINDING 4
#include "lighting_common.glsl"
#include "waterscape/WaterSurfaceCommon.glsl"

// Running water (Waterscape shallow-water regions) shaded like the ocean:
//  - the simulated surface (waves, slopes, drops) from the mesh normal, plus
//    small ripples that are carried by the simulated current (two-phase flow
//    map) and grow rougher where the water runs fast;
//  - see-through water: the opaque scene below is refracted and absorbed
//    (Beer-Lambert) over the water it is seen through, shallow -> deep colour;
//  - Fresnel sky reflection and GGX sun glints;
//  - foam: the simulation's white water (rapids, hydraulic jumps, the faces
//    of obstacles, inflows) carried with the flow, plus contact foam where the
//    water meets the banks and objects, drawn with the ocean's bubble lace.

layout(set = 0, binding = 3) uniform sampler2D uSceneColor;  // lit opaque scene
layout(set = 0, binding = 4) uniform sampler2D uSceneDepth;  // its depth (0..1)

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vVelocity;
layout(location = 3) in float vFoam;
layout(location = 4) in float vDepth;
layout(location = 0) out vec4 outColor;

vec3 WorldFromDepth(vec2 uv, float depth) {
    vec4 p = sw.invViewProj * vec4(uv * 2.0 - 1.0, depth, 1.0);
    return p.xyz / p.w;
}

// Slope of a small multi-octave ripple height field at p (metres).
vec2 RippleSlope(vec2 p, float t) {
    vec2 slope = vec2(0.0);
    float freq = 1.4, amp = 0.05;
    for (int o = 0; o < 3; ++o) {
        vec2 q = p * freq + vec2(t * 0.11 * float(o + 1), -t * 0.07);
        const float e = 0.12;
        float c = valueNoise(q);
        slope += vec2(valueNoise(q + vec2(e, 0.0)) - c, valueNoise(q + vec2(0.0, e)) - c) / e * amp * freq;
        freq *= 2.3;
        amp *= 0.45;
    }
    return slope;
}

void main() {
    float time = sw.camPos.w;
    vec3 camPos = lighting.camPos.xyz;
    vec3 toCam = camPos - vWorldPos;
    float dist = length(toCam);
    vec3 V = toCam / dist;

    // Ripples carried by the current: two phases of a flow map, each sliding
    // with the flow and fading out as the other takes over.
    vec2 flow = vVelocity;
    float speed = length(flow);
    const float kCycle = 1.6;
    float ph0 = fract(time / kCycle), ph1 = fract(time / kCycle + 0.5);
    float w0 = 1.0 - abs(2.0 * ph0 - 1.0);
    vec2 p0 = vWorldPos.xz - flow * ph0 * kCycle;
    vec2 p1 = vWorldPos.xz - flow * ph1 * kCycle + vec2(17.3, 9.1);
    vec2 ripple = RippleSlope(p0, time) * w0 + RippleSlope(p1, time) * (1.0 - w0);
    // Fast water is broken and rough; still water keeps a light wind texture.
    float turbulence = 0.35 + 1.4 * smoothstep(0.2, 2.5, speed);
    ripple *= turbulence * (1.0 - smoothstep(30.0, 120.0, dist));

    vec3 N = normalize(normalize(vNormal) + vec3(-ripple.x, 0.0, -ripple.y));
    if (dot(N, V) < 0.02) N = normalize(N + V * (0.02 - dot(N, V)));
    vec3 L = normalize(lighting.sunDir.xyz);
    vec3 sun = lighting.sunColor.rgb * lighting.sunColor.w;
    float shadow = sunShadow(vWorldPos, N, L);
    vec3 ambient = lighting.skyLight.x > 0.5 ? SkyLightIrradiance(vec3(0.0, 1.0, 0.0)) / PI
                                             : SkyIrradiance(vec3(0.0, 1.0, 0.0));
    ambient *= max(lighting.skyHorizon.w, 0.0);

    // ---- What is under the surface: refraction + water thickness ----
    vec2 screenSize = vec2(textureSize(uSceneColor, 0));
    vec2 screenUV = gl_FragCoord.xy / screenSize;
    float ownDepth = gl_FragCoord.z;
    float sceneDepth = texelFetch(uSceneDepth, ivec2(gl_FragCoord.xy), 0).r;
    float thickness = max(vDepth, 0.0) * 4.0;  // fallback: nothing visible below
    float depthBelow = max(vDepth, 0.0);
    if (sceneDepth < 0.99999) {
        vec3 B = WorldFromDepth(screenUV, sceneDepth);
        thickness = distance(vWorldPos, B);
        depthBelow = max(vWorldPos.y - B.y, 0.0);
    }
    vec2 refractUV = screenUV + N.xz * sw.misc.w * 1.5 * clamp(thickness * 0.5, 0.0, 1.0);
    refractUV = clamp(refractUV, vec2(0.001), vec2(0.999));
    float refractDepth = texture(uSceneDepth, refractUV).r;
    if (refractDepth <= ownDepth) {
        refractUV = screenUV;
    } else if (refractDepth < 0.99999) {
        vec3 B = WorldFromDepth(refractUV, refractDepth);
        thickness = distance(vWorldPos, B);
        depthBelow = max(vWorldPos.y - B.y, 0.0);
    }
    vec3 background = texture(uSceneColor, refractUV).rgb;

    float depthMix = 1.0 - exp(-thickness / max(sw.misc.x, 0.05));
    vec3 transmission = WaterBeerLambertTransmission(sw.absorptionIOR.rgb, thickness);
    float NdotL = max(dot(N, L), 0.0);
    vec3 bodyLight = ambient + sun * shadow * max(L.y, 0.0) * 0.35;
    vec3 waterColor = mix(sw.shallowColor.rgb, sw.deepColor.rgb, depthMix) * bodyLight;
    float inscatter = mix(sw.shallowColor.a, sw.deepColor.a, depthMix);
    vec3 refracted = mix(background * transmission, waterColor, inscatter);
    // Light through the thin sheet of fast, broken water.
    refracted += sw.shallowColor.rgb * sun * shadow * 0.12 * pow(max(dot(N, V), 0.0), 2.0);

    // ---- Surface reflection ----
    float roughness = clamp(sw.scatteringRoughness.a + 0.03 + 0.05 * smoothstep(0.5, 3.0, speed) + dist * 0.0002,
                            0.03, 0.45);
    float NdotV = max(dot(N, V), 0.0);
    float F = WaterSchlickFresnel(N, V, sw.absorptionIOR.a);
    vec3 R = reflect(-V, N);
    vec3 reflection = SkyInDirection(R) * sw.origin.w;
    vec3 H = normalize(L + V);
    float D = DistributionGGX(max(dot(N, H), 0.0), roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    float Fs = 0.02 + 0.98 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    vec3 specular = sun * shadow * (D * G * Fs / max(4.0 * NdotV * NdotL, 1e-4)) * NdotL;
    vec3 color = mix(refracted, reflection, F) + specular;
    // The thin film at the water's edge fades into what is under it, so the
    // shoreline is soft instead of following the simulation cells.
    float film = smoothstep(0.0, 0.035, vDepth);

    // ---- Foam ----
    float contactWidth = max(sw.contact.x, 0.01) * (1.0 + 0.6 * smoothstep(0.3, 2.0, speed));
    // (Not on thin sheets running over the ground: those stay clear.)
    float contactFoam = sw.contact.y * (1.0 + 0.25 * speed) * (1.0 - smoothstep(0.0, contactWidth, depthBelow)) *
                        smoothstep(0.03, 0.25, vDepth);
    float density = (vFoam * sw.origin.z + contactFoam) * film;
    // The lace slides with the current like the ripples.
    float lace0 = max(bubbleWalls(p0 * 2.6), bubbleWalls(p0 * 7.5 + 3.7) * 0.7);
    float lace1 = max(bubbleWalls(p1 * 2.6), bubbleWalls(p1 * 7.5 + 3.7) * 0.7);
    float walls = lace0 * w0 + lace1 * (1.0 - w0);
    float patches = smoothstep(0.55, 1.3, density * (0.6 + 0.8 * valueNoise(p0 * 0.7)));
    float web = walls * smoothstep(0.2, 0.9, density);
    float cover = clamp(max(patches * 0.9, web * 0.85), 0.0, 1.0);
    cover = mix(cover, clamp(density * 0.5, 0.0, 1.0), smoothstep(40.0, 200.0, dist));
    vec3 foamLight = ambient * 1.6 + sun * shadow * (max(dot(N, L), 0.0) * 0.6 + 0.4) * 1.3 / PI;
    color = mix(color, sw.foam.rgb * foamLight, cover);
    color = mix(background, color, film);

    outColor = vec4(color, 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require
#include "OceanCommon.glsl"
#include "waterscape/WaterscapeOptics.glsl"
// Scene lighting from the frame's lighting set (set 1): sun + cascaded
// shadows, sky light, atmosphere parameters for the sky reflection.
#include "sky_atmosphere.glsl"
#define LUMA_LIGHTING_SET 1
#define LUMA_LIGHTING_BINDING 4
#include "lighting_common.glsl"
#include "waterscape/WaterSurfaceCommon.glsl"

// Open-ocean shading with the water material (the particle fluid's optics):
//  - per-pixel normals from the four cascades' slope derivatives
//    (Jacobian-corrected for the horizontal displacement), plus ring ripples
//    spreading from floating bodies;
//  - see-through water: the opaque scene under the surface is refracted and
//    attenuated by Beer-Lambert absorption over the water it is seen through;
//    colour builds up from the shallow to the deep colour with that distance
//    (open water with nothing below reaches the deep colour);
//  - Fresnel reflection of the sky, GGX sun glitter, crest subsurface glow;
//  - foam: whitecaps where crests fold (persistent, from the assembly pass),
//    contact foam where the surface meets objects and shores, foam rings and
//    wakes around floating bodies, drawn with a lacy bubble pattern.

layout(set = 0, binding = 0) uniform sampler2DArray uDisplacement;
layout(set = 0, binding = 1) uniform sampler2DArray uDerivatives;
layout(set = 0, binding = 3) uniform sampler2D uSceneColor;  // lit opaque scene
layout(set = 0, binding = 4) uniform sampler2D uSceneDepth;  // its depth (0..1)

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec2 vSurfaceXZ;
layout(location = 2) in float vHeight;
layout(location = 0) out vec4 outColor;

vec3 WorldFromDepth(vec2 uv, float depth) {
    vec4 p = ocean.invViewProj * vec4(uv * 2.0 - 1.0, depth, 1.0);
    return p.xyz / p.w;
}

void main() {
    vec4 derivs = vec4(0.0);
    float foam = 0.0;
    for (int c = 0; c < kOceanCascades; ++c) {
        vec3 uv = vec3(vSurfaceXZ / ocean.lengths[c], float(c));
        derivs += texture(uDerivatives, uv);
        // Whitecaps from the wave scales that break visibly (not the ripples).
        foam += texture(uDisplacement, uv).w * (c == 3 ? 0.0 : c == 2 ? 0.6 : 1.0);
    }
    vec2 slope = vec2(derivs.x / (1.0 + derivs.z), derivs.y / (1.0 + derivs.w)) * ocean.shading.z;

    vec3 camPos = lighting.camPos.xyz;
    vec3 toCam = camPos - vWorldPos;
    float dist = length(toCam);
    vec3 V = toCam / dist;
    float time = ocean.camPos.w;

    // Objects on the water (floating bodies, Water Interaction objects):
    // capillary-gravity ring ripples, waterline foam where the hull cuts the
    // surface, and a Kelvin-wedge foam wake behind moving ones. Impacts: an
    // expanding ring wave packet and a foam burst where an object dropped in.
    float bodyFoam = 0.0;
    float nearStir = 0.0;
    int interactors = int(ocean.contact.z + 0.5);
    for (int i = 0; i < interactors; ++i) {
        vec4 pr = ocean.interactors[3 * i];
        vec4 vi = ocean.interactors[3 * i + 1];
        vec4 tune = ocean.interactors[3 * i + 2];
        vec2 d = vWorldPos.xz - pr.xz;
        float R = max(pr.w, 0.05);
        float r = length(d);
        vec2 dir = d / max(r, 1e-3);
        if (tune.w >= 0.0) {
            // Impact: the packet travels at the group velocity of its
            // ~1-2 m waves (cg = c/2) and spreads and fades as it goes.
            float age = tune.w;
            float strength = vi.x;
            float lambdaI = clamp(0.6 * R + 0.5, 0.5, 2.5);
            float kI = 6.2831853 / lambdaI;
            float omegaI = sqrt(9.81 * kI + 7.4e-5 * kI * kI * kI);
            float front = R + 0.5 * omegaI / kI * age;
            float width = 0.35 + 0.6 * R + 0.35 * age;
            if (r > front + 3.0 * width) continue;
            float s = (r - front) / width;
            float envelope = exp(-s * s) * exp(-0.8 * age) * R / (R + 0.35 * max(r - R, 0.0));
            float ampI = 0.05 * strength * envelope;
            slope += dir * (ampI * kI * cos(kI * (r - R) - omegaI * age)) * ocean.shading.z;
            // Foam: a short burst over the entry hole, then a thin fading
            // line on the leading crest of the ring.
            float foamAmt = min(strength, 1.0);
            float hole = (1.0 - smoothstep(0.7 * R, 1.3 * R + 0.3 * age, r)) * exp(-2.5 * age);
            float crest = exp(-s * s * 6.0) * exp(-2.2 * age) * R / (R + 0.5 * max(r - R, 0.0));
            bodyFoam += foamAmt * (0.9 * hole + 0.35 * crest);
            nearStir = max(nearStir, foamAmt * exp(-2.5 * age) * exp(-max(r - R, 0.0) / (0.25 + 0.5 * R)));
            continue;
        }
        if (r > R * 10.0 + 12.0) continue;
        float speedH = length(vi.xz);
        float stir = min(abs(vi.y) + 0.4 * speedH, 3.0);  // how hard the body works the water
        float x = r - R;
        float outside = smoothstep(-0.15 * R, 0.1 * R, x);
        // Ripples: wavelength ~ body size (25 cm .. 1.2 m), damped outwards.
        float lambda = clamp(0.35 * R + 0.12, 0.25, 1.2);
        float k = 6.2831853 / lambda;
        float omega = sqrt(9.81 * k + 7.4e-5 * k * k * k);
        float amp = (0.002 + 0.014 * stir) * exp(-max(x, 0.0) / (1.0 + 1.5 * R)) * tune.x;
        slope += dir * (amp * k * cos(k * x - omega * time)) * outside * ocean.shading.z;
        // Near a moving body the waterline foam (contact foam, which follows
        // the hull's real shape) grows with how hard it works the water.
        nearStir = max(nearStir, stir * tune.z * exp(-max(x, 0.0) / (0.5 + R)));
        // Wake: foam inside the Kelvin wedge (19.5 deg) behind the body.
        if (speedH > 0.15) {
            vec2 back = -vi.xz / speedH;
            float along = dot(d, back);
            float side = abs(d.x * back.y - d.y * back.x);
            float width = R * 0.9 + max(along, 0.0) * 0.354;
            float life = max(speedH * 2.5, 0.5);
            float wake = step(0.0, along) * (1.0 - smoothstep(0.55 * width, width, side)) * exp(-along / life);
            bodyFoam += wake * min(speedH * 0.4, 1.0) * 0.6 * tune.y;
        }
    }

    vec3 N = normalize(vec3(-slope.x, 1.0, -slope.y));
    // Seen from above the normal always faces the viewer a little.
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
    float thickness = 1.0e4;   // open water: nothing below within view
    float depthBelow = 1.0e4;  // vertical depth of what is seen below
    if (sceneDepth < 0.99999) {
        vec3 B = WorldFromDepth(screenUV, sceneDepth);
        thickness = distance(vWorldPos, B);
        depthBelow = max(vWorldPos.y - B.y, 0.0);
    }
    // Refraction offset from the normal, growing with the water depth so the
    // waterline does not tear; rejected where it would pick up something in
    // front of the surface.
    vec2 refractUV = screenUV + N.xz * ocean.misc.w * 1.5 * clamp(thickness * 0.5, 0.0, 1.0);
    refractUV = clamp(refractUV, vec2(0.001), vec2(0.999));
    float refractDepth = texture(uSceneDepth, refractUV).r;
    if (refractDepth <= ownDepth) {
        refractUV = screenUV;
        refractDepth = sceneDepth;
    } else if (refractDepth < 0.99999) {
        vec3 B = WorldFromDepth(refractUV, refractDepth);
        thickness = distance(vWorldPos, B);
        depthBelow = max(vWorldPos.y - B.y, 0.0);
    } else {
        thickness = depthBelow = 1.0e4;
    }
    vec3 background = texture(uSceneColor, refractUV).rgb;

    // Clear water: the scene below shows through, absorbed (red first) over
    // the path through the water; the water's own colour (light scattered
    // back by the water column) takes over with depth.
    float depthMix = 1.0 - exp(-thickness / max(ocean.misc.x, 0.05));
    vec3 transmission = WaterBeerLambertTransmission(ocean.absorptionIOR.rgb, thickness);
    float NdotL = max(dot(N, L), 0.0);
    vec3 bodyLight = ambient + sun * shadow * max(L.y, 0.0) * 0.35;
    vec3 waterColor = mix(ocean.shallowColor.rgb, ocean.deepColor.rgb, depthMix) * bodyLight;
    float inscatter = mix(ocean.shallowColor.a, ocean.deepColor.a, depthMix);
    vec3 refracted = mix(background * transmission, waterColor, inscatter);

    // Light through thin wave crests (forward scattering towards the viewer),
    // tinted by the shallow colour.
    float crest = max(vHeight, 0.0);
    float sss = ocean.shading.y * (0.8 * crest * pow(max(dot(L, -V), 0.0), 4.0) * pow(0.5 - 0.5 * dot(L, N), 3.0) +
                                   0.15 * pow(max(dot(N, V), 0.0), 2.0));
    refracted += ocean.shallowColor.rgb * sun * shadow * sss;

    // ---- Surface reflection ----
    float roughness = clamp(ocean.scatteringRoughness.a + 0.03 + dist * 0.00012, 0.03, 0.45);
    float NdotV = max(dot(N, V), 0.0);
    float F = WaterSchlickFresnel(N, V, ocean.absorptionIOR.a);
    vec3 R = reflect(-V, N);
    vec3 reflection = SkyInDirection(R) * ocean.params.w;
    vec3 H = normalize(L + V);
    float NdotH = max(dot(N, H), 0.0);
    float D = DistributionGGX(NdotH, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    float Fs = 0.02 + 0.98 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    vec3 specular = sun * shadow * (D * G * Fs / max(4.0 * NdotV * NdotL, 1e-4)) * NdotL * ocean.shading.x;

    vec3 color = mix(refracted, reflection, F) + specular;

    // ---- Foam ----
    // Contact foam where the surface meets something just below it (hulls,
    // rocks, shores).
    float contactWidth = max(ocean.contact.x, 0.01) * (1.0 + 0.5 * nearStir);
    float contactFoam = ocean.contact.y * (2.0 + 0.5 * nearStir) * (1.0 - smoothstep(0.0, contactWidth, depthBelow));
    float density = foam + bodyFoam + contactFoam;  // whitecap amount is applied where foam is injected
    // Dense foam: soft white patches with a bubbly texture; thin foam: a lacy
    // web of bubble walls around them.
    vec2 foamUV = vSurfaceXZ * ocean.foam.w;
    float walls = bubbleWalls(foamUV * 2.2);
    float fineWalls = bubbleWalls(foamUV * 7.0 + 3.7);
    float patches = smoothstep(0.25, 0.75, density * (0.55 + 0.9 * valueNoise(foamUV * 0.6)));
    float web = max(walls, fineWalls * 0.7) * smoothstep(0.04, 0.35, density);
    float cover = max(patches * (0.8 + 0.2 * fineWalls), web * 0.85);
    // Far away the web is sub-pixel: fade to its average coverage.
    cover = mix(cover, clamp(density * 0.55, 0.0, 1.0), smoothstep(40.0, 250.0, dist));
    cover = clamp(cover, 0.0, 1.0);
    // Foam is a bright, rough scatterer: lit by the whole sky and the sun
    // (light also wraps through the bubbles), like a white diffuse surface.
    vec3 foamLight = ambient * 1.6 + sun * shadow * (max(dot(N, L), 0.0) * 0.6 + 0.4) * 1.3 / PI;
    color = mix(color, ocean.foam.rgb * foamLight, cover);

    // Aerial perspective: distant water fades into the haze of the horizon sky.
    vec3 horizonDir = normalize(vec3(-V.x, 0.0, -V.z) + vec3(0.0, 0.01, 0.0));
    float haze = 1.0 - exp(-dist / max(ocean.shading.w, 1.0));
    color = mix(color, SkyInDirection(horizonDir), haze);

    outColor = vec4(color, 1.0);
}

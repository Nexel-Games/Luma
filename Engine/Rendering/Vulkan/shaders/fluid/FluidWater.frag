#version 450
#extension GL_GOOGLE_include_directive : require

#include "waterscape/WaterscapeOptics.glsl"
// Scene lighting (sun, sky light cube + SH, sun shadows) from the frame's
// lighting set, bound as set 1 (VulkanDeferredRenderer::RecordFluidSurface).
#include "sky_atmosphere.glsl"
#define LUMA_LIGHTING_SET 1
#define LUMA_LIGHTING_BINDING 4
#include "lighting_common.glsl"

layout(std140, set = 0, binding = 2) uniform WaterOptics {
    vec4 shallowColor;         // rgb color, a opacity
    vec4 deepColor;            // rgb color, a opacity
    vec4 absorptionIOR;        // rgb absorption, a index of refraction
    vec4 scatteringRoughness;  // rgb scattering, a roughness
    vec4 misc;                 // depth fade, specular, grazing opacity, refraction scale
} water;
layout(set = 0, binding = 3) uniform sampler2D uSceneColor;
layout(set = 0, binding = 4) uniform sampler2D uFluidDensity;  // rg thickness moments, b kernel x foam, a kernel
layout(set = 0, binding = 5) uniform sampler2D uFluidDepth;  // filtered front eye depth, 1e6 = none
layout(set = 0, binding = 7) uniform sampler2D uSceneDepth;  // opaque scene depth (0..1)
// The sprite pass uses the rest of the same range.
layout(push_constant) uniform SurfacePush {
    mat4 viewProj;  // world -> clip (screen-space reflection march)
    // xyz camera right / up in world space; w = P[2][2] / P[3][2]
    // (eye depth = camUp.w / (ndcDepth + camRight.w)).
    layout(offset = 64) vec4 camRight;
    layout(offset = 80) vec4 camUp;
    // x = 1/P[0][0], y = 1/P[1][1], z = particle radius (world),
    // w = pixels per world unit at eye depth 1
    layout(offset = 112) vec4 invProj;
} surface;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

const float kNoDepth = 1.0e5;

// Thickness: 5x5 binomial (Gaussian) over the additive kernel field. A wide,
// smooth footprint keeps thin valleys between merging sheets from showing up
// as pale contour lines.
vec4 surfaceField(vec2 uv, vec2 stepUV) {
    const float kW[5] = float[](1.0, 4.0, 6.0, 4.0, 1.0);
    vec4 sum = vec4(0.0);
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x)
            sum += kW[x + 2] * kW[y + 2] *
                   texture(uFluidDensity, clamp(uv + vec2(x, y) * stepUV, vec2(0.0), vec2(1.0)));
    return sum / 256.0;
}

// Fluid eye depth at a texel, or "none" where the opaque scene is in front.
// The ellipsoid pass is not depth tested, so the filtered surface continues
// behind occluders (no halo where it meets a solid); occlusion is resolved here.
float sceneEyeDepth(ivec2 c) {
    float sceneNdc = texelFetch(uSceneDepth, c, 0).r;
    return surface.camUp.w / (sceneNdc + surface.camRight.w);
}

float rawDepth(ivec2 c) {
    ivec2 size = textureSize(uFluidDepth, 0);
    c = clamp(c, ivec2(0), size - 1);
    float z = texelFetch(uFluidDepth, c, 0).r;
    return z < sceneEyeDepth(c) ? z : 1.0e6;
}

// View space (x right, y up, +z towards the viewer) -> world.
vec3 viewToWorld(vec3 v) {
    vec3 back = cross(surface.camRight.xyz, surface.camUp.xyz);
    return v.x * surface.camRight.xyz + v.y * surface.camUp.xyz + v.z * back;
}

// ---- Scene light (matches the deferred pass, lighting_common.glsl) ----
vec3 SunRadiance() { return lighting.sunColor.rgb * lighting.sunColor.w; }

// Radiance reflected about R by a smooth surface: environment map, captured
// sky light, or the analytic sky, scaled like the deferred IBL.
vec3 SkyReflection(vec3 R, float roughness) {
    vec3 radiance;
    if (lighting.params.w > 0.5) {
        float topMip = float(textureQueryLevels(environmentMap) - 1);
        radiance = SampleEnvironmentLod(R, sqrt(max(roughness, 0.08)) * max(topMip - 2.0, 0.0));
    } else if (lighting.skyLight.x > 0.5) {
        radiance = textureLod(skyLightCube, R, SkyLightMipFromRoughness(roughness, lighting.skyLight.y)).rgb;
    } else {
        radiance = SkyEnv(R);
    }
    return radiance * max(lighting.skyHorizon.w, 0.0);
}

// Screen-space reflection: march the reflected ray in world space against the
// opaque scene depth; on a hit return the scene colour there (weight in w),
// otherwise w = 0 and the caller falls back to the sky. Indoors (tanks, pools
// in rooms) most of what water reflects is the surrounding scene, not sky.
vec4 TraceSceneReflection(vec3 origin, vec3 R, float startDepth) {
    ivec2 size = textureSize(uSceneDepth, 0);
    float stepLen = max(0.02, startDepth * 0.015);
    vec3 p = origin + R * stepLen;
    for (int i = 0; i < 32; ++i) {
        vec4 clip = surface.viewProj * vec4(p, 1.0);
        if (clip.w <= 0.01) break;
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float sceneEye = sceneEyeDepth(ivec2(uv * vec2(size)));
        float behind = clip.w - sceneEye;
        if (behind > 0.0) {
            // Thick enough to be a surface the ray passed, not a thin edge.
            if (behind > max(stepLen * 2.0, 0.25)) break;
            vec2 edge = smoothstep(vec2(0.0), vec2(0.08), uv) * smoothstep(vec2(0.0), vec2(0.08), 1.0 - uv);
            return vec4(texture(uSceneColor, uv).rgb, edge.x * edge.y);
        }
        p += R * stepLen;
        stepLen *= 1.15;
    }
    return vec4(0.0);
}

// Outgoing radiance of a white diffuse surface with normal n. wrap > 0 lets
// light wrap past the terminator (foam scatters light through itself).
vec3 DiffuseLight(vec3 n, float sunVisibility, float wrap) {
    vec3 sky;
    if (lighting.params.w > 0.5) {
        float topMip = float(textureQueryLevels(environmentMap) - 1);
        sky = SampleEnvironmentLod(n, max(topMip - 3.0, 0.0));
    } else if (lighting.skyLight.x > 0.5) {
        sky = SkyLightIrradiance(n) / PI;
    } else {
        sky = SkyIrradiance(n);
    }
    vec3 L = normalize(lighting.sunDir.xyz);
    return sky * max(lighting.skyHorizon.w, 0.0) +
           SunRadiance() * (max((dot(n, L) + wrap) / (1.0 + wrap), 0.0) / PI) * sunVisibility;
}

// View-space position of a depth-target texel (eye depth -> view space).
vec3 viewPosition(ivec2 c, float eyeDepth) {
    vec2 ndc = (vec2(c) + 0.5) / vec2(textureSize(uFluidDepth, 0)) * 2.0 - 1.0;
    return vec3(ndc * surface.invProj.xy * eyeDepth, -eyeDepth);
}

// View-space position of a neighbour, or a far sentinel where there is no
// fluid (so the other side of the difference is chosen).
vec3 neighbour(ivec2 q) {
    float d = rawDepth(q);
    return d >= kNoDepth ? vec3(0.0, 0.0, -1.0e9) : viewPosition(q, d);
}

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uFluidDensity, 0));
    // Thickness/coverage: sample the additive kernel field about one projected
    // particle radius apart so colour follows the body of water, not particles.
    ivec2 c = ivec2(gl_FragCoord.xy);
    float zc = rawDepth(c);
    float stepPx = zc < kNoDepth ? clamp(1.5 * surface.invProj.z * surface.invProj.w / max(zc, 0.05), 2.0, 16.0) : 2.0;
    vec2 stepUV = texel * stepPx;
    vec4 field = surfaceField(vUV, stepUV);
    float density = field.x;
    // Foam / spray (FluidFoam.frag splats, filtered with the same footprint):
    // the kernel-weighted mean foam along the view ray, faded in with the
    // splat coverage so thin spray stays wispy.
    float meanFoam = field.z / max(field.w, 1e-4);
    // Kept subtle: only strongly aerated water whitens, so the body stays
    // clear and see-through (white everywhere reads as milk).
    float foam = smoothstep(0.35, 0.95, meanFoam) * (1.0 - exp(-2.0 * field.w));
    // Silhouette from the reconstructed surface itself (ellipsoid depth), not
    // from the thickness kernel: the kernel's per-particle discs were what
    // outlined round "bubbles". A 3x3 footprint gives a one-pixel soft edge.
    int present = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            present += rawDepth(c + ivec2(x, y)) < kNoDepth ? 1 : 0;
    if (present == 0 && foam < 0.01) discard;
    float coverage = float(present) / 9.0;
    vec3 L = normalize(lighting.sunDir.xyz);

    if (present == 0) {
        // Airborne spray: a lit, slightly translucent white mist with no
        // liquid surface behind it.
        vec3 sprayLight = DiffuseLight(vec3(0.0, 1.0, 0.0), 1.0, 1.0);
        outColor = vec4(0.85 * sprayLight, 0.45 * foam);
        return;
    }

    // uFluidDepth holds the narrow-range filtered surface (FluidDepthSmooth.comp).
    float z = zc;
    vec3 N = vec3(0.0, 0.0, 1.0);
    vec3 P = vec3(0.0, 0.0, -1.0);
    if (z < kNoDepth) {
        P = viewPosition(c, z);
        // Differences over about half a projected particle radius, taking the
        // side with the smaller depth step so silhouettes keep clean normals.
        int k = int(clamp(0.75 * surface.invProj.z * surface.invProj.w / max(z, 0.05), 2.0, 6.0));
        ivec2 ox = ivec2(k, 0), oy = ivec2(0, k);
        vec3 px1 = neighbour(c + ox) - P, px0 = P - neighbour(c - ox);
        vec3 py1 = neighbour(c + oy) - P, py0 = P - neighbour(c - oy);
        vec3 dx = abs(px1.z) < abs(px0.z) ? px1 : px0;
        vec3 dy = abs(py1.z) < abs(py0.z) ? py1 : py0;
        if (abs(dx.z) < 1.0e6 && abs(dy.z) < 1.0e6) {
            vec3 n = cross(dx, dy);
            if (dot(n, n) > 1e-12) {
                n = normalize(n);
                N = n.z < 0.0 ? -n : n;  // face the viewer (+Z in view space)
            }
        }
    }
    vec3 V = normalize(-P);
    // World-space frame for the scene lighting.
    vec3 worldPos = lighting.camPos.xyz + viewToWorld(P);
    vec3 Nw = normalize(viewToWorld(N));
    vec3 Vw = normalize(viewToWorld(V));
    float sunVisibility = z < kNoDepth ? sunShadow(worldPos, Nw, L) : 1.0;

    // Thickness in metres from the additive kernel field. Each layer of
    // particles accumulates ~6 kernel units (overlapping sprites of 3.2x the
    // diameter at ~spacing pitch), one layer is ~2.5 particle radii thick.
    float thickness = density * 0.25 * surface.invProj.z;
    // Reaches the deep colour only for thick bodies: light, clear water by default.
    float depthMix = clamp(thickness / max(water.misc.x * 0.45, 0.05), 0.0, 1.0);
    // Body colour is an albedo lit by the scene (light scattered inside the
    // water arrives mostly from above).
    vec3 bodyLight = DiffuseLight(normalize(Nw + vec3(0.0, 1.0, 0.0)), sunVisibility, 0.0);
    vec3 tint = mix(water.shallowColor.rgb, water.deepColor.rgb, depthMix) * bodyLight;

    vec2 screenUV = gl_FragCoord.xy / vec2(textureSize(uSceneColor, 0));
    // Refraction grows with thickness (thin films barely distort). Small
    // droplets and spray get little: a full-strength offset across a few-pixel
    // droplet draws it as a ring ("bubble").
    float bodyRefract = smoothstep(0.2, 1.0, density);
    vec2 offset = vec2(N.x, -N.y) * water.misc.w * 3.0 * clamp(thickness * 4.0, 0.25, 1.5) * bodyRefract;
    vec3 background = texture(uSceneColor, clamp(screenUV + offset, vec2(0.001), vec2(0.999))).rgb;
    // Clear water: the background shows through, attenuated by Beer-Lambert
    // absorption over the thickness; colour is in-scattered only as the water
    // gets deep (shallow/deep opacity = how much the body colour takes over).
    // Absorption is exaggerated 6x over pure water so a tank-sized body still
    // reads as faintly cyan rather than colourless.
    vec3 transmission = WaterBeerLambertTransmission(water.absorptionIOR.rgb, thickness * 6.0);
    float inscatter = mix(water.shallowColor.a * 0.35, water.deepColor.a * 0.45, depthMix);
    vec3 refracted = mix(background * transmission, tint, inscatter);

    // Capped: grazing normals in a screen-space surface come from depth
    // discontinuities (lips, silhouettes), not real grazing water; at full
    // Fresnel they draw as bright noisy lines.
    float fresnel = min(WaterSchlickFresnel(N, V, water.absorptionIOR.w), 0.35);
    // Reflection: the scene traced in screen space where the reflected ray
    // hits it, the scene's sky (sky light cube / environment) elsewhere.
    float roughness = water.scatteringRoughness.w;
    vec3 Rw = reflect(-Vw, Nw);
    vec3 skyReflection = SkyReflection(Rw, roughness);
    vec4 sceneHit = z < kNoDepth ? TraceSceneReflection(worldPos, Rw, z) : vec4(0.0);
    // Rays that leave the screen without a hit: half sky, half the nearby
    // scene mirrored about the normal (an enclosed scene would otherwise
    // reflect a sky it cannot see).
    vec2 reflectUV = clamp(screenUV - vec2(N.x, -N.y) * 0.08, vec2(0.001), vec2(0.999));
    vec3 missReflection = mix(skyReflection, texture(uSceneColor, reflectUV).rgb, 0.5);
    vec3 reflection = mix(missReflection, sceneHit.rgb, sceneHit.w);
    // Sun glints: normalized Blinn-Phong with the scene sun's radiance and
    // shadow. Only on bodies of water: on few-pixel droplets the normal is
    // too noisy and the highlights turn into sparkle noise.
    vec3 H = normalize(L + Vw);
    float gloss = mix(40.0, 300.0, 1.0 - roughness);
    float NdotL = max(dot(Nw, L), 0.0);
    float sunFresnel = 0.02 + 0.98 * pow(1.0 - max(dot(L, H), 0.0), 5.0);
    float glint = smoothstep(0.3, 1.0, density);
    vec3 specular = SunRadiance() * sunVisibility * NdotL * sunFresnel *
                    ((gloss + 8.0) / (8.0 * PI)) * pow(max(dot(Nw, H), 0.0), gloss) *
                    water.misc.y * 4.0 * glint;
    vec3 rgb = mix(refracted, reflection, fresnel) + specular;

    // Foam on the surface: a bright, rough, diffuse layer.
    vec3 foamColor = 0.85 * DiffuseLight(normalize(Nw + vec3(0.0, 0.5, 0.0)), sunVisibility, 1.0);
    rgb = mix(rgb, foamColor, foam * 0.6);

    // Soft contact: fade out where the surface meets the opaque scene closely
    // behind it (walls, floor), instead of a hard band at the intersection.
    float contact = z < kNoDepth
        ? smoothstep(0.0, 1.2 * surface.invProj.z, sceneEyeDepth(c) - z)
        : 1.0;
    // The background is already in rgb (refracted), so the water is drawn
    // opaque over its coverage.
    outColor = vec4(rgb, max(coverage * contact, foam * 0.6));
}

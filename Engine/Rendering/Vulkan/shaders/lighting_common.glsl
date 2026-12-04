// lighting_common.glsl - Luma's surface lighting: GGX BRDF, the sun with
// cascaded PCSS shadows, punctual lights and sky / environment IBL.
//
// Shared by the deferred lighting pass and the forward (translucent)
// material pass so a surface lights identically in both. The includer
// picks where the lighting resources live:
//   LUMA_LIGHTING_SET      descriptor set (default 0)
//   LUMA_LIGHTING_BINDING  LightingUBO; shadow map, environment map, sky
//                          light cube and sky SH follow at +1..+4
// and must include sky_atmosphere.glsl first (AtmosphereParams).

#ifndef LUMA_LIGHTING_COMMON_GLSL
#define LUMA_LIGHTING_COMMON_GLSL

#ifndef LUMA_LIGHTING_SET
#define LUMA_LIGHTING_SET 0
#endif
#ifndef LUMA_LIGHTING_BINDING
#define LUMA_LIGHTING_BINDING 4
#endif

const int MAX_LIGHTS = 16;
const int MAX_CASCADES = 4;
const float PI = 3.14159265359;

struct Light {
    vec4 posType;   // xyz = position, w = type (0 dir,1 point,2 spot,3 tube,4 rect)
    vec4 dirRange;  // xyz = direction, w = range
    vec4 color;     // rgb = color, w = intensity
    vec4 spot;      // x = cosInner, y = cosOuter, z = falloffExp, w = sourceRadius
    vec4 area;      // x = sourceLength, y = rectWidth, z = rectHeight, w = flags (1=one-sided)
    vec4 extra;     // xyz = tube length axis (local X), w = unused
};

layout(set = LUMA_LIGHTING_SET, binding = LUMA_LIGHTING_BINDING) uniform LightingUBO {
    mat4  invViewProj;
    vec4  camPos;
    vec4  camForward;   // xyz = camera forward (for cascade selection)
    vec4  sunDir;       // xyz = direction TO sun
    vec4  sunColor;     // rgb, w = intensity
    vec4  skyZenith;    // rgb IBL up
    vec4  skyHorizon;   // rgb IBL horizon, w = intensity
    vec4  groundColor;  // rgb IBL below horizon
    vec4  params;       // x = lightCount, y = sunShadows, z = 1/shadowSize,
                         // w = material environment enabled
    vec4  shadowParams; // x = softness, y = cascadeCount, z = shadowBias,
                        // w = normalBias (world units)
    vec4  cascadeSplits;
    vec4  cascadeTexel; // world units per shadow texel, per cascade
    vec4  skyLight;     // x = sky light enabled, y = max mip of skyLightCube,
                        // z = view mode (0 Lit, 1 Unlit, 2 Lighting Only,
                        //     3 Base Color, 4 World Normal, 5 Roughness, 6 Metallic)
    mat4  cascadeViewProj[MAX_CASCADES];
    AtmosphereParams atmo;
    Light lights[MAX_LIGHTS];
    vec4  lumenite0;    // x = enabled, y = indirectIntensity, z = maxTraceDistance, w = emissiveContribution
    vec4  lumenite1;    // xyz = probeOrigin, w = probeSpacing
    vec4  lumenite2;    // x = dimX, y = dimY, z = dimZ, w = quality
    vec4  lumenite3;    // x = reflections, y = resolution scale, z = temporal, w = spatial filter
    vec4 fogColorDensity;
    vec4 fogLayer;
    vec4 volumeSampling;
} lighting;

// Light source. The deferred pass defines LUMA_USE_LIGHT_SSBO and reads every
// scene light from a storage buffer (clustered culling in Task 6 narrows the
// loop); the forward/translucent pass leaves it undefined and uses the UBO
// array above (capped at MAX_LIGHTS).
#ifdef LUMA_USE_LIGHT_SSBO
#ifndef LUMA_LIGHT_BUFFER_BINDING
#define LUMA_LIGHT_BUFFER_BINDING (LUMA_LIGHTING_BINDING + 8)
#endif
layout(std430, set = LUMA_LIGHTING_SET, binding = LUMA_LIGHT_BUFFER_BINDING) readonly buffer LightBuffer {
    Light lights[];
} lightBuffer;
#define LUMA_LIGHT(i) lightBuffer.lights[i]
#include "cluster_lookup.glsl"
#else
#define LUMA_LIGHT(i) lighting.lights[i]
#endif

#include "light_shapes.glsl"

layout(set = LUMA_LIGHTING_SET, binding = LUMA_LIGHTING_BINDING + 1) uniform sampler2DArray shadowMap;
layout(set = LUMA_LIGHTING_SET, binding = LUMA_LIGHTING_BINDING + 2) uniform sampler2D environmentMap;

// Sky light (real-time capture of the atmosphere; see VulkanSkyLight):
// GGX-prefiltered cube (one roughness per mip) + L2 SH diffuse irradiance
// with the cosine lobe already convolved in.
layout(set = LUMA_LIGHTING_SET, binding = LUMA_LIGHTING_BINDING + 3) uniform samplerCube skyLightCube;
layout(std430, set = LUMA_LIGHTING_SET, binding = LUMA_LIGHTING_BINDING + 4) readonly buffer SkyLightSH {
    vec4 coeffs[9];
} skySH;

// Irradiance E(N) from the convolved SH (same basis as skylight_sh.comp).
vec3 SkyLightIrradiance(vec3 n) {
    vec3 e = skySH.coeffs[0].rgb * 0.282095
           + skySH.coeffs[1].rgb * (0.488603 * n.y)
           + skySH.coeffs[2].rgb * (0.488603 * n.z)
           + skySH.coeffs[3].rgb * (0.488603 * n.x)
           + skySH.coeffs[4].rgb * (1.092548 * n.x * n.y)
           + skySH.coeffs[5].rgb * (1.092548 * n.y * n.z)
           + skySH.coeffs[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0))
           + skySH.coeffs[7].rgb * (1.092548 * n.x * n.z)
           + skySH.coeffs[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(e, vec3(0.0));
}

// Unreal's ComputeReflectionCaptureMipFromRoughness (ROUGHEST_MIP = 1,
// ROUGHNESS_MIP_SCALE = 1.2). Inverse of the mapping the filter pass used.
float SkyLightMipFromRoughness(float roughness, float maxMip) {
    float levelFrom1x1 = 1.0 - 1.2 * log2(max(roughness, 0.001));
    return clamp(maxMip - levelFrom1x1, 0.0, maxMip);
}

// Poisson disk for the PCSS blocker search + filtering.
const vec2 POISSON[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870), vec2(0.34495938, 0.29387760),
    vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379),
    vec2(0.44323325, -0.97511554), vec2(0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590),
    vec2(0.19984126, 0.78641367), vec2(0.14383161, -0.14100790));

// ---- PBR helpers -----------------------------------------------------------

float DistributionGGX(float NdotH, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * denom * denom + 0.0001);
}

float GeometrySmith(float NdotV, float NdotL, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    float g1 = NdotV / (NdotV * (1.0 - k) + k);
    float g2 = NdotL / (NdotL * (1.0 - k) + k);
    return g1 * g2;
}

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Reconstruct world position from depth + UV using inverse VP.
vec3 ReconstructWorldPos(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, depth, 1.0);
    vec4 world = lighting.invViewProj * clip;
    return world.xyz / world.w;
}

vec3 SampleEnvironmentLod(vec3 direction, float lod);
vec3 SampleEnvironment(vec3 direction) { return SampleEnvironmentLod(direction, 0.0); }

// `lod` > 0 reads a blurred mip (the preview background).
vec3 SampleEnvironmentLod(vec3 direction, float lod) {
    const float PI = 3.14159265359;
    const float ENVIRONMENT_EXPOSURE = 1.6;
    direction = normalize(direction);
    float uCoord = 0.5 + atan(direction.z, direction.x) / (2.0 * PI);
    float vCoord = 0.5 - asin(clamp(direction.y, -1.0, 1.0)) / PI;
    vec3 radiance = textureLod(
        environmentMap, vec2(fract(uCoord), clamp(vCoord, 0.0, 1.0)), lod).rgb;
    return max(radiance * ENVIRONMENT_EXPOSURE,
               vec3(0.018, 0.022, 0.028));
}

vec3 SkyEnv(vec3 dir) {
    float y = dir.y;
    vec3 upper = mix(lighting.skyHorizon.rgb, lighting.skyZenith.rgb, clamp(y, 0.0, 1.0));
    vec3 lower = mix(lighting.skyHorizon.rgb, lighting.groundColor.rgb, clamp(-y, 0.0, 1.0));
    return y >= 0.0 ? upper : lower;
}

vec3 SkyIrradiance(vec3 N) {
    vec3 sky = mix(lighting.skyHorizon.rgb, lighting.skyZenith.rgb,
                   clamp(N.y * 0.5 + 0.5, 0.0, 1.0));
    return mix(lighting.groundColor.rgb, sky, clamp(N.y * 0.5 + 0.75, 0.0, 1.0));
}

vec3 FresnelSchlickRough(float cosTheta, vec3 F0, float roughness) {
    vec3 Fr = max(vec3(1.0 - roughness), F0);
    return F0 + (Fr - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Percentage-closer soft shadows in one cascade layer. `radiusScale` converts
// the cascade-0-tuned kernel to this cascade so penumbras keep the same world
// width across cascades (farther cascades cover more world per texel).
float pcss(int cascade, vec3 proj, float bias, float radiusScale) {
    vec2 uv = proj.xy * 0.5 + 0.5;
    float receiver = proj.z;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 ||
        receiver > 1.0 || receiver < 0.0) {
        return 1.0;
    }
    float texel = lighting.params.z;
    // Blocker search: average depth of occluders in a light-sized region.
    float searchR = lighting.shadowParams.x * texel * 6.0 * radiusScale;
    float blockerSum = 0.0;
    int blockers = 0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(uv + POISSON[i] * searchR, cascade)).r;
        if (d < receiver - bias) {
            blockerSum += d;
            ++blockers;
        }
    }
    if (blockers == 0) return 1.0;
    float avgBlocker = blockerSum / float(blockers);
    // Penumbra grows with receiver-blocker separation (PCSS estimate).
    float penumbra = (receiver - avgBlocker) / max(avgBlocker, 1e-4);
    float filterR = clamp(penumbra * lighting.shadowParams.x * texel * 30.0 * radiusScale,
                          texel, texel * 12.0);
    float sum = 0.0;
    for (int i = 0; i < 16; ++i) {
        float d = texture(shadowMap, vec3(uv + POISSON[i] * filterR, cascade)).r;
        sum += (receiver - bias > d) ? 0.0 : 1.0;
    }
    return sum / 16.0;
}

// Shadow factor from one cascade. The lookup position is pushed off the
// surface along the normal by ~1.5 shadow texels (more at grazing angles):
// normal-offset biasing removes acne without the large depth bias that makes
// shadows detach from their casters ("peter-panning").
float cascadeShadow(int cascade, vec3 worldPos, vec3 N, float NdotL) {
    float texelW = max(lighting.cascadeTexel[cascade], 1e-5);
    vec3 offsetPos = worldPos +
        N * (texelW * 1.5 * (1.0 - 0.5 * NdotL) + lighting.shadowParams.w);
    vec4 sc = lighting.cascadeViewProj[cascade] * vec4(offsetPos, 1.0);
    vec3 proj = sc.xyz / sc.w;
    // Small compare bias (raster slope bias + normal offset do most work);
    // coarser cascades get a little more.
    float bias = lighting.shadowParams.z * 0.5 * (1.0 + float(cascade) * 0.5);
    float radiusScale = max(lighting.cascadeTexel[0], 1e-5) / texelW;
    return pcss(cascade, proj, bias, radiusScale);
}

// Cascaded sun shadow: pick a cascade by view depth, blend across cascade
// boundaries, and fade out toward the shadow distance.
float sunShadow(vec3 worldPos, vec3 N, vec3 L) {
    if (lighting.params.y < 0.5) return 1.0;
    int count = int(lighting.shadowParams.y);
    if (count <= 0) return 1.0;
    float viewDepth = dot(worldPos - lighting.camPos.xyz, lighting.camForward.xyz);
    float lastSplit = lighting.cascadeSplits[count - 1];
    if (viewDepth >= lastSplit) return 1.0;  // beyond the shadow distance

    int cascade = count - 1;
    for (int i = 0; i < count; ++i) {
        if (viewDepth < lighting.cascadeSplits[i]) {
            cascade = i;
            break;
        }
    }
    float NdotL = max(dot(N, L), 0.0);
    float shadow = cascadeShadow(cascade, worldPos, N, NdotL);

    // Position within this cascade's slice: 0 at its far edge, 1 at its near.
    float sliceNear = cascade == 0 ? 0.0 : lighting.cascadeSplits[cascade - 1];
    float sliceFar = lighting.cascadeSplits[cascade];
    float t = (sliceFar - viewDepth) / max(sliceFar - sliceNear, 1e-4);
    const float BLEND_BAND = 0.12;
    if (t < BLEND_BAND) {
        float w = t / BLEND_BAND;
        if (cascade < count - 1) {
            // Crossfade into the next cascade: no visible seam.
            shadow = mix(cascadeShadow(cascade + 1, worldPos, N, NdotL), shadow, w);
        } else {
            // Last cascade: fade to unshadowed instead of a hard cutoff line.
            shadow = mix(1.0, shadow, w);
        }
    }
    return shadow;
}

// ---- Shading models ----------------------------------------------------------

// Shading-model ids (G-buffer RT0.a * 255, GpuShadingModel).
const uint kLumaShadingDefaultLit = 0u;
const uint kLumaShadingUnlit = 1u;
const uint kLumaShadingSubsurface = 2u;
const uint kLumaShadingClearCoat = 3u;
const uint kLumaShadingTwoSidedFoliage = 4u;

// What a shading model adds to the base BRDF (G-buffer RT4 / forward pass):
//   Subsurface, Two-Sided Foliage: rgb = subsurface colour, a = opacity
//   Clear Coat: r = coat amount, g = coat roughness
struct LumaShading {
    uint model;
    vec4 custom;
};

// One light's response, before its colour and attenuation. `front` is the
// surface-facing part (shadowed by the caller); `back` is light transmitted
// through the surface (not shadowed: the surface itself is the occluder).
void LumaLightLobes(LumaShading s, vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float roughness,
                    vec3 F0, out vec3 front, out vec3 back) {
    vec3 H = normalize(V + L);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float D = DistributionGGX(NdotH, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);
    vec3 F = FresnelSchlick(HdotV, F0);
    vec3 specular = (D * G * F) / (4.0 * NdotV * NdotL + 0.0001);
    vec3 kD = (1.0 - F) * (1.0 - metallic);
    vec3 diffuse = kD * albedo / PI;
    back = vec3(0.0);

    if (s.model == kLumaShadingSubsurface) {
        // Wrap lighting: light reaches past the terminator, tinted by the
        // subsurface colour; thinner (lower opacity) scatters further.
        vec3 color = s.custom.rgb;
        float opacity = clamp(s.custom.a, 0.0, 1.0);
        float w = 1.0 - opacity;
        float wrap = max((dot(N, L) + w) / (1.0 + w), 0.0);
        front = specular * NdotL + diffuse * (NdotL + color * max(wrap - NdotL, 0.0));
        // Back transmission towards the viewer.
        back = pow(clamp(dot(V, -L), 0.0, 1.0), 4.0) * color * (1.0 - opacity) * albedo;
        return;
    }
    if (s.model == kLumaShadingClearCoat) {
        // A second, clear GGX layer (F0 4%) over an energy-attenuated base.
        float coat = clamp(s.custom.r, 0.0, 1.0);
        float coatRoughness = clamp(s.custom.g, 0.02, 1.0);
        float Fc = FresnelSchlick(HdotV, vec3(0.04)).x * coat;
        float Dc = DistributionGGX(NdotH, coatRoughness);
        float Gc = GeometrySmith(NdotV, NdotL, coatRoughness);
        float coatSpecular = (Dc * Gc * Fc) / (4.0 * NdotV * NdotL + 0.0001);
        front = ((diffuse + specular) * (1.0 - Fc) + vec3(coatSpecular)) * NdotL;
        return;
    }
    front = (diffuse + specular) * NdotL;
    if (s.model == kLumaShadingTwoSidedFoliage) {
        // Thin leaves: light through the back face, tinted.
        back = clamp(dot(-N, L), 0.0, 1.0) * s.custom.rgb * albedo / PI;
    }
}

// ---- Surface lighting ------------------------------------------------------

// Sun + punctual lights + ambient IBL for an opaque surface point (linear
// HDR radiance; emissive is added by the caller).
vec3 LumaSurfaceLighting(vec3 worldPos, vec3 N, vec3 V, vec3 albedo, float metallic, float specular,
                         float roughness, float ao, LumaShading shading) {
    // Fresnel F0 (Unreal convention): dielectrics reflect 0.08 * Specular
    // (Specular 0.5 -> 4%), metals tint the reflection with the base color.
    vec3 F0 = mix(vec3(0.08 * specular), albedo, metallic);

    // ---- Directional light (sun) ----
    vec3 L = normalize(lighting.sunDir.xyz);
    float NdotV = max(dot(N, V), 0.001);
    vec3 sunFront, sunBack;
    LumaLightLobes(shading, N, V, L, albedo, metallic, roughness, F0, sunFront, sunBack);
    vec3 sunContrib = (sunFront * sunShadow(worldPos, N, L) + sunBack) * lighting.sunColor.rgb * lighting.sunColor.w;

    // ---- Punctual lights ----
    vec3 punctualContrib = vec3(0.0);
    int lightCount = int(lighting.params.x);
#ifdef LUMA_USE_LIGHT_SSBO
    // Clustered: only the lights whose froxel this fragment falls in.
    uint luma_cluster = LumaClusterIndexFor(worldPos, lighting.camPos.xyz, lighting.camForward.xyz);
    int lightIterMax = int(LumaClusterLightCount(luma_cluster));
#else
    int lightIterMax = min(lightCount, MAX_LIGHTS);  // forward UBO array cap
#endif
    for (int li = 0; li < lightIterMax; ++li) {
#ifdef LUMA_USE_LIGHT_SSBO
        int i = int(LumaClusterLightIndex(luma_cluster, uint(li)));
#else
        int i = li;
#endif
        Light light = LUMA_LIGHT(i);
        vec3 lDir;
        float attenuation = 1.0;

        if (light.posType.w < 0.5) {
            // Directional
            lDir = normalize(light.dirRange.xyz);
        } else {
            // Point / spot / tube
            vec3 toLight = light.posType.xyz - worldPos;
            // Tube (type 3): light the surface from the nearest point on the
            // emitter line, so illumination runs along the whole length.
            bool isTube = light.posType.w > 2.5 && light.posType.w < 3.5 && light.area.x > 0.0;
            if (isTube) {
                vec3 axis = normalize(light.extra.xyz);
                float halfLen = light.area.x * 0.5;
                vec3 p0 = light.posType.xyz - axis * halfLen;
                float proj = clamp(dot(worldPos - p0, axis), 0.0, light.area.x);
                toLight = (p0 + axis * proj) - worldPos;
            }
            float dist = max(length(toLight), 1e-4);
            lDir = toLight / dist;
            if (isTube) {
                // Box light: the emitter's Length (X) / Width (Y) / Height (Z)
                // ARE the lit region. Falloff goes to zero at the box faces, so
                // the light fills the box and never bleeds past it (no sphere).
                vec3 ax = normalize(light.extra.xyz);        // local X (length)
                vec3 az = normalize(light.dirRange.xyz);     // focus axis
                vec3 ay = normalize(cross(az, ax));          // local Y
                vec3 d = worldPos - light.posType.xyz;
                vec3 halfBox = max(light.area.xyz * 0.5, vec3(1e-3));
                vec3 q = vec3(abs(dot(d, ax)), abs(dot(d, ay)), abs(dot(d, az))) / halfBox;
                float boxWin = clamp(1.0 - max(max(q.x, q.y), q.z), 0.0, 1.0);
                attenuation = boxWin * boxWin;
            } else {
                // Physical distance falloff 1/(d^p + 1) (p = 2: inverse square;
                // +1 keeps it finite at the source), windowed smoothly to zero
                // at the attenuation radius (Unreal / Karis 2013).
                float range = max(light.dirRange.w, 1e-3);
                float ratio = dist / range;
                float window = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
                attenuation = (window * window) / (pow(dist, light.spot.z) + 1.0);
            }

            if (light.posType.w > 1.5 && light.posType.w < 2.5) {
                // Spot cone: squared ramp between the outer and inner angles.
                float theta = dot(lDir, normalize(light.dirRange.xyz));
                float cone = clamp((theta - light.spot.y) /
                                   max(light.spot.x - light.spot.y, 1e-4), 0.0, 1.0);
                attenuation *= cone * cone;
            }

            // One-sided emission (area.w flag): emit only into the hemisphere the
            // light faces (its +Z). lDir points surface->light, which equals the
            // facing direction (dirRange) for a surface on the emitting side, so
            // dot > 0 there. Soft terminator avoids a hard edge.
            if (light.area.w > 0.5) {
                float emitDot = dot(lDir, normalize(light.dirRange.xyz));
                attenuation *= smoothstep(0.0, 0.1, emitDot);
            }
        }

        // Area shaping (sphere/tube/rect): steer the light direction toward the
        // point most representative of the specular highlight and soften the lobe.
        // Zero source size leaves lDir unchanged => identical to a point light.
        float shapedRoughness = roughness;
        if (light.posType.w > 0.5) {
            float roughnessBias;
            vec3 repVec = LumaAreaRepresentative(worldPos, N, V, light, roughnessBias);
            // Sphere/rect steer the direction to the specular representative
            // point; the tube already points at the nearest line point above, so
            // keep that and only soften the lobe by its source radius.
            if (light.posType.w < 2.5 || light.posType.w > 3.5)
                lDir = normalize(repVec);
            shapedRoughness = min(roughness + roughnessBias, 1.0);
        }

        vec3 lFront, lBack;
        LumaLightLobes(shading, N, V, lDir, albedo, metallic, shapedRoughness, F0, lFront, lBack);
        punctualContrib += (lFront + lBack) * light.color.rgb * light.color.w * attenuation;
    }

    // ---- Ambient / material environment ------------------------------------
    // Split-sum IBL matching the forward scene pass: diffuse irradiance from
    // the hemisphere (or HDR) plus a roughness-aware specular lobe. This is
    // what keeps shaded faces from going black and gives the Unreal-like
    // "skylight" wrap on the default cube/plane.
    vec3 ambient;
    // Skylight strength straight from the IBL slider. (The old LDR path boosted
    // this x1.35 so shaded faces didn't crush to black under a clamped tone
    // curve; with HDR + filmic tone mapping that inflated the sky:sun ratio and
    // washed the scene out with flat blue shadows.)
    float iblScale = max(lighting.skyHorizon.w, 0.0);
    vec3 Fenv = FresnelSchlickRough(NdotV, F0, roughness);
    vec3 kdIBL = (1.0 - Fenv) * (1.0 - metallic);
    if (lighting.params.w > 0.5) {
        // Mip chain as a cheap prefilter: diffuse from a tiny mip, specular
        // from a mip chosen by roughness (mip 0 only for mirrors).
        float envTopMip = float(textureQueryLevels(environmentMap) - 1);
        vec3 irradiance = SampleEnvironmentLod(N, max(envTopMip - 3.0, 0.0));
        vec3 diffuseEnv = irradiance * albedo * kdIBL;
        float environmentRoughness = max(roughness, 0.08);
        vec3 reflectedEnv = SampleEnvironmentLod(reflect(-V, N),
                                                 sqrt(environmentRoughness) * max(envTopMip - 2.0, 0.0));
        vec3 specularEnv = mix(reflectedEnv, irradiance,
                                environmentRoughness * environmentRoughness) * Fenv;
        ambient = (diffuseEnv + specularEnv) * iblScale * ao;
    } else {
        // Split-sum environment BRDF (Karis' analytic fit).
        const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
        const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
        vec4 rp = roughness * c0 + c1;
        float a004 = min(rp.x * rp.x, exp2(-9.28 * NdotV)) * rp.x + rp.y;
        vec2 envBRDF = vec2(-1.04, 1.04) * a004 + rp.zw;
        vec3 R = reflect(-V, N);

        vec3 diffuseIBL;
        vec3 prefiltered;
        if (lighting.skyLight.x > 0.5) {
            // Sky light from the captured atmosphere (Unreal SkyLight model):
            // Lambert of the SH irradiance, and the prefiltered cube at the
            // mip matching this roughness.
            diffuseIBL = SkyLightIrradiance(N) * (1.0 / PI) * albedo * kdIBL;
            prefiltered = textureLod(skyLightCube, R,
                SkyLightMipFromRoughness(roughness, lighting.skyLight.y)).rgb;
        } else {
            // No sky: fall back to the analytic hemisphere ambient.
            diffuseIBL = SkyIrradiance(N) * albedo * kdIBL;
            prefiltered = mix(SkyEnv(R), SkyIrradiance(N), roughness);
        }
#ifdef LUMA_TRACE_REFLECTION
        traceReflection(worldPos + N*0.005, R, roughness, prefiltered);
#endif
        vec3 specularIBL = prefiltered * (F0 * envBRDF.x + envBRDF.y);
        ambient = (diffuseIBL + specularIBL) * iblScale * ao;
    }

    return sunContrib + punctualContrib + ambient;
}

#endif  // LUMA_LIGHTING_COMMON_GLSL

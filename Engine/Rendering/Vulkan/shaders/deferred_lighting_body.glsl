#ifdef LUMA_TRACE_REFLECTION
#extension GL_EXT_ray_query : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
#define LUMA_HIT_SET 1
#include "lumenite_hit.glsl"
layout(set=1,binding=0) uniform accelerationStructureEXT reflectionScene;
bool traceReflection(vec3 origin, vec3 direction, float roughness, inout vec3 incident);
#endif

// Deferred lighting fragment shader — reads G-Buffer targets and computes
// Cook-Torrance PBR lighting, outputting the final lit colour.  This
// shader doubles as the composition pass: it samples the G-Buffer,
// evaluates lighting, applies tone mapping, and writes gamma-encoded
// colour to the output render target.
//
// G-Buffer inputs (set 0):
//   binding 0: RT0 — base color (RGB, sRGB-stored) + shading model / 255 (A)
//   binding 1: RT1 — normal (RGB encoded [0,1]) + roughness (A)
//   binding 2: RT2 — metallic (R) / specular (G) / AO (B)
//   binding 3: depth
//   binding 9: RT3 — emissive radiance (HDR)
//
// Lighting UBO (set 0, binding 4):
//   Sun direction, colour, ambient, shadow params, etc. Background fragments
//   (depth == far plane) render the physically based atmosphere from
//   sky_atmosphere.glsl — the same model the forward sky pass uses.

#include "sky_atmosphere.glsl"

#define LUMA_LIGHTING_SET 0
#define LUMA_LIGHTING_BINDING 4
// Deferred lighting reads all scene lights from the storage buffer at binding 12.
#define LUMA_USE_LIGHT_SSBO
#define LUMA_LIGHT_BUFFER_BINDING 12
#include "lighting_common.glsl"

layout(set = 0, binding = 0) uniform sampler2D gAlbedo;
layout(set = 0, binding = 1) uniform sampler2D gNormal;
layout(set = 0, binding = 2) uniform sampler2D gMaterial;
layout(set = 0, binding = 3) uniform sampler2D gDepth;
layout(set = 0, binding = 9) uniform sampler2D gEmissive;
layout(set = 0, binding = 10) uniform sampler2D gCustom;  // RT4: shading-model data
layout(set = 0, binding = 11) uniform sampler2D gSsao;   // screen-space AO (1 = unoccluded)
layout(std430, set = 0, binding = 16) readonly buffer LumeniteProbeBuffer {
    vec4 probes[];
} lumeniteProbes;

layout(set=0, binding=17) uniform sampler2DArray ddgiIrradiance;
layout(set=0, binding=18) uniform sampler2DArray ddgiDistance;
layout(set=0, binding=19) uniform sampler2DArray ddgiData;
// Luminite denoised per-pixel final gather (irradiance / pi, same units as
// gatherDDGI); valid when lighting.lumenite0.x > 2.5.
layout(set=0, binding=20) uniform sampler2D gFinalGather;
#include "lumenite_gather.glsl"

#ifdef LUMA_TRACE_REFLECTION
bool traceReflection(vec3 origin, vec3 direction, float roughness, inout vec3 incident) {
    if (roughness >= 0.8) return false;
    rayQueryEXT query;
    rayQueryInitializeEXT(query, reflectionScene, gl_RayFlagsOpaqueEXT, 255, origin, 0.005, direction, lighting.lumenite0.z);
    while (rayQueryProceedEXT(query)) {}
    if (rayQueryGetIntersectionTypeEXT(query,true) == gl_RayQueryCommittedIntersectionNoneEXT) return false;
    vec3 n, color;
    readHit(rayQueryGetIntersectionInstanceCustomIndexEXT(query,true),rayQueryGetIntersectionPrimitiveIndexEXT(query,true),
            rayQueryGetIntersectionObjectToWorldEXT(query,true),direction,n,color);
    vec3 hit = origin + direction * rayQueryGetIntersectionTEXT(query,true);
    vec3 incoming = gatherDDGI(hit,n,lighting.lumenite1.xyz,lighting.lumenite1.w,ivec3(lighting.lumenite2.xyz),lighting.lumenite3.w > 0.5) * lighting.lumenite0.y;
    vec3 sun = normalize(lighting.sunDir.xyz);
    float cosine = max(0.0,dot(n,sun));
    if (cosine > 0.0) {
        rayQueryInitializeEXT(query,reflectionScene,gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT,255,hit+n*0.005,0.001,sun,lighting.lumenite0.z);
        while (rayQueryProceedEXT(query)) {}
        if (rayQueryGetIntersectionTypeEXT(query,true) == gl_RayQueryCommittedIntersectionNoneEXT)
            incoming += lighting.sunColor.rgb * (lighting.sunColor.w*cosine/3.14159265);
    }
    incident = mix(color*incoming,incident,smoothstep(0.15,0.8,roughness));
    return true;
}
#endif

float fogSunVisibility(vec3 point) {
    if (lighting.params.y < 0.5) return 1.0;
    float viewDepth = dot(point - lighting.camPos.xyz, lighting.camForward.xyz);
    for (int i = 0; i < int(lighting.shadowParams.y); ++i) {
        if (viewDepth >= lighting.cascadeSplits[i]) continue;
        vec4 sc = lighting.cascadeViewProj[i] * vec4(point, 1.0);
        vec3 p = sc.xyz / sc.w;
        if (any(greaterThan(abs(p.xy), vec2(1))) || p.z < 0.0 || p.z > 1.0) return 1.0;
        float blocker = textureLod(shadowMap, vec3(p.xy * 0.5 + 0.5, i), 0.0).r;
        return step(p.z - lighting.shadowParams.z, blocker);
    }
    return 1.0;
}

vec3 applyVolumetricFog(vec3 radiance, vec3 endPoint) {
    if (lighting.fogColorDensity.w <= 0.0) return radiance;
    vec3 ray = endPoint - lighting.camPos.xyz;
    float distanceToEnd = length(ray);
    if (distanceToEnd < 1e-5) return radiance;
    vec3 direction = ray / distanceToEnd;
    int steps = clamp(int(lighting.volumeSampling.x), 4, 64);
    float ds = min(distanceToEnd, max(0.0, lighting.fogLayer.w)) / float(steps);
    float g = clamp(lighting.fogLayer.z, -0.9, 0.9);
    float mu = clamp(dot(direction, lighting.sunDir.xyz), -1.0, 1.0);
    float phase = (1.0-g*g) / (12.56637 * pow(1.0 + g*g - 2.0*g*mu, 1.5));
    vec3 sun = lighting.sunColor.rgb * lighting.sunColor.w * phase;
    vec3 ambient = lighting.skyHorizon.rgb * lighting.skyHorizon.w;
    vec3 scatter = vec3(0.0);
    float transmittance = 1.0;
    for (int i = 0; i < steps; ++i) {
        vec3 point = lighting.camPos.xyz + direction * ((float(i) + 0.5) * ds);
        float height = max(point.y - lighting.fogLayer.x, 0.0);
        float density = lighting.fogColorDensity.w * exp(-max(lighting.fogLayer.y, 0.0) * height);
        float transmission = exp(-density * ds);
        scatter += transmittance * (1.0 - transmission) * (ambient + sun * fogSunVisibility(point));
        transmittance *= transmission;
        if (transmittance < 0.001) break;
    }
    return radiance * transmittance + scatter * clamp(lighting.fogColorDensity.rgb, 0.0, 1.0);
}

const uint kShadingUnlit = 1u;

layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

// ---- Main ------------------------------------------------------------------

// Inverse of the composite's sRGB encode (exact piecewise curve), used so
// data channels show their raw value on screen.
vec3 SRGBToLinearApprox(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c / 12.92;
    vec3 hi = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(lo, hi, step(vec3(0.04045), c));
}

void main() {
    // Sample G-Buffer
    vec4  baseData  = texture(gAlbedo, vUV);
    vec3  albedo    = baseData.rgb;
    uint  shading   = uint(baseData.a * 255.0 + 0.5);
    vec4  normalR   = texture(gNormal, vUV);
    vec4  matData   = texture(gMaterial, vUV);
    vec3  emissive  = texture(gEmissive, vUV).rgb;
    float depth     = texture(gDepth, vUV).r;

    // Decode normal from [0,1] → [-1,1]
    vec3 N = normalize(normalR.rgb * 2.0 - 1.0);
    float roughness = clamp(normalR.a, 0.04, 1.0);
    float metallic  = clamp(matData.r, 0.0, 1.0);
    float specular  = clamp(matData.g, 0.0, 1.0);
    float ao        = clamp(matData.b, 0.0, 1.0);
    // Modulate ambient by screen-space AO when SSAO is enabled (skyLight.w flag),
    // combined multiplicatively with the material AO (see Ssao::CombineAmbientOcclusion).
    if (lighting.skyLight.w > 0.5) ao *= clamp(texture(gSsao, vUV).r, 0.0, 1.0);

    // ---- View modes (editor viewport) ----
    // Visualizations output linear values that the composite pass encodes to
    // sRGB without exposure or tone mapping; data channels (normal,
    // roughness, metallic) are pre-linearized so they display as raw values.
    int viewMode = int(lighting.skyLight.z + 0.5);
    if ((viewMode >= 3 && viewMode <= 6) || viewMode == 1) {
        if (depth >= 1.0) {
            outColor = vec4(vec3(0.0), 1.0);
            return;
        }
        vec3 v;
        if (viewMode == 1 || viewMode == 3) v = albedo;                       // linear color
        else if (viewMode == 4) v = SRGBToLinearApprox(N * 0.5 + 0.5);
        else if (viewMode == 5) v = SRGBToLinearApprox(vec3(roughness));
        else                    v = SRGBToLinearApprox(vec3(metallic));
        outColor = vec4(v, 1.0);
        return;
    }
    if (viewMode == 2) {
        // Lighting Only: every surface becomes a neutral rough dielectric;
        // unlit and emissive contributions are not lighting.
        albedo = vec3(0.5);
        metallic = 0.0;
        specular = 0.5;
        emissive = vec3(0.0);
        shading = 0u;
    }

    // The material renderer uses the HDR environment. The main editor renderer
    // keeps its procedural atmosphere background.
    // Background = untouched depth (cleared to exactly 1.0). A threshold like
    // 0.9999 misclassifies far geometry (~400+ units with near=0.1) as sky.
    if (depth >= 1.0) {
        if (lighting.params.w > 0.5) {
            vec3 worldPos = ReconstructWorldPos(vUV, depth);
            vec3 viewDirection = normalize(worldPos - lighting.camPos.xyz);
            // Linear HDR radiance; the post chain exposes + tone-maps it.
            outColor = vec4(SampleEnvironmentLod(viewDirection, lighting.params.w - 1.0), 1.0);
        } else if (lighting.atmo.ozoneSky.y > 0.0) {
            vec3 worldPos = ReconstructWorldPos(vUV, depth);
            outColor = vec4(RenderSkyRadiance(worldPos, lighting.camPos.xyz, lighting.atmo), 1.0);
        } else {
            // Neutral dark backdrop (linear; ~0.07 after tone map + gamma).
            outColor = vec4(0.006, 0.007, 0.010, 1.0);
        }
        if (viewMode <= 2) outColor.rgb = applyVolumetricFog(outColor.rgb, ReconstructWorldPos(vUV, depth));
        return;
    }

    // Unlit shading model: the base color plus emissive, no lighting.
    if (shading == kShadingUnlit) {
        outColor = vec4(applyVolumetricFog(albedo + emissive, ReconstructWorldPos(vUV, depth)), 1.0);
        return;
    }

    vec3 worldPos = ReconstructWorldPos(vUV, depth);
    vec3 V = normalize(lighting.camPos.xyz - worldPos);

    LumaShading shadingData;
    shadingData.model = shading;
    shadingData.custom = texture(gCustom, vUV);
    vec3 lit = LumaSurfaceLighting(worldPos, N, V, albedo, metallic, specular, roughness, ao, shadingData);

    // ---- Lumenite Global Illumination (Probe Volume + Screen-Space Bounce) ----
    vec3 indirectGI = vec3(0.0);
    vec3 probeIrr = vec3(0.0);
    float probeCov = 0.0;
    vec3 ssgiBounce = vec3(0.0);
    bool giEnabled = lighting.lumenite0.x > 0.5;
    uint dimX = uint(max(lighting.lumenite2.x, 0.0) + 0.5);
    uint dimY = uint(max(lighting.lumenite2.y, 0.0) + 0.5);
    uint dimZ = uint(max(lighting.lumenite2.z, 0.0) + 0.5);

    if (giEnabled || viewMode >= 7) {
        // 1. Normal-biased Trilinear Probe Volume sampling with backface anti-leaking
        if (lighting.lumenite0.x > 1.5) {
            ivec3 dims = ivec3(dimX,dimY,dimZ);
            vec3 grid = (worldPos-lighting.lumenite1.xyz)/lighting.lumenite1.w;
            probeCov = all(greaterThanEqual(grid,vec3(-0.5))) && all(lessThan(grid,vec3(dims)-0.5)) ? 1.0 : 0.0;
            if (lighting.lumenite0.x > 2.5) {
                // Per-pixel RT final gather replaces the cache lookup at the
                // primary surface (the cache still lights its secondary hits).
                vec3 gathered = texelFetch(gFinalGather, ivec2(gl_FragCoord.xy), 0).rgb;
                probeIrr = any(isnan(gathered)) || any(isinf(gathered)) ? vec3(0.0) : max(gathered, vec3(0.0));
            } else {
                probeIrr = gatherDDGI(worldPos,N,lighting.lumenite1.xyz,lighting.lumenite1.w,dims,lighting.lumenite3.w > 0.5);
            }
        } else if (dimX > 0u && dimY > 0u && dimZ > 0u) {
            float spacing = max(lighting.lumenite1.w, 0.1);
            vec3 samplePos = worldPos + N * (spacing * 0.25);
            vec3 rel = (samplePos - lighting.lumenite1.xyz) / spacing;
            vec3 maxCoord = vec3(float(dimX - 1u), float(dimY - 1u), float(dimZ - 1u));
            vec3 inside = step(vec3(0.0), rel) * step(rel, maxCoord);
            probeCov = inside.x * inside.y * inside.z;
            vec3 c = clamp(rel, vec3(0.0), maxCoord);
            uvec3 i0 = uvec3(floor(c));
            uvec3 i1 = min(i0 + uvec3(1u), uvec3(dimX - 1u, dimY - 1u, dimZ - 1u));
            vec3 f = c - vec3(i0);
            vec3 sumP = vec3(0.0);
            float wSum = 0.0;
            for (uint dz = 0u; dz <= 1u; ++dz) {
                float wz = (dz == 1u) ? f.z : (1.0 - f.z);
                uint z = (dz == 1u) ? i1.z : i0.z;
                for (uint dy = 0u; dy <= 1u; ++dy) {
                    float wy = (dy == 1u) ? f.y : (1.0 - f.y);
                    uint y = (dy == 1u) ? i1.y : i0.y;
                    for (uint dx = 0u; dx <= 1u; ++dx) {
                        float wx = (dx == 1u) ? f.x : (1.0 - f.x);
                        uint x = (dx == 1u) ? i1.x : i0.x;
                        uint idx = (z * dimY + y) * dimX + x;
                        vec4 pr = lumeniteProbes.probes[idx];
                        if (pr.a > 0.5) {
                            vec3 probePos = lighting.lumenite1.xyz + vec3(float(x), float(y), float(z)) * spacing;
                            vec3 toProbe = probePos - worldPos;
                            float pDist = length(toProbe);
                            float vis = (pDist > 1e-4) ? smoothstep(-0.2, 0.35, dot(toProbe / pDist, N)) : 1.0;
                            float w = wx * wy * wz * max(vis, 0.05);
                            sumP += pr.rgb * w;
                            wSum += w;
                        }
                    }
                }
            }
            if (wSum > 1e-4) probeIrr = sumP / wSum;
        }

        // 2. Multi-step horizon-aware SSGI with sunlit + emissive color bleeding
        float giScale = clamp(lighting.lumenite3.y, 0.25, 1.0);
        int ssgiDirs = int(mix(4.0, (int(lighting.lumenite2.w + 0.5) >= 3) ? 8.0 : 6.0, giScale));
        int ssgiSteps = int(mix(1.0, (int(lighting.lumenite2.w + 0.5) >= 2) ? 3.0 : 2.0, giScale));
        float maxRadiusUV = clamp(0.085 / max(length(worldPos - lighting.camPos.xyz) * 0.12, 0.35), 0.02, 0.12);
        float noise = fract(sin(dot(vUV, vec2(12.9898, 78.233))) * 43758.5453);
        vec3 sunDirN = normalize(lighting.sunDir.xyz);
        vec3 sunRad = lighting.sunColor.rgb * lighting.sunColor.w;
        vec3 skyRad = lighting.skyHorizon.rgb * (lighting.skyHorizon.w * 0.25);
        float maxTrace = max(min(lighting.lumenite0.z, lighting.volumeSampling.y), 1.0);

        for (int s = 0; lighting.lumenite0.x < 1.5 && s < ssgiDirs; ++s) {
            float ang = (float(s) + noise) * (6.2831853 / float(ssgiDirs));
            vec2 dirUV = vec2(cos(ang), sin(ang));
            float maxSinH = -0.25;
            for (int st = 1; st <= ssgiSteps; ++st) {
                float frac = (float(st) - 0.35) / float(ssgiSteps);
                vec2 sUV = vUV + dirUV * (maxRadiusUV * frac);
                if (any(lessThan(sUV, vec2(0.002))) || any(greaterThan(sUV, vec2(0.998)))) break;
                float sDepth = texture(gDepth, sUV).r;
                if (sDepth >= 1.0) continue;
                vec3 sPos = ReconstructWorldPos(sUV, sDepth);
                vec3 delta = sPos - worldPos;
                float dist = length(delta);
                if (dist < 0.03 || dist > maxTrace) continue;
                vec3 L = delta / dist;
                float sinH = dot(N, L);
                if (sinH <= maxSinH) continue;  // occluded by closer horizon sample
                maxSinH = sinH;
                vec3 sN = normalize(texture(gNormal, sUV).rgb * 2.0 - 1.0);
                float backFace = max(dot(sN, -L), 0.0);
                vec3 sAlbedo = texture(gAlbedo, sUV).rgb;
                vec3 sEmissive = texture(gEmissive, sUV).rgb * lighting.lumenite0.w;
                float sSun = max(dot(sN, sunDirN), 0.0);
                vec3 sLit = sAlbedo * (sunRad * (sSun * 0.35) + skyRad + probeIrr * 0.5) + sEmissive;
                float atten = 1.0 / (1.0 + dist * dist * 0.25);
                ssgiBounce += sLit * sinH * (0.2 + 0.8 * backFace) * atten;
            }
        }
        ssgiBounce /= float(ssgiDirs);

        vec3 totalIrr = (probeIrr + (lighting.lumenite0.x > 1.5 ? vec3(0) : ssgiBounce)) * lighting.lumenite0.y;
        float giAO = mix(1.0, ao, 0.75);
        vec3 diffuseGI = totalIrr * albedo * giAO * (1.0 - metallic);
        vec3 specTint = mix(vec3(0.04), albedo, metallic);
        vec3 specGI = totalIrr * specTint * (1.0 - roughness * 0.75) * giAO * 0.35 * lighting.lumenite3.x;
        indirectGI = diffuseGI + specGI;
    }

    if (viewMode == 7) {
        outColor = vec4(max(indirectGI, vec3(0.0)), 1.0);
        return;
    } else if (viewMode == 8) {
        outColor = vec4(mix(vec3(0.6, 0.08, 0.08), vec3(0.08, 0.75, 0.2), probeCov), 1.0);
        return;
    } else if (viewMode == 9) {
        outColor = vec4(max(probeIrr, vec3(0.0)), 1.0);
        return;
    } else if (viewMode == 10) {
        vec3 cell = fract((worldPos - lighting.lumenite1.xyz) / max(lighting.lumenite1.w, 0.1));
        float gridLine = step(0.92, max(max(cell.x, cell.y), cell.z));
        outColor = vec4(mix(vec3(0.04, 0.12, 0.25) * probeCov, vec3(0.2, 0.9, 1.0), gridLine * probeCov), 1.0);
        return;
    } else if (viewMode == 11) {
        outColor = vec4(clamp(ssgiBounce * 2.0 + probeIrr * 0.3, vec3(0.0), vec3(1.0)), 1.0);
        return;
    } else if (viewMode == 12) {
        float cost = clamp(float(dimX * dimY * dimZ) / 4096.0, 0.0, 1.0);
        outColor = vec4(mix(vec3(0.1, 0.8, 0.2), vec3(0.95, 0.2, 0.1), cost), 1.0);
        return;
    }

    // ---- Compose ----
    // Scene-referred linear HDR radiance. Exposure, bloom, tone mapping and
    // the sRGB transfer all happen in the post chain (bloom_composite.frag),
    // so highlights keep their full range for bloom to work with.
    // Material AO darkens only the ambient (sky light) term, as in Unreal;
    // emissive adds on top of the lit result.
    vec3 color = applyVolumetricFog(lit + indirectGI + emissive, worldPos);
    outColor = vec4(max(color, vec3(0.0)), 1.0);
}

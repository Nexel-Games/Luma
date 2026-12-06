// Helper functions called by generated material code (Luma::MaterialCompiler).
//
// Included by the material pass templates after material_params.glsl and
// material_frame.glsl, which provide:
//   MaterialParameters P   (global) worldPos, worldPosNoOffset, worldNormal,
//                          worldTangent, worldBitangent, pixelNormal,
//                          texcoords[8], vertexColor, cameraVector, screenUV,
//                          pixelPos, pixelDepth, objectPos, objectRadius,
//                          objectBounds, localToWorld, worldToLocal
//   MaterialViewMatrix(), MaterialTime(), ...
//   MSample2DGrad(slot, uv, ddx, ddy), MTexSize(slot)

#ifndef LUMA_MATERIAL_FUNCTIONS_GLSL
#define LUMA_MATERIAL_FUNCTIONS_GLSL

// --- Math -------------------------------------------------------------------

// HLSL/Unreal fmod: the result has the sign of a (GLSL mod uses floor).
float LumaFmod(float a, float b) { return a - b * trunc(a / b); }
vec2 LumaFmod(vec2 a, vec2 b) { return a - b * trunc(a / b); }
vec3 LumaFmod(vec3 a, vec3 b) { return a - b * trunc(a / b); }
vec4 LumaFmod(vec4 a, vec4 b) { return a - b * trunc(a / b); }

// --- Coordinates ----------------------------------------------------------------

// Un-mirrors UVs of mirrored geometry halves (triangle wave over [0, 2]).
vec2 LumaUnMirror(vec2 uv, bvec2 axes) {
    vec2 folded = 1.0 - abs(1.0 - 2.0 * fract(uv * 0.5));
    return vec2(axes.x ? folded.x : uv.x, axes.y ? folded.y : uv.y);
}

// Rotates `uv` around `center` by time * speed radians.
vec2 LumaRotator(vec2 uv, float time, vec2 center, float speed) {
    float a = time * speed;
    float s = sin(a), c = cos(a);
    vec2 d = uv - center;
    return center + vec2(d.x * c - d.y * s, d.x * s + d.y * c);
}

// --- Landscape ------------------------------------------------------------------

// World-aligned layer UVs over the landscape's X/Z plane (Landscape Layer Coords).
vec2 LumaLandscapeCoords(vec2 xz, float scale, float rotationDeg, vec2 pan) {
    vec2 uv = xz / max(scale, 1e-4);
    float a = radians(rotationDeg);
    float s = sin(a), c = cos(a);
    return vec2(uv.x * c - uv.y * s, uv.x * s + uv.y * c) + pan;
}

// 1 inside [lo, hi], fading over `blend` centred on each edge.
float LumaLandscapeBand(float v, float lo, float hi, float blend) {
    float b = max(blend, 1e-4) * 0.5;
    return smoothstep(lo - b, lo + b, v) * (1.0 - smoothstep(hi - b, hi + b, v));
}

// --- Biome mask -----------------------------------------------------------------
// Value-noise region mask for biome masking (no derivatives, so it compiles in
// every stage). Large, organic regions with soft borders.
float LumaHash2(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float LumaValueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = LumaHash2(i);
    float b = LumaHash2(i + vec2(1.0, 0.0));
    float c = LumaHash2(i + vec2(0.0, 1.0));
    float d = LumaHash2(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}
// Biome weight in [0, 1] across the landscape: 3-octave value noise of world
// X/Z at `scale` metres per region, with `contrast` sharpening the border.
float LumaLandscapeBiomeMask(vec2 xz, float scale, float contrast) {
    vec2 p = xz / max(scale, 1e-3);
    float n = LumaValueNoise(p) * 0.6 + LumaValueNoise(p * 2.03 + 7.1) * 0.3 +
              LumaValueNoise(p * 4.07 + 3.3) * 0.1;
    return clamp((n - 0.5) * max(contrast, 1e-3) + 0.5, 0.0, 1.0);
}

// Approximate surface curvature from the world normal's variation across the
// surface: > 0 on convex ridges/edges, < 0 in concave valleys/crevices, ~0 on
// flats, normalised to roughly [-1, 1]. Uses screen-space derivatives, so it is
// only meaningful in the pixel stage (0 elsewhere); being view-space it is an
// approximation of true height-field curvature, enough to place wear and silt.
float LumaLandscapeCurvature() {
#ifdef LUMA_STAGE_PIXEL
    vec3 n = normalize(P.worldNormal);
    vec3 dnx = dFdx(n), dny = dFdy(n);
    vec3 dpx = dFdx(P.worldPos), dpy = dFdy(P.worldPos);
    float k = dot(dnx, dpx) / max(dot(dpx, dpx), 1e-8) + dot(dny, dpy) / max(dot(dpy, dpy), 1e-8);
    return clamp(-k * 8.0, -1.0, 1.0);
#else
    return 0.0;
#endif
}

// Coverage of one auto layer: rules are (min, max, blend, enabled) over height,
// slope and curvature. A layer with no enabled rule covers nothing.
float LumaLandscapeCoverage(float height, float slopeDeg, float curv, vec4 heightRule, vec4 slopeRule,
                            vec4 curvRule) {
    if (heightRule.w < 0.5 && slopeRule.w < 0.5 && curvRule.w < 0.5) return 0.0;
    float c = 1.0;
    if (heightRule.w >= 0.5) c *= LumaLandscapeBand(height, heightRule.x, heightRule.y, heightRule.z);
    if (slopeRule.w >= 0.5) c *= LumaLandscapeBand(slopeDeg, slopeRule.x, slopeRule.y, slopeRule.z);
    if (curvRule.w >= 0.5) c *= LumaLandscapeBand(curv, curvRule.x, curvRule.y, curvRule.z);
    return c;
}

// Weights of layers 0..3 (x..w, summing to 1): layers 1..3 cover the ones
// below them in order; layer 0 is the base that fills whatever is left.
vec4 LumaLandscapeAutoWeights(float height, vec3 normal, vec4 h1, vec4 s1, vec4 cv1, vec4 h2, vec4 s2,
                              vec4 cv2, vec4 h3, vec4 s3, vec4 cv3) {
    float slopeDeg = degrees(acos(clamp(normalize(normal).y, -1.0, 1.0)));
    float curv = LumaLandscapeCurvature();
    float c1 = LumaLandscapeCoverage(height, slopeDeg, curv, h1, s1, cv1);
    float c2 = LumaLandscapeCoverage(height, slopeDeg, curv, h2, s2, cv2);
    float c3 = LumaLandscapeCoverage(height, slopeDeg, curv, h3, s3, cv3);
    float w3 = c3;
    float w2 = c2 * (1.0 - c3);
    float w1 = c1 * (1.0 - c2) * (1.0 - c3);
    float w0 = max(1.0 - w1 - w2 - w3, 0.0);
    return vec4(w0, w1, w2, w3);
}

// Height-based blend of the four auto weights: each layer's coverage is biased
// by its own height (its height map value, or base-colour luminance), so the
// taller texture wins in the transition and the boundary interlocks instead of
// cross-fading linearly. `width` is the transition band (smaller = sharper).
// c0..c3 are the layers' height sources (rgb; luminance is taken).
vec4 LumaLandscapeHeightBlend(vec4 w, vec3 c0, vec3 c1, vec3 c2, vec3 c3, float width) {
    const vec3 kLum = vec3(0.299, 0.587, 0.114);
    vec4 d = w + vec4(dot(c0, kLum), dot(c1, kLum), dot(c2, kLum), dot(c3, kLum));
    // Only layers with coverage compete (a zero-weight layer stays out).
    d *= step(1e-4, w);
    float m = max(max(d.x, d.y), max(d.z, d.w)) - max(width, 1e-3);
    vec4 b = max(d - vec4(m), vec4(0.0)) * step(1e-4, w);
    float t = b.x + b.y + b.z + b.w;
    return t > 1e-4 ? b / t : w;
}

// Triplanar blend weights from the surface normal (sharpness biases toward the
// dominant axis so the three projections overlap less).
vec3 LumaTriplanarWeights(vec3 wn, float sharpness) {
    vec3 w = pow(abs(normalize(wn)), vec3(max(sharpness, 1.0)));
    return w / max(w.x + w.y + w.z, 1e-4);
}

// Implicit-derivative sampling exists only in the pixel stage; elsewhere sample
// MIP 0 so the helper still compiles into the vertex shader.
#ifdef LUMA_STAGE_PIXEL
#define LUMA_TRI_SAMPLE(slot, uv) MSample2D(slot, uv)
#else
#define LUMA_TRI_SAMPLE(slot, uv) MSample2DLevel(slot, uv, 0.0)
#endif

// Triplanar colour at one tiling (invScale = 1/tiling), blended by the weights.
vec3 LumaTriplanarAt(uint slot, vec3 wp, vec3 bw, float invScale) {
    vec3 cx = LUMA_TRI_SAMPLE(slot, wp.zy * invScale).rgb;
    vec3 cy = LUMA_TRI_SAMPLE(slot, wp.xz * invScale).rgb;
    vec3 cz = LUMA_TRI_SAMPLE(slot, wp.xy * invScale).rgb;
    return cx * bw.x + cy * bw.y + cz * bw.z;
}

// World-space triplanar colour (no UV stretching on steep slopes). When
// macroScale > 1, the result cross-fades toward a larger ("macro") tiling with
// camera distance, so the texture's obvious repeat is hidden in the distance.
vec3 LumaTriplanar(uint slot, vec3 wp, vec3 wn, float invScale, float sharpness, float macroScale,
                   float fadeDist) {
    vec3 bw = LumaTriplanarWeights(wn, sharpness);
    vec3 near = LumaTriplanarAt(slot, wp, bw, invScale);
    if (macroScale <= 1.0001) return near;
    vec3 far = LumaTriplanarAt(slot, wp, bw, invScale / macroScale);
    float d = length(wp - MaterialCameraPosition());
    return mix(near, far, smoothstep(fadeDist * 0.25, max(fadeDist, 1.0), d));
}

// Flat world X/Z planar colour with optional distance macro tiling (same
// cross-fade as triplanar, without the three-axis blend). Pairs with the
// landscape's world-aligned tangent basis, so it matches Landscape Layer Coords.
vec3 LumaPlanar(uint slot, vec3 wp, float invScale, float macroScale, float fadeDist) {
    vec3 near = LUMA_TRI_SAMPLE(slot, wp.xz * invScale).rgb;
    if (macroScale <= 1.0001) return near;
    vec3 far = LUMA_TRI_SAMPLE(slot, wp.xz * (invScale / macroScale)).rgb;
    float d = length(wp - MaterialCameraPosition());
    return mix(near, far, smoothstep(fadeDist * 0.25, max(fadeDist, 1.0), d));
}

// Flat world X/Z planar normal map: the X/Z projection's tangent basis is the
// landscape's own, so the tangent-space normal feeds the Normal output directly.
vec3 LumaPlanarNormal(uint slot, vec3 wp, float invScale) {
    return MUnpackNormal(LUMA_TRI_SAMPLE(slot, wp.xz * invScale)).xyz;
}

// Triplanar normal map (whiteout blend): each plane's tangent normal perturbs
// the geometric normal in world space; the result is returned in the pixel's
// tangent basis so it feeds the Normal output like an ordinary normal sample.
vec3 LumaTriplanarNormal(uint slot, vec3 wp, vec3 wn, float invScale, float sharpness) {
    vec3 bw = LumaTriplanarWeights(wn, sharpness);
    vec3 nx = MUnpackNormal(LUMA_TRI_SAMPLE(slot, wp.zy * invScale)).xyz;
    vec3 ny = MUnpackNormal(LUMA_TRI_SAMPLE(slot, wp.xz * invScale)).xyz;
    vec3 nz = MUnpackNormal(LUMA_TRI_SAMPLE(slot, wp.xy * invScale)).xyz;
    vec3 n = normalize(wn);
    // Each sample's tangent XY perturbs the two axes in its projection plane.
    vec3 worldN = normalize(n + vec3(0.0, nx.y, nx.x) * bw.x + vec3(ny.x, 0.0, ny.y) * bw.y +
                            vec3(nz.x, nz.y, 0.0) * bw.z);
    return vec3(dot(worldN, P.worldTangent), dot(worldN, P.worldBitangent), dot(worldN, n));
}

// --- Landscape surface cache sampling -------------------------------------------
// Terrain world height (and a validity flag) at a world XZ, from the landscape
// height cache texture. `origin` is the cache's world min corner (XZ), `invSize`
// = 1 / world extent (so uv spans [0,1] across the landscape), `base`/`range`
// decode the stored [0,1] height: worldY = base + stored * range. validity is 0
// outside the landscape footprint. Returns (height, validity).
vec2 LumaLandscapeHeightSample(uint slot, vec2 worldXZ, vec2 origin, vec2 invSize, float base,
                               float range) {
    vec2 uv = (worldXZ - origin) * invSize;
    float valid = (all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0)))) ? 1.0 : 0.0;
    float stored = MSample2DLevel(slot, clamp(uv, 0.0, 1.0), 0.0).r;
    return vec2(base + stored * range, valid);
}

// World-space terrain surface normal at a world XZ, from central differences on
// the landscape height cache. `cell` is the world distance between the samples
// used (larger = smoother). Lets an asset evaluate the terrain's own slope so it
// blends toward the right landscape layer (dirt on flats, rock on cliffs).
vec3 LumaLandscapeTerrainNormal(uint slot, vec2 worldXZ, vec2 origin, vec2 invSize, float range,
                                float cell) {
    vec2 uv = (worldXZ - origin) * invSize;
    vec2 d = invSize * max(cell, 1e-3);
    float hL = MSample2DLevel(slot, clamp(uv - vec2(d.x, 0.0), 0.0, 1.0), 0.0).r * range;
    float hR = MSample2DLevel(slot, clamp(uv + vec2(d.x, 0.0), 0.0, 1.0), 0.0).r * range;
    float hD = MSample2DLevel(slot, clamp(uv - vec2(0.0, d.y), 0.0, 1.0), 0.0).r * range;
    float hU = MSample2DLevel(slot, clamp(uv + vec2(0.0, d.y), 0.0, 1.0), 0.0).r * range;
    return normalize(vec3(hL - hR, 2.0 * max(cell, 1e-3), hD - hU));
}

// --- Landscape asset blending ---------------------------------------------------
// Contact mask for blending an environmental asset (rock, root, wall) into the
// landscape where it meets the ground: 1 at the terrain surface, fading to 0
// over `dist` metres of vertical gap. `falloff` shapes the fade (higher = tighter
// to the ground), `strength` scales the maximum blend, `validity` gates it to
// where terrain data exists (0 off the landscape). Y-up world convention.
float LumaLandscapeContactMask(float terrainHeight, float validity, float dist, float falloff,
                               float strength) {
    float gap = abs(P.worldPos.y - terrainHeight);
    float m = 1.0 - smoothstep(0.0, max(dist, 1e-4), gap);
    m = pow(clamp(m, 0.0, 1.0), max(falloff, 1e-3));
    return clamp(m * strength * clamp(validity, 0.0, 1.0), 0.0, 1.0);
}

// Blend an asset attribute (base colour, roughness, …) toward the landscape's by
// the contact mask.
vec3 LumaLandscapeAssetBlend(vec3 asset, vec3 terrain, float mask) {
    return mix(asset, terrain, clamp(mask, 0.0, 1.0));
}

// Blend an asset's normal toward the landscape surface normal (both must already
// be in the same space — the material feeds tangent-space normals). `strength`
// scales how much the terrain normal takes over within the contact band.
vec3 LumaLandscapeNormalBlend(vec3 assetN, vec3 terrainN, float mask, float strength) {
    return normalize(mix(assetN, terrainN, clamp(mask * strength, 0.0, 1.0)));
}

// --- Shading helpers ----------------------------------------------------------

// Schlick Fresnel on dot(N, V): 1 at grazing angles, `baseReflect` facing.
float LumaFresnel(float exponent, float baseReflect, vec3 normal, vec3 toCamera) {
    float ndv = clamp(dot(normalize(normal), normalize(toCamera)), 0.0, 1.0);
    float k = pow(1.0 - ndv, max(exponent, 0.0));
    return k + baseReflect * (1.0 - k);
}

// Reoriented normal mapping: `detail` layered onto `base` (both tangent space).
vec3 LumaBlendAngleCorrectedNormals(vec3 base, vec3 detail) {
    vec3 t = base + vec3(0.0, 0.0, 1.0);
    vec3 u = detail * vec3(-1.0, -1.0, 1.0);
    return normalize(t * dot(t, u) / max(t.z, 1e-5) - u);
}

// The surface -> camera direction in tangent space.
vec3 LumaViewTangent() {
    vec3 v = normalize(P.cameraVector);
    return vec3(dot(v, P.worldTangent), dot(v, P.worldBitangent), dot(v, P.worldNormal));
}

// Cheap parallax: shifts UVs along the view by (height - plane) * ratio.
vec2 LumaBumpOffset(vec2 uv, float height, float ratio, float referencePlane) {
    vec3 v = LumaViewTangent();
    // UV v grows down the image while tangent-space y is image up.
    return uv + vec2(v.x, -v.y) * ((height - referencePlane) * ratio);
}

float LumaHeightSample(uint slot, vec2 uv, vec2 dx, vec2 dy, int channel) {
    vec4 t = MSample2DGrad(slot, uv, dx, dy);
    return channel == 1 ? t.g : channel == 2 ? t.b : channel == 3 ? t.a : t.r;
}

// Parallax occlusion mapping: ray-marches the height field (1 = surface,
// 0 = deepest) in tangent space. xy = displaced UVs, z = depth below the
// surface in world units (for Pixel Depth Offset).
#ifdef LUMA_STAGE_PIXEL  // screen-space derivatives: pixel stage only

vec3 LumaParallaxOcclusion(uint slot, vec2 uv, float ratio, float minSteps, float maxSteps, int channel) {
    vec3 viewTS = LumaViewTangent();
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    float steps = clamp(mix(maxSteps, minSteps, clamp(abs(viewTS.z), 0.0, 1.0)), 1.0, 256.0);
    int count = int(steps);
    float layer = 1.0 / steps;
    vec2 shift = vec2(viewTS.x, -viewTS.y) / max(viewTS.z, 0.15) * ratio;
    vec2 delta = shift / steps;
    vec2 cur = uv;
    float depth = 0.0;
    float mapDepth = 1.0 - LumaHeightSample(slot, cur, dx, dy, channel);
    for (int i = 0; i < count && depth < mapDepth; ++i) {
        cur -= delta;
        depth += layer;
        mapDepth = 1.0 - LumaHeightSample(slot, cur, dx, dy, channel);
    }
    // Interpolate between the last two layers for a smooth intersection.
    vec2 prev = cur + delta;
    float after = mapDepth - depth;
    float before = (1.0 - LumaHeightSample(slot, prev, dx, dy, channel)) - (depth - layer);
    float w = clamp(after / (after - before), 0.0, 1.0);
    vec2 hit = mix(cur, prev, w);
    float hitDepth = mix(depth, depth - layer, w);
    return vec3(hit, hitDepth * ratio / max(abs(viewTS.z), 0.15));
}

// Tangent-space normal from a height texture's per-texel slope, independent
// of world scale and UV tiling (screen derivatives + chain rule).
vec3 LumaNormalFromHeight(uint slot, vec2 uv, float intensity) {
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    float h = LumaHeightSample(slot, uv, dx, dy, 0);
    vec2 texel = uv * MTexSize(slot);
    vec2 dpx = dFdx(texel), dpy = dFdy(texel);
    float dhx = dFdx(h), dhy = dFdy(h);
    float det = dpx.x * dpy.y - dpx.y * dpy.x;
    if (abs(det) < 1e-8) return vec3(0.0, 0.0, 1.0);
    vec2 g = vec2(dhx * dpy.y - dhy * dpx.y, dpx.x * dhy - dpy.x * dhx) / det * intensity;
    return normalize(vec3(-g.x, g.y, 1.0));
}

#endif  // LUMA_STAGE_PIXEL

// --- Space transforms ------------------------------------------------------------

// Directions. Spaces: 0 Tangent, 1 Local, 2 World, 3 View.
vec3 LumaToWorldVector(vec3 v, int space) {
    if (space == 0) return v.x * P.worldTangent + v.y * P.worldBitangent + v.z * P.worldNormal;
    if (space == 1) return mat3(P.localToWorld) * v;
    if (space == 3) return transpose(mat3(MaterialViewMatrix())) * v;
    return v;
}

vec3 LumaFromWorldVector(vec3 v, int space) {
    if (space == 0) return vec3(dot(v, P.worldTangent), dot(v, P.worldBitangent), dot(v, P.worldNormal));
    if (space == 1) return mat3(P.worldToLocal) * v;
    if (space == 3) return mat3(MaterialViewMatrix()) * v;
    return v;
}

vec3 LumaTransformVector(vec3 v, int source, int destination) {
    return LumaFromWorldVector(LumaToWorldVector(v, source), destination);
}

// Positions. Spaces: 0 Local, 1 World, 2 View.
vec3 LumaTransformPosition(vec3 p, int source, int destination) {
    vec3 world = p;
    if (source == 0) world = (P.localToWorld * vec4(p, 1.0)).xyz;
    if (source == 2) world = (inverse(MaterialViewMatrix()) * vec4(p, 1.0)).xyz;
    if (destination == 0) return (P.worldToLocal * vec4(world, 1.0)).xyz;
    if (destination == 2) return (MaterialViewMatrix() * vec4(world, 1.0)).xyz;
    return world;
}

#endif  // LUMA_MATERIAL_FUNCTIONS_GLSL

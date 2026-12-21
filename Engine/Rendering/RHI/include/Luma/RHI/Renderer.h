#pragma once

#include <array>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/RHI/MaterialGpuDesc.h"
#include "Luma/RHI/MeshData.h"

// Rendering Hardware Interface (RHI): the abstract surface the engine renders
// through. Concrete backends (VulkanRenderer today; D3D12/Metal later) implement
// this, keeping graphics-API types out of the rest of the engine.

namespace Luma {

namespace Renderer2 { struct DeferredSceneView; }

struct ClearColor {
    f32 r = 0.0f;
    f32 g = 0.0f;
    f32 b = 0.0f;
    f32 a = 1.0f;
};

// Swapchain presentation. FIFO waits for vertical blank (VSync, never tears,
// always supported); Mailbox replaces the queued image (no tearing, uncapped
// when the GPU is faster than the display); Immediate presents at once (may
// tear, lowest latency). Unsupported modes fall back: Mailbox -> Immediate ->
// FIFO, Immediate -> Mailbox -> FIFO.
enum class PresentMode : u8 { Fifo = 0, Mailbox = 1, Immediate = 2 };

struct RendererConfig {
    std::string appName = "Luma";
    bool enableValidation = false;  // Vulkan validation layers (never in Shipping)
    PresentMode presentMode = PresentMode::Fifo;
    // Texture sampling quality, fixed for the renderer's lifetime (the
    // material sampler table is immutable).
    u32 maxAnisotropy = 16;
    f32 textureMipBias = 0.0f;
    bool enableSceneRendering = true;  // settings windows need only Slate
};

// --- 2D UI drawing (Luma Slate produces this; the backend renders it) --------

// Opaque GPU texture handle. 0 is invalid.
using TextureHandle = u64;

// A UI vertex in screen-space pixels. `color` is packed RGBA8 (0xAABBGGRR).
struct UIVertex {
    f32 x, y;
    f32 u, v;
    u32 color;
};

// One draw call: a run of indices sampling `texture`, clipped to a rect (pixels).
struct UIDrawCommand {
    u32 indexOffset;
    u32 indexCount;
    TextureHandle texture;
    f32 clipX, clipY, clipW, clipH;
};

// A full UI frame's geometry. Pointers are owned by the caller and must remain
// valid for the duration of the DrawUI call.
struct UIDrawData {
    const UIVertex* vertices = nullptr;
    u32 vertexCount = 0;
    const u32* indices = nullptr;
    u32 indexCount = 0;
    const UIDrawCommand* commands = nullptr;
    u32 commandCount = 0;
    f32 displayWidth = 0.0f;
    f32 displayHeight = 0.0f;
};

// --- 3D scene view (rendered into an offscreen target for the viewport) -----

// Built-in mesh shapes the backend can draw. Real mesh assets replace this as
// the asset pipeline lands; feature modules generate the geometry (Luma::Mesh).
enum class MeshPrimitive { Cube, Plane, Sphere, Cylinder };

// One mesh instance: world transform, an uploaded mesh (SceneRenderer) and
// one material per mesh section. Sections beyond kMaxSectionMaterials use the
// last material slot; a section with no slot uses the Default Material.
constexpr u32 kMaxSectionMaterials = 16;

struct SceneInstance {
    Math::Mat4 model = Math::Mat4::Identity();
    MeshHandle mesh = kInvalidHandle;  // invalid = the `primitive` shape
    MeshPrimitive primitive = MeshPrimitive::Cube;
    std::array<MaterialHandle, kMaxSectionMaterials> sectionMaterials{};  // Default
    u32 sectionCount = 0;
    bool selected = false;
    std::vector<SkinInfluenceRange> skinInfluenceRanges;
    std::vector<SkinInfluence> skinInfluences;
    std::vector<Math::Mat4> skinMatrices;
};

// A punctual light fed to the scene shader. `type`: 0 = directional, 1 = point,
// 2 = spot. Directional ignores position/range; point ignores cone angles.
// A directional light is the scene's sun: the scene builder also copies its
// direction/color/intensity + disk settings into LightingParams/SkyParams so
// the sky atmosphere and cascaded shadows follow the same light.
struct SceneLight {
    Math::Vec3 position{0.0f, 3.0f, 0.0f};
    u32 type = 1;
    Math::Vec3 direction{0.0f, -1.0f, 0.0f};  // spot/directional aim
    f32 range = 12.0f;
    Math::Vec3 color{1.0f, 1.0f, 1.0f};
    f32 intensity = 6.0f;
    f32 cosInner = 0.94f;  // spot cone (cos of inner half-angle)
    f32 cosOuter = 0.87f;  // spot cone (cos of outer half-angle)
    // Point/spot distance falloff: 1 / (d^exponent + 1), windowed smoothly to
    // zero at `range` (2 = physical inverse-square, Unreal-style).
    f32 falloffExponent = 2.0f;

    // --- Area shape (LTC). type: 0 dir, 1 point, 2 spot, 3 tube, 4 rect.
    //     All-zero size => behaves as a punctual light. ---
    f32 sourceRadius = 0.0f;   // point/spot sphere radius; tube radius
    f32 sourceLength = 0.0f;   // tube/rect emitter length (world units)
    f32 rectWidth = 1.0f;      // rect area light width
    f32 rectHeight = 1.0f;     // rect area light height

    // Tube emitter length axis (entity local X); the tube is a line along this,
    // independent of `direction` (its focus/aim). Only used for tube lights.
    Math::Vec3 tubeAxis{1.0f, 0.0f, 0.0f};
    // One-sided: emit only into the hemisphere facing `direction` (point/tube).
    bool oneSided = false;

    // --- Sun disk (directional only; drives the sky sun disk) ---
    f32 sunDiskSizeDeg = 1.5f;
    f32 sunDiskIntensity = 1.0f;

    // --- Per-light shadow settings ---
    bool castShadows = true;
    f32 shadowBias = 0.0015f;
    f32 normalBias = 0.02f;
    f32 shadowSoftness = 1.6f;
    u32 shadowMapSize = 2048;
    u32 cascadeCount = 4;
    f32 shadowDistance = 80.0f;
    f32 cascadeSplitLambda = 0.6f;
};

// Analytic lighting + image-based-lighting environment, fed per frame. The sun
// comes from the Environment; the sky colors approximate the environment
// irradiance/reflection used for IBL (diffuse + specular ambient).
struct LightingParams {
    // The sun is a directional light; the scene builder copies its settings
    // here so every renderer (forward CSM, deferred lighting, sky) agrees.
    Math::Vec3 sunDirection{0.35f, 0.65f, 0.55f};  // world dir TO the sun
    Math::Vec3 sunColor{1.0f, 0.96f, 0.9f};
    f32 sunIntensity = 3.0f;
    Math::Vec3 skyZenith{0.20f, 0.34f, 0.62f};   // IBL: up
    Math::Vec3 skyHorizon{0.62f, 0.68f, 0.78f};  // IBL: horizon
    Math::Vec3 groundColor{0.16f, 0.16f, 0.17f};  // IBL: below horizon
    f32 iblIntensity = 1.0f;
    bool sunShadows = true;      // cast shadows from the sun (directional)
    f32 shadowDistance = 80.0f;  // max world distance the cascades cover
    f32 shadowSoftness = 1.6f;   // PCSS light size (bigger = softer penumbra)
    f32 shadowBias = 0.0015f;    // depth bias (scaled by cascade distance)
    f32 normalBias = 0.02f;      // normal-offset bias (shadow acne on slopes)
    f32 cascadeSplitLambda = 0.6f;  // 0 = uniform splits, 1 = logarithmic
    u32 cascadeCount = 4;        // frustum-split cascade count
};

// A world-space line-segment vertex (two per segment). Feature modules (grid,
// gizmo) produce these; the backend just renders line lists.
struct LineVertex {
    Math::Vec3 position;
    Math::Vec3 color;
};

// A translucent, depth-tested world-space triangle for editor previews. Feature
// systems supply this geometry; the renderer remains feature-agnostic.
struct OverlaySurfaceVertex {
    Math::Vec3 position;
    Math::Vec3 color;
    f32 alpha = 1.0f;
};

// Procedural sky parameters. Fed by the Environment feature (an Environment
// entity's EnvironmentComponent); the backend renders a physically based
// single-scattering atmosphere (Rayleigh + Mie + ozone) as a fullscreen
// background when `enabled`. The renderer stays feature-agnostic — it consumes
// these numbers, it does not know about "environments".
struct SkyParams {
    // --- Sun ---
    Math::Vec3 sunDirection{0.35f, 0.65f, 0.55f};  // world dir TO the sun
    Math::Vec3 sunColor{1.0f, 0.96f, 0.9f};
    f32 sunIntensity = 1.0f;        // lighting scale (sky radiance + IBL)
    f32 sunDiskSizeDeg = 1.5f;      // sun angular diameter
    f32 sunDiskIntensity = 1.0f;    // sun-disk brightness multiplier

    // --- Atmosphere (physical single scattering) ---
    Math::Vec3 rayleighScattering{5.8e-6f, 13.6e-6f, 33.1e-6f};  // per meter
    f32 rayleighScaleHeight = 8000.0f;   // meters
    f32 mieScattering = 3.996e-6f;       // per meter
    f32 mieAbsorption = 4.4e-6f;         // per meter
    f32 mieScaleHeight = 1200.0f;        // meters
    f32 mieAnisotropy = 0.8f;            // Henyey-Greenstein phase g
    f32 ozoneScale = 1.0f;               // ozone layer density multiplier

    // --- Sky post-processing ---
    f32 skyIntensity = 1.0f;             // overall sky brightness
    f32 saturation = 1.25f;              // saturation boost
    f32 exposure = 2.4f;                 // exposure multiplier
    Math::Vec3 skyTint{1.0f, 1.0f, 1.0f};

    // --- Ground ---
    Math::Vec3 groundColor{0.11f, 0.12f, 0.14f};  // below the horizon

    bool enabled = false;
};

// Infinite editor ground grid, drawn by the backend as an analytic fullscreen
// ground-plane pass (ray-cast the Y=0 plane, screen-space derivative AA), so it
// is genuinely infinite. `fadeStart/End` are radial world distances the caller
// scales with the camera so the grid always fills the view at any zoom.
struct GridParams {
    Math::Vec3 minorColor{0.26f, 0.28f, 0.33f};
    Math::Vec3 majorColor{0.42f, 0.46f, 0.54f};
    Math::Vec3 axisX{0.88f, 0.26f, 0.30f};  // line where z = 0
    Math::Vec3 axisZ{0.26f, 0.54f, 0.94f};  // line where x = 0
    f32 cellSize = 1.0f;                     // minor cell world size
    i32 majorEvery = 10;                     // heavier line every N cells
    f32 fadeStart = 40.0f;
    f32 fadeEnd = 340.0f;
    bool enabled = false;
};

// Camera + everything to render for one viewport frame. The backend builds the
// projection from the fov and the target size, so callers only supply the view.
// Line data is produced by separate modules (e.g. Luma::Grid, Luma::Gizmo) and
// handed in here — the renderer stays feature-agnostic.
// HDR post-processing applied after lighting (renderer-agnostic). The scene
// builder fills this from the active PostProcessComponent; the defaults are the
// renderer's look when no post-process volume exists.
struct PostProcessParams {
    // Bloom (operates on scene-referred HDR radiance).
    bool bloomEnabled = true;
    f32 bloomIntensity = 0.3f;     // mix of the multi-scale bloom into the scene
    f32 bloomThreshold = 1.0f;     // linear luminance where bloom starts
    f32 bloomSoftThreshold = 0.5f; // soft-knee width as a fraction of threshold
    Math::Vec3 bloomTint{1.0f, 1.0f, 1.0f};
    // Tone mapping. Ids match PostProcessComponent::ToneMapper.
    enum class ToneMapper : u32 { ACES = 0, Reinhard = 1, AgX = 2, Linear = 3 };
    ToneMapper toneMapper = ToneMapper::ACES;
    f32 exposure = 1.0f;           // linear exposure compensation (x2 = +1 EV)
    // Auto exposure (eye adaptation, Unreal's histogram model): the scene's
    // outlier-trimmed average luminance is mapped to 18% grey, adapting over
    // time. On by default, as in Unreal. `exposure` still compensates on top.
    bool autoExposure = true;
    // Post-process materials (resolved by the editor): each runs at its own
    // location (before / after tone mapping) in ascending material priority;
    // weight 0 skips it.
    struct Material {
        MaterialHandle material = kInvalidHandle;
        f32 weight = 1.0f;
    };
    std::vector<Material> materials;
    f32 autoExposureSpeed = 3.0f;          // adaptation rate (EV-space, per s)
    f32 autoExposureMinLuminance = 0.03f;  // clamp on the adapted-to average
    f32 autoExposureMaxLuminance = 16.0f;  //   scene luminance (UE Min/Max Brightness)

    // SSAO (screen-space ambient occlusion). Modulates the ambient/IBL term in
    // the lighting pass; disabled = no change to lighting.
    bool ssaoEnabled = false;
    f32 ssaoRadius = 0.5f;       // world-space sample radius
    f32 ssaoIntensity = 1.0f;   // occlusion strength
    f32 ssaoPower = 2.0f;       // falloff exponent
    f32 ssaoBias = 0.025f;      // self-occlusion guard
    i32 ssaoSamples = 16;       // hemisphere samples

    // Color grading (applied to the exposed linear scene before tone mapping).
    // Neutral values are a no-op; gradingEnabled=false bypasses entirely.
    bool gradingEnabled = false;
    f32 gradingSaturation = 1.0f;
    f32 gradingContrast = 1.0f;
    f32 gradingGamma = 1.0f;            // 1.0 = neutral
    Math::Vec3 gradingTint{1.0f, 1.0f, 1.0f};
    f32 gradingTemperature = 0.0f;      // -1..1 (cool..warm)
    f32 gradingTintStrength = 0.0f;     // 0..1
};

// Editor viewport visualization (Unreal "View Mode"). Lit is the final
// image; the buffer visualizations show one G-buffer channel as-is (no
// exposure, tone mapping or bloom) so values can be read directly.
enum class ViewMode : u8 {
    Lit,
    Unlit,         // base color only, no lighting (display-referred)
    LightingOnly,  // lighting on a neutral grey surface
    BaseColor,     // buffer visualizations ->
    WorldNormal,
    Roughness,
    Metallic,
    // Lumenite GI debug visualizations
    IndirectLightingOnly,
    ProbeCoverage,
    RadianceRepresentation,
    GIUpdateRegions,
    TemporalHistory,
    PerformanceMetrics,
};
inline bool BypassesPostProcess(ViewMode m) {
    return m == ViewMode::Unlit || m >= ViewMode::BaseColor;
}

struct LumeniteParams {
    bool enabled = false;
    u32 quality = 2;
    u32 debugMode = 0;
    f32 indirectIntensity = 1.0f;
    f32 indirectDistance = 40.0f;
    f32 maxTraceDistance = 30.0f;
    f32 emissiveContribution = 1.0f;
    f32 resolutionScale = 0.5f;
    bool temporalAccumulation = true;
    f32 historyRejection = 0.25f;
    bool spatialFiltering = true;
    Math::Vec3 probeOrigin{0.0f, 0.0f, 0.0f};
    f32 probeSpacing = 2.5f;
    u32 probeDimX = 0;
    u32 probeDimY = 0;
    u32 probeDimZ = 0;
    const Math::Vec4* probeIrradiance = nullptr;
    u32 probeCount = 0;
};

// How one emitter's sprites are shaded; sprites reference it by index into
// SceneView::spriteMaterials. Textures are bindless handles (UploadTexture).
struct LumeXSpriteMaterial {
    GpuTextureHandle colorTexture = kInvalidHandle;   // invalid = material's first texture, else soft dot
    MaterialHandle material = kDefaultMaterialHandle; // the emitter's material (texture fallback)
    GpuTextureHandle normalTexture = kInvalidHandle;  // invalid = rounded billboard normal
    bool colorSRGB = true;
    bool lit = false;
    bool additive = false;     // adds light (fire, sparks) instead of covering
    bool frameBlend = false;
    f32 normalStrength = 1.0f;
    f32 translucency = 0.5f;
    f32 softFade = 0.0f;       // metres; 0 = hard intersection
    f32 erosion = 0.0f;        // 0..1 alpha erosion over life
    f32 emissiveStrength = 0.0f;
    f32 heatHaze = 0.0f;       // > 0: drawn as a refraction (heat haze) field, not colour
    f32 heatHazeSpeed = 1.5f;
};
inline constexpr u32 kNoSpriteMaterial = 0xFFFFFFFFu;

struct LumeXSpriteParticle {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    f32 normalizedAge = 0.0f;
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec2 size{0.25f, 0.25f};
    f32 rotation = 0.0f;
    f32 seed = 0.0f;
    MaterialHandle material = kDefaultMaterialHandle;
    u32 flipbookCols = 1;
    u32 flipbookRows = 1;
    f32 flipbookFps = 12.0f;
    // Continuous flipbook frame index in [0, cols*rows), computed by the LumeX
    // runtime (FlipbookSubImageIndex); the sprite shader floors it to a tile.
    f32 subImageIndex = 0.0f;
    u32 spriteMaterial = kNoSpriteMaterial;  // index into SceneView::spriteMaterials
};

// One GPU-simulated LumeX emitter for the current frame. Unlike LumeXSpriteParticle
// (one entry per live particle, simulated on the CPU), this describes an emitter's
// forces, spawn parameters and material so the Vulkan backend's GPU particle
// simulation (GpuParticleSim) can run spawn/update/collision/compact entirely on
// the GPU and render the result through the normal sprite path. The runtime does
// no per-particle CPU work for these emitters; it only supplies this per-frame
// parameter block plus the number of particles to spawn this frame.
struct LumeXGpuEmitter {
    // A stable identifier (owning instance + emitter index) so the backend keeps a
    // persistent particle pool per emitter across frames. 0 is never used.
    u64 key = 0;
    u32 capacity = 4096;        // max live particles in this emitter's GPU pool
    u32 spawnCount = 0;         // particles to spawn this frame
    u32 frameSeed = 0;          // per-frame RNG seed for spawning
    bool reset = false;         // clear the pool this frame (first frame / Reset)

    // --- Spawn (ParticleSpawn.comp) ---
    Math::Vec3 emitterOrigin{0.0f, 0.0f, 0.0f};
    f32 spawnRadius = 0.0f;
    Math::Vec3 baseVelocity{0.0f, 0.0f, 0.0f};
    f32 velocitySpread = 0.0f;
    Math::Vec4 spawnColor{1.0f, 1.0f, 1.0f, 1.0f};
    f32 minLife = 1.0f;
    f32 maxLife = 1.0f;
    f32 sizeX = 0.25f;
    f32 sizeY = 0.25f;

    // --- Update (ParticleUpdate.comp) ---
    Math::Vec3 gravity{0.0f, 0.0f, 0.0f};
    f32 linearDrag = 0.0f;
    f32 vortexStrength = 0.0f;   // reserved (vortex force); 0 = off
    f32 curlAmplitude = 0.0f;
    f32 curlFrequency = 1.0f;
    Math::Vec3 wind{0.0f, 0.0f, 0.0f};

    // --- Collision (ParticleCollision.comp); enableCollision=false skips the pass ---
    bool enableCollision = false;
    Math::Vec3 collisionPlaneNormal{0.0f, 1.0f, 0.0f};
    f32 collisionPlaneD = 0.0f;  // plane: dot(n, p) + D = 0
    f32 restitution = 0.3f;
    f32 friction = 0.2f;
    f32 collisionRadius = 0.05f;

    // --- To-render (ParticleToRender.comp) ---
    Math::Vec3 emissive{0.0f, 0.0f, 0.0f};
    Math::Vec4 baseColor{1.0f, 1.0f, 1.0f, 1.0f};
    f32 emissiveStrength = 1.0f;
    u32 flipbookCols = 1;
    u32 flipbookRows = 1;
    f32 flipbookFps = 12.0f;
    u32 spriteMaterial = kNoSpriteMaterial;  // index into SceneView::spriteMaterials (+1 at render)
};

// Mesh particles are submitted as compact render data, never as scene actors.
// The Vulkan backend batches consecutive equal mesh/material pairs into one
// indexed instanced draw per mesh section.
struct LumeXMeshParticle {
    MeshHandle mesh = kInvalidHandle;
    MeshPrimitive primitive = MeshPrimitive::Cube;
    MaterialHandle material = kDefaultMaterialHandle;
    Math::Mat4 model = Math::Mat4::Identity();
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    bool castShadows = true;
    bool receiveLighting = true;
};

struct LumeXSegmentParticle {
    Math::Vec3 start{0.0f, 0.0f, 0.0f};
    Math::Vec3 end{0.0f, 0.0f, 0.0f};
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    f32 width = 0.1f;
    f32 uStart = 0.0f;
    f32 uEnd = 1.0f;
    MaterialHandle material = kDefaultMaterialHandle;
};

struct LumeXVolumetricParticle {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    f32 radius = 0.75f;
    Math::Vec3 anisotropicScale{1.0f, 1.0f, 1.0f};
    f32 density = 1.0f;
    Math::Vec4 color{1.0f, 0.7f, 0.3f, 1.0f};
    f32 emission = 1.0f;
    f32 temperature = 1.0f;
    f32 normalizedAge = 0.0f;
    u32 falloffMode = 0;  // 0=Gaussian, 1=Smooth, 2=Linear
    f32 noiseStrength = 0.35f;
    f32 noiseFrequency = 1.5f;
    MaterialHandle material = kDefaultMaterialHandle;
};

struct LumeXVolumetricSettings {
    bool enabled = true;
    u32 volumeResolution = 64;
    u32 rayMarchSteps = 48;
    f32 maxRayDistance = 64.0f;
    f32 scatteringStrength = 1.2f;
    f32 absorptionStrength = 1.0f;
    f32 emissionMultiplier = 1.0f;
    f32 anisotropy = 0.35f;
    u32 shadowQuality = 2;  // 0=Off, 1=Low, 2=Medium, 3=High
    f32 noiseStrength = 0.35f;
    f32 noiseFrequency = 1.5f;
    bool temporalAccumulation = true;
    f32 resolutionScale = 0.5f;
    bool distanceLod = true;
    f32 lodDistance = 45.0f;
    u32 memoryBudgetMB = 64;
    f32 gpuBudgetMs = 2.0f;
};

// Water optics shared by the particle fluid and the ocean (read from a water
// material's parameters).
struct FluidWaterOptics {
    Math::Vec4 shallowColor{0.035f, 0.32f, 0.27f, 0.15f};
    Math::Vec4 deepColor{0.006f, 0.055f, 0.10f, 0.88f};
    Math::Vec4 absorptionIOR{0.25f, 0.08f, 0.03f, 1.333f};
    Math::Vec4 scatteringRoughness{0.04f, 0.16f, 0.22f, 0.065f};
    Math::Vec4 misc{5.0f, 0.25f, 0.25f, 0.012f}; // depth fade, specular, grazing opacity, refraction scale
};

// An open ocean rendered by the GPU spectral ocean (FFT, Tessendorf 2001):
// infinite, camera-centred. Filled from a Fluid Ocean component.
struct OceanView {
    bool enabled = false;
    f32 waterLevel = 0.0f;            // world Y of the still surface
    f32 time = 0.0f;                  // seconds (scaled by the body's wave speed)
    // Initial wave spectrum, produced by the owning feature module (Fluid
    // OceanSpectrum.h): cascadeCount x N x N entries of 4 floats
    // (h0(k), conj(h0(-k))), row-major [cascade][y][x], index n = wave number
    // (n - N/2) * 2 pi / cascadeLengths[c]. Re-uploaded when spectrumKey changes.
    const f32* initialSpectrum = nullptr;
    u64 spectrumKey = 0;
    u32 spectrumResolution = 0;       // N
    f32 cascadeLengths[4]{};          // m
    f32 depth = 0.0f;                 // m, 0 = deep water (dispersion)
    f32 choppiness = 1.0f;            // horizontal displacement (sharp crests)
    f32 foamAmount = 1.0f;            // whitecap coverage scale
    f32 reflectionIntensity = 1.0f;
    // Water look from the ocean's water material (same parameters as the
    // particle fluid's water material): colours, opacity with depth,
    // refraction, absorption. The ocean is see-through: the scene under the
    // surface shows through, tinted by Beer-Lambert absorption.
    FluidWaterOptics optics{};
    f32 contactFoamWidth = 0.25f;     // m: foam where the surface meets objects / shores
    f32 contactFoamStrength = 0.35f;
    // Foam.
    f32 foamThreshold = 0.3f;         // Jacobian below which crests break
    f32 foamLifetime = 2.2f;          // s
    Math::Vec3 foamColor{0.9f, 0.9f, 0.9f};
    f32 foamDetailScale = 1.0f;       // breakup noise frequency
    // Shading.
    f32 sunGlitter = 1.0f;
    f32 subsurface = 1.0f;
    f32 normalStrength = 1.0f;
    f32 horizonFogDistance = 9000.0f; // m
    // Objects on the surface (floating bodies, Water Interaction objects):
    // ring ripples, contact foam and a foam wake behind moving ones. An impact
    // (params.w >= 0) is an expanding entry ring + foam burst instead.
    struct Interactor {
        Math::Vec4 positionRadius{};     // xyz world centre, w horizontal radius (m)
        Math::Vec4 velocityImmersion{};  // xyz velocity (m/s), w fraction under water; impact: x strength
        Math::Vec4 params{1.0f, 1.0f, 1.0f, -1.0f};  // x ripple, y wake, z foam strength, w impact age (s)
    };
    static constexpr u32 kMaxInteractors = 16;
    Interactor interactors[kMaxInteractors]{};
    u32 interactorCount = 0;
};

// A solid the GPU fluid collides with (std430, 80 bytes). Physics owns the
// shapes (CRXSH colliders); the host gathers those overlapping a domain each
// frame, so moving bodies push water. Particles are projected out of the
// shape by their radius every solver iteration.
struct FluidCollider {
    // Inlet / Drain are flow regions (oriented boxes), not solids: particles in
    // an inlet take velocityRadius.xyz; particles in a drain re-enter at an
    // inlet (running water with a fixed particle budget).
    enum Kind : u32 { Box = 0, Sphere = 1, Capsule = 2, Inlet = 3, Drain = 4 };
    Math::Vec4 centerKind{};  // xyz world centre, w = Kind
    Math::Vec4 axisX{1, 0, 0, 0.5f};  // xyz unit axis, w = half extent (box)
    Math::Vec4 axisY{0, 1, 0, 0.5f};  // capsule: segment axis, w = half height
    Math::Vec4 axisZ{0, 0, 1, 0.5f};
    Math::Vec4 velocityRadius{};      // xyz surface velocity, w = sphere/capsule radius
};
static_assert(sizeof(FluidCollider) == 80);

// A Waterscape shallow-water region (GPU shallow-water equations, see
// Fluid/ShallowWater/ShallowWaterSolver.h): the backend keeps the water state
// across frames per `identity`, restarts it from `initialState` when
// `resetKey` changes, takes a new `bed` when `bedKey` changes, and advances it
// to `time` in stable substeps. Its state is read back
// (SceneRenderer::ReadShallowWater) a few frames later.
struct ShallowWaterView {
    u64 identity = 0;
    u64 resetKey = 0;
    u64 bedKey = 0;
    u32 nx = 0, nz = 0;
    f32 cellSize = 0.25f;
    Math::Vec2 origin{};                        // world xz of the centre of cell (0, 0)
    const Math::Vec4* initialState = nullptr;   // nx*nz (h, hu, hv, foam)
    const f32* bed = nullptr;                   // nx*nz world bed heights
    // Optional spline guide per cell (uploaded with the bed): x = the water
    // surface the spline asks for (< -1e29 = none), y = 1 outside the body's
    // shape. Wet water is relaxed towards x at matchSplineRate (1/s) and water
    // outside the shape drains at removeOutsideRate (1/s) - the river keeps
    // the level its spline sets without walls.
    const Math::Vec2* guide = nullptr;
    f32 matchSplineRate = 0.0f;
    f32 removeOutsideRate = 0.0f;
    f32 time = 0.0f;                            // simulated seconds since reset
    f32 maxWaveSpeed = 1.0f;                    // m/s, CFL estimate (max |u| + sqrt(g h))
    f32 manning = 0.02f;
    u32 openEdges = 0;                          // 1 +X, 2 -X, 4 +Z, 8 -Z
    f32 foamAmount = 1.0f;
    Math::Vec3 foamColor{0.95f, 0.97f, 1.0f};
    f32 reflectionIntensity = 1.0f;
    FluidWaterOptics optics{};
    f32 contactFoamWidth = 0.25f;
    f32 contactFoamStrength = 0.35f;
    // Inflows (rate m^3/s) and drains (rate 1/s) over axis-aligned boxes.
    // Inflows (rate m^3/s) and drains (rate 1/s) over oriented boxes; the
    // cells covered are those with their centre in the box
    // (Fluid::ShallowWaterSourceCells), `axisCount.z` of them.
    struct Source {
        Math::Vec4 centreHalf{};  // xy centre (world xz), zw half extents (m) along / across the axis
        Math::Vec4 flow{};        // x rate, yz velocity (m/s), w 1 = drain
        Math::Vec4 axisCount{1.0f, 0.0f, 1.0f, 0.0f};  // xy box X axis (world xz), z cells covered, w 1 = nearest cell only
    };
    static constexpr u32 kMaxSources = 16;
    Source sources[kMaxSources]{};
    u32 sourceCount = 0;
    // Bodies in the water dragging it towards their velocity.
    struct Mover {
        Math::Vec4 positionRadius{};     // xyz centre, w radius (m)
        Math::Vec4 velocityImmersion{};  // xyz velocity, w immersion 0..1
    };
    static constexpr u32 kMaxMovers = 16;
    Mover movers[kMaxMovers]{};
    u32 moverCount = 0;
};

// Initial state for one GPU fluid domain. The backend retains particle state
// across frames and uses generation to recognize a reset/recreated domain.
struct FluidDomainView {
    const Math::Vec3* initialPositions = nullptr;
    u32 initialCount = 0;
    u32 capacity = 0;
    u64 identity = 0;
    Math::Vec3 boundsMin{};
    Math::Vec3 boundsMax{};
    Math::Vec3 color{0.06f, 0.32f, 0.85f};
    f32 radius = 0.07f;
    f32 spacing = 0.14f;
    f32 smoothingRadius = 0.28f;
    f32 mass = 1.0f;
    f32 restDensity = 1000.0f;
    u32 iterations = 4;
    f32 fixedStep = 1.0f / 60.0f;
    FluidWaterOptics optics{};
    // Solids overlapping the domain this frame (may be empty).
    const FluidCollider* colliders = nullptr;
    u32 colliderCount = 0;
};

struct FogParams {
    Math::Vec3 scatteringColor{};
    f32 density = 0;
    f32 height = 0;
    f32 falloff = 0;
    f32 anisotropy = 0;
    f32 maxDistance = 0;
    u32 steps = 0;
};

struct SceneView {
    FogParams fog;
    SkyParams sky;
    GridParams grid;
    LightingParams lighting;
    PostProcessParams postProcess;
    LumeniteParams lumenite;
    ViewMode viewMode = ViewMode::Lit;

    Math::Mat4 view = Math::Mat4::Identity();
    f32 fovYRadians = 0.9f;
    f32 nearZ = 0.1f;
    f32 farZ = 500.0f;

    const SceneInstance* instances = nullptr;
    u32 instanceCount = 0;

    // Punctual lights (point/spot/directional), in addition to the Environment
    // sun that also drives the sky + IBL.
    const SceneLight* lights = nullptr;
    u32 lightCount = 0;

    // Depth-tested world lines (e.g. the ground grid).
    const LineVertex* lines = nullptr;
    u32 lineVertexCount = 0;

    // Lines drawn on top without depth testing (e.g. transform gizmos).
    const LineVertex* overlayLines = nullptr;
    u32 overlayLineVertexCount = 0;

    const OverlaySurfaceVertex* overlaySurfaces = nullptr;
    u32 overlaySurfaceVertexCount = 0;

    // LumeX active particles for billboard, mesh, ribbon, and volumetric rendering.
    const LumeXSpriteParticle* particles = nullptr;
    u32 particleCount = 0;
    const LumeXSpriteMaterial* spriteMaterials = nullptr;
    u32 spriteMaterialCount = 0;
    const LumeXMeshParticle* meshParticles = nullptr;
    u32 meshParticleCount = 0;
    const LumeXSegmentParticle* segmentParticles = nullptr;
    u32 segmentParticleCount = 0;
    // GPU-simulated emitters (simulation + rendering run on the GPU).
    const LumeXGpuEmitter* gpuEmitters = nullptr;
    u32 gpuEmitterCount = 0;
    // Frame delta (seconds) for GPU particle simulation. The scene-view builder
    // sets it from the play/editor clock; defaults to 60 Hz.
    f32 deltaTime = 1.0f / 60.0f;
    const LumeXVolumetricParticle* volumetricParticles = nullptr;
    u32 volumetricParticleCount = 0;
    LumeXVolumetricSettings volumetricSettings;

    const FluidDomainView* fluidDomains = nullptr;
    u32 fluidDomainCount = 0;

    OceanView ocean;

    const ShallowWaterView* shallowWater = nullptr;
    u32 shallowWaterCount = 0;
};

class Renderer {
public:
    virtual ~Renderer() = default;

    // Notify the backend the drawable surface changed size (0x0 = minimized).
    virtual void OnResize(u32 width, u32 height) = 0;

    virtual void SetClearColor(const ClearColor& color) = 0;

    // Acquire the next frame. Returns false if the frame should be skipped
    // (e.g. the surface is out of date / minimized); do not call EndFrame then.
    virtual bool BeginFrame() = 0;

    // Submit and present the frame started by BeginFrame.
    virtual void EndFrame() = 0;

    // Records UI geometry into the current frame (call between Begin/EndFrame).
    virtual void DrawUI(const UIDrawData& data) = 0;

    // Creates an RGBA8 texture from tightly-packed pixels (width*height*4 bytes).
    virtual TextureHandle CreateTexture(u32 width, u32 height,
                                        const void* rgba8Pixels) = 0;
    virtual void DestroyTexture(TextureHandle texture) = 0;

    // Captures the frame currently being recorded to a PNG (call between
    // Begin/EndFrame). Only the rendered window contents are written.
    virtual void CaptureFrame(const std::string& pngPath) = 0;

    // Register an external Vulkan image view as a UI texture (for deferred renderer output)
    virtual TextureHandle RegisterExternalTexture(void* imageView) { (void)imageView; return 0; }
    virtual void UpdateExternalTexture(TextureHandle handle, void* imageView) { (void)handle; (void)imageView; }

    // Block until the device is idle (use before teardown).
    virtual void WaitIdle() = 0;

    // Changes the swapchain present mode; the swapchain is recreated before
    // the next frame (no restart).
    virtual void SetPresentMode(PresentMode mode) { (void)mode; }
    // The mode the swapchain actually uses (after fallback).
    virtual PresentMode ActivePresentMode() const { return PresentMode::Fifo; }
    
    // Get the RHI device (for advanced rendering integration)
    virtual void* GetRhiDevice() const { return nullptr; }

    // Opaque accessors returning the underlying VulkanInstance / VulkanDevice
    // as void* so the abstract surface doesn't need Vulkan headers. Non-owning;
    // returned pointers are only valid for the lifetime of the renderer.
    virtual void* GetVulkanInstance() const { return nullptr; }
    virtual void* GetVulkanDevice() const { return nullptr; }
    
    // Get the Vulkan deferred renderer (opaque pointer to keep Vulkan types confined)
    virtual void* GetVulkanDeferredRenderer() const { return nullptr; }

    // Renders `view` through the deferred scene renderer into an offscreen
    // snapshot identified by `key`, and returns a UI-samplable TextureHandle for
    // compositing it (e.g. a fullscreen quad via DrawUI). Returns 0 when the
    // backend has no scene renderer. Lets a runtime host drive world rendering
    // without depending on the concrete Vulkan renderer. view.width/height set
    // the render resolution.
    virtual TextureHandle RenderSceneSnapshot(const Renderer2::DeferredSceneView& view,
                                              u64 key) {
        (void)view;
        (void)key;
        return 0;
    }

    // Mesh/texture/material residency for the main scene viewport (null when
    // the backend has no scene renderer).
    virtual class SceneRenderer* GetSceneRenderer() const { return nullptr; }

    // Dedicated Vulkan deferred renderer for secondary editor viewports such
    // as the Material Editor preview scene. Kept separate so it owns its own
    // G-buffer and UI texture handle.
    virtual void* GetVulkanMaterialDeferredRenderer() const { return nullptr; }
};

}  // namespace Luma

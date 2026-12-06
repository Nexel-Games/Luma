#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/LumeX/Core/LumeXTypes.h"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

namespace Luma::LumeX {

struct BurstDesc {
    f32 timeSeconds = 0.0f;
    u32 count = 10;
    u32 repeatCount = 1;
    f32 repeatInterval = 1.0f;
};

// --- Lifetime curves / gradients -------------------------------------------
// A curve grades a scalar over normalized particle life (0 = spawn, 1 = death).
// Empty curves mean "no override" so assets written before curves existed keep
// their exact previous behaviour.
struct LumeXCurveKey {
    f32 time = 0.0f;
    f32 value = 1.0f;
};

struct LumeXCurve {
    std::vector<LumeXCurveKey> keys;

    bool IsEmpty() const { return keys.empty(); }
    void SortKeys();
    // Linear interpolation between the surrounding keys, clamped at both ends.
    f32 Evaluate(f32 t) const;

    static LumeXCurve Constant(f32 value);
    static LumeXCurve Linear(f32 startValue, f32 endValue);
};

struct LumeXColorStop {
    f32 time = 0.0f;
    Math::Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
};

struct LumeXGradient {
    std::vector<LumeXColorStop> stops;

    bool IsEmpty() const { return stops.empty(); }
    void SortStops();
    // Linear interpolation (premultiplied-free) between surrounding stops.
    Math::Vec4 Evaluate(f32 t) const;

    static LumeXGradient TwoColor(const Math::Vec4& start, const Math::Vec4& end);
};

// An authoring module instance. Modules are the editor's named bindings onto
// the emitter configuration; the compiler folds them into the real emitter
// fields the runtime reads. `values` is intentionally flat (named scalars) so
// a module catalog can grow without changing the runtime layout.
struct LumeXModuleBinding {
    std::string type;   // "Gravity", "Drag", "ColorOverLife", ...
    bool enabled = true;
    std::unordered_map<std::string, f32> values;
};

// --- Event system ----------------------------------------------------------
// An emitter can GENERATE events (particle death, collision, spawn) into a
// per-frame system event stream, and HANDLE events produced by itself or
// another emitter by spawning particles at the event's location. This is the
// compositional mechanism behind explosions, impacts and secondary effects:
// e.g. a fast "core" emitter whose particle deaths spawn a slow "smoke"
// emitter, and whose collisions spawn a "sparks" emitter. Generation flags
// default to off and the handler list defaults to empty, so assets written
// before the event system keep their exact previous behaviour at zero cost.
struct LumeXEventHandlerBinding {
    LumeXEventType eventType = LumeXEventType::ParticleDeath;
    std::string sourceEmitterId;        // empty = any emitter in the system
    u32 spawnCountMin = 1;              // particles spawned per matched event
    u32 spawnCountMax = 1;
    f32 inheritVelocity = 0.0f;        // 0 = none, 1 = full source velocity
    f32 inheritPositionJitter = 0.0f;  // random offset radius around the event
    u32 maxEventsPerFrame = 256;       // throttle bounding secondary spawn cost
    bool enabled = true;
};

// Reads a flipbook grid from a texture name token "_<cols>x<rows>"
// (e.g. "/Engine/Textures/Particles/T_Smoke_8x8" -> 8, 8). Returns false when
// the name carries no grid.
bool ParseFlipbookGrid(std::string_view texturePath, u32& cols, u32& rows);

struct LumeXEmitterAsset {
    u32 version = 1;
    std::string id = "Emitter_0";
    std::string name = "MainEmitter";
    bool enabled = true;
    SimulationTarget simTarget = SimulationTarget::CPU;
    SimulationSpace simSpace = SimulationSpace::World;
    u32 maxParticles = 4096;
    OverflowPolicy overflowPolicy = OverflowPolicy::DropSpawns;

    // Lifecycle & Spawning
    f32 duration = 5.0f;
    bool looping = true;
    f32 startDelay = 0.0f;
    f32 spawnRate = 25.0f;
    f32 spawnProbability = 1.0f;
    std::vector<BurstDesc> bursts;

    // Shape Location
    EmitterShape shape = EmitterShape::Point;
    Math::Vec3 shapeExtents{1.0f, 1.0f, 1.0f};
    f32 shapeRadius = 0.5f;
    f32 shapeInnerRadius = 0.0f;
    f32 coneAngleDeg = 25.0f;
    bool surfaceOnly = false;

    // Initialization
    f32 lifetimeMin = 1.0f;
    f32 lifetimeMax = 2.0f;
    Math::Vec3 velocityMin{-0.5f, 1.0f, -0.5f};
    Math::Vec3 velocityMax{0.5f, 3.0f, 0.5f};
    Math::Vec4 colorStart{1.0f, 1.0f, 1.0f, 1.0f};
    Math::Vec4 colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
    Math::Vec2 spriteSizeMin{0.25f, 0.25f};
    Math::Vec2 spriteSizeMax{0.5f, 0.5f};

    // Forces & Motion
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    Math::Vec3 wind{0.0f, 0.0f, 0.0f};
    f32 drag = 0.1f;
    f32 curlNoiseAmplitude = 0.0f;
    f32 curlNoiseFrequency = 1.0f;
    u32 curlNoiseOctaves = 1;  // fractal turbulence detail (>=1), divergence-free
    // How fast the turbulence field evolves (noise-space units per second of
    // system age). 0 = a frozen field: every particle bends the same way.
    f32 curlNoiseSpeed = 0.0f;
    f32 vortexStrength = 0.0f;
    f32 radialForceStrength = 0.0f;

    // Vector field (flow field). Referenced by asset path; the host resolves it
    // and supplies the baked data to the runtime (SpawnDesc::resolvedVectorFields).
    // intensity scales the sampled vector; tightness blends how it is applied:
    // 0 = pure force (added to acceleration), 1 = particle velocity is driven to
    // exactly match the field. Disabled when path is empty or intensity == 0.
    std::string vectorFieldPath;
    f32 vectorFieldIntensity = 0.0f;
    f32 vectorFieldTightness = 0.0f;

    // Collision
    bool enablePlaneCollision = false;
    f32 collisionPlaneY = 0.0f;
    f32 collisionRestitution = 0.4f;
    f32 collisionFriction = 0.2f;
    bool killOnCollision = false;

    // Renderer
    RendererKind renderer = RendererKind::Sprite;
    std::string materialPath;
    std::string meshPath;
    u32 flipbookCols = 1;
    u32 flipbookRows = 1;
    f32 flipbookFps = 12.0f;
    bool flipbookRandomStart = false;  // each particle starts at a random frame

    // Sprite material. Empty texture = the material's first texture, else the
    // built-in soft dot. Defaults reproduce the pre-material look exactly.
    std::string spriteTexturePath;  // colour (rgb) + opacity (a), flipbook sheet
    std::string spriteNormalPath;   // tangent-space normal map, same layout
    SpriteLighting spriteLighting = SpriteLighting::Unlit;
    SpriteBlend spriteBlend = SpriteBlend::Alpha;
    f32 spriteNormalStrength = 1.0f;   // 0 = flat billboard, 1 = full normal map
    f32 spriteTranslucency = 0.5f;     // Lit: light scattered through from behind
    f32 spriteSoftFade = 0.0f;         // metres of fade where sprites meet geometry
    bool spriteFrameBlend = false;     // cross-fade flipbook frames (smooth motion)
    f32 spriteErosion = 0.0f;          // 0..1: alpha dissolves over life instead of fading
    f32 spriteEmissiveStrength = 0.0f; // Lit: colour kept self-lit (embers, hot cores)
    f32 spriteRotationRangeDeg = 360.0f; // spawn rotation spread around upright (360 = any)
    // Heat haze: > 0 turns this emitter's sprites into a refraction field
    // (the scene behind shimmers, as above a fire) instead of drawing colour.
    // Sprite alpha (texture x colour) masks the distortion.
    f32 heatHazeStrength = 0.0f;  // 0 = off; ~1 = strong campfire shimmer
    f32 heatHazeSpeed = 1.5f;     // how fast the shimmer rises

    // 3D Orientation & Mesh Renderer
    Math::Vec3 rotation3DMinDeg{0.0f, 0.0f, 0.0f};
    Math::Vec3 rotation3DMaxDeg{0.0f, 360.0f, 0.0f};
    Math::Vec3 angularVelocityMinDeg{0.0f, 0.0f, 0.0f};
    Math::Vec3 angularVelocityMaxDeg{0.0f, 0.0f, 0.0f};
    bool meshCastShadows = true;
    bool meshReceiveLighting = true;

    // Volumetric Renderer
    f32 volumetricDensityMultiplier = 1.0f;
    f32 volumetricRadiusMultiplier = 1.0f;
    DensityFalloff volumetricDensityFalloff = DensityFalloff::Gaussian;
    u32 volumetricResolution = 64;
    u32 volumetricRayMarchSteps = 48;
    f32 volumetricMaxRayDistance = 64.0f;
    f32 volumetricScatteringStrength = 1.2f;
    f32 volumetricAbsorptionStrength = 1.0f;
    f32 volumetricEmissionMultiplier = 1.0f;
    f32 volumetricAnisotropy = 0.35f;
    ShadowQuality volumetricShadowQuality = ShadowQuality::Medium;
    f32 volumetricNoiseStrength = 0.35f;
    f32 volumetricNoiseFrequency = 1.5f;
    bool volumetricTemporalAccumulation = true;
    QualityLevel volumetricRenderingQuality = QualityLevel::High;
    bool volumetricDistanceLod = true;
    f32 volumetricLodDistance = 45.0f;
    Math::Vec3 volumetricAnisotropicScale{1.0f, 1.0f, 1.0f};
    f32 volumetricTemperatureScale = 1.0f;

    // Authoring modules (compiled into the fields above) and lifetime shaping.
    // Curves only override the runtime when non-empty, so old assets are
    // byte-for-byte equivalent in behaviour.
    std::vector<LumeXModuleBinding> modules;

    // Event system. Generation flags are off by default (no cost); handlers
    // are empty by default. See LumeXEventHandlerBinding above.
    bool generateDeathEvents = false;
    bool generateCollisionEvents = false;
    bool generateSpawnEvents = false;
    std::vector<LumeXEventHandlerBinding> eventHandlers;

    LumeXCurve sizeCurve;
    LumeXCurve alphaCurve;
    LumeXGradient colorGradient;
    LumeXCurve densityCurve;
    LumeXCurve emissionCurve;
    LumeXCurve temperatureCurve;
};

// --- User parameters (Niagara "User." namespace model) ----------------------
// A system exposes a handful of artist-facing knobs (userParameters holds the
// defaults). Each knob carries UI metadata so the Details panel can present it
// as a labelled, ranged control, and is LINKED to any number of emitter
// properties through bindings — the equivalent of linking a module input to
// User.X through a Multiply/Add dynamic input. One knob ("Size") can therefore
// drive shape radius, sprite size and velocity across several emitters at once,
// which is what collapses dozens of low-level values into a few controls.
struct LumeXUserParameterInfo {
    std::string name;          // key into userParameters
    std::string displayName;   // UI label; empty = name
    std::string category = "User Parameters";
    std::string tooltip;
    f32 uiMin = 0.0f;
    f32 uiMax = 1.0f;
    bool isColor = false;      // Vec3/Vec4 shown as a color
};

enum class LumeXBindingOp : u8 {
    Multiply = 0,  // property = base * (value * scale + offset)
    Add = 1,       // property = base + (value * scale + offset)
    Set = 2,       // property = value * scale + offset
};

// Links a user parameter to a bindable emitter property (see
// LumeXParameterBindings.h for the property catalogue). Scalar parameters
// apply uniformly to vector properties; Vec3/Vec4 parameters apply per
// component. Bindings to the same property compose in declaration order.
struct LumeXParameterBinding {
    std::string parameter;     // user parameter name
    std::string emitterId;     // empty = every emitter
    std::string property;      // e.g. "spawnRate", "spriteSize", "volumetric.emission"
    LumeXBindingOp op = LumeXBindingOp::Multiply;
    f32 scale = 1.0f;
    f32 offset = 0.0f;
};

struct LumeXSystemAsset {
    u32 version = 1;
    std::string name = "LumeXSystem";
    f32 warmupTime = 0.0f;
    // Simulation speed of the effect itself (time dilation): 2 runs twice as
    // fast, 0.5 in slow motion, 0 freezes it. Multiplies the component's
    // Playback Speed; the simulation substeps so fast playback stays stable.
    f32 playbackRate = 1.0f;
    f32 fixedTimestep = 1.0f / 60.0f;
    u32 maxSubsteps = 4;
    bool deterministic = false;
    u32 randomSeed = 1337;
    std::vector<LumeXEmitterAsset> emitters;
    std::unordered_map<std::string, ParameterValue> userParameters;
    std::vector<LumeXUserParameterInfo> userParameterInfo;  // display order
    std::vector<LumeXParameterBinding> parameterBindings;

    SerialValue Serialize() const;
    static bool Deserialize(const SerialValue& root, LumeXSystemAsset& out);

    // Built-in production templates
    static LumeXSystemAsset MakeTemplate(std::string_view templateName);
};

struct LumeXModuleAsset {
    u32 version = 1;
    std::string name = "CustomModule";
    ExecutionStage stage = ExecutionStage::ParticleUpdate;
    std::string expression;
};

struct LumeXFunctionAsset {
    u32 version = 1;
    std::string name = "CustomFunction";
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
};

struct LumeXParameterCollectionAsset {
    u32 version = 1;
    std::string name = "LumeXParameters";
    std::unordered_map<std::string, ParameterValue> parameters;
};

struct LumeXEffectTypeAsset {
    u32 version = 1;
    std::string name = "DefaultEffectType";
    f32 maxCullDistance = 150.0f;
    QualityLevel minQuality = QualityLevel::Low;
    bool allowPooling = true;
};

struct LumeXSimulationCacheAsset {
    u32 version = 1;
    std::string name = "SimulationCache";
    f32 sampleRateHz = 30.0f;
    u32 frameCount = 0;
};

// A baked 3D grid of vectors sampled by emitters as a flow/force field (wind
// tunnels, tornadoes, directed turbulence) — the Niagara "Vector Field" model.
// Vectors are laid out x-fastest: index = x + y*dimX + z*dimX*dimY. The field
// occupies local space [-boundsHalfExtents, +boundsHalfExtents] centered on its
// placement origin; Sample trilinearly interpolates and clamps to the edges.
struct LumeXVectorFieldAsset {
    u32 version = 1;
    std::string name = "VectorField";
    u32 dimX = 8, dimY = 8, dimZ = 8;
    Math::Vec3 boundsHalfExtents{5.0f, 5.0f, 5.0f};
    std::vector<Math::Vec3> vectors;

    bool IsValid() const {
        return dimX > 0 && dimY > 0 && dimZ > 0 &&
               vectors.size() == static_cast<usize>(dimX) * dimY * dimZ;
    }
    // Trilinear sample at a position in the field's local space (origin-centered).
    // Returns zero when the field is empty/invalid. Edges clamp (no wrap).
    Math::Vec3 Sample(const Math::Vec3& localPos) const;

    SerialValue Serialize() const;
    static bool Deserialize(const SerialValue& root, LumeXVectorFieldAsset& out);

    // Bake a divergence-free curl-noise field — a ready-made turbulence volume.
    static LumeXVectorFieldAsset GenerateCurlNoise(u32 dim, const Math::Vec3& halfExtents,
                                                   f32 frequency, u32 octaves, u32 seed);
};

// --- Vector field resolution (host side) -----------------------------------
// The runtime does no file I/O; the host resolves each emitter's
// vectorFieldPath to a baked field and passes them via SpawnDesc. These helpers
// implement the standard resolution so every host (scene, editor preview,
// scripting) behaves identically:
//   - "curl" or "curl:<freq>:<octaves>:<dim>:<halfExtent>" bakes a curl-noise
//     turbulence field (GenerateCurlNoise), seeded deterministically by path;
//   - an existing JSON file on disk (e.g. a .lvf) is loaded and deserialized;
//   - anything else returns an invalid (inert) field.
LumeXVectorFieldAsset ResolveLumeXVectorField(const std::string& path);

// Fill `out` with every distinct field referenced by the system's emitters
// (non-empty path, intensity != 0). Invalid resolutions are skipped.
void ResolveLumeXVectorFields(const LumeXSystemAsset& asset,
                              std::unordered_map<std::string, LumeXVectorFieldAsset>& out);

}  // namespace Luma::LumeX

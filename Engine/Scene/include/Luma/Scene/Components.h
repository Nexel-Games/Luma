#pragma once

#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/ProMesh/EditableMesh.h"
#include "Luma/ProMesh/Primitives.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/Asset/AssetId.h"

// Core scene components stored in the ECS registry. More components (Camera,
// Light, Collider, ...) are added as their subsystems come online.

namespace Luma {

struct NameComponent {
    std::string name;
};

// Editor-only viewport hide. Not written by the scene serializer, so a reload
// shows the actor again.
struct EditorHiddenComponent {};

struct TransformComponent {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 rotationEuler{0.0f, 0.0f, 0.0f};  // degrees
    Math::Vec3 scale{1.0f, 1.0f, 1.0f};

    Math::Mat4 Matrix() const {
        using namespace Math;
        return Translate(position) * RotateY(Radians(rotationEuler.y)) *
               RotateX(Radians(rotationEuler.x)) *
               RotateZ(Radians(rotationEuler.z)) * Scale(scale);
    }
};

// Marks an entity as drawing a mesh with a PBR material.
// Can use built-in primitives or loaded mesh assets.
struct MeshRendererComponent {
    // Built-in primitive (drawn while `mesh` is empty or fails to load)
    MeshPrimitive primitive = MeshPrimitive::Cube;

    // Static mesh asset as a virtual path ("/Game/.../SM_Rock"); empty draws
    // `primitive`. Saved with the scene, like the material slots.
    std::string mesh;
    bool skeletal = false;

    // Material overrides, one per mesh section, as virtual asset paths
    // (/Game/...). An empty or missing slot uses the mesh's own material for
    // that section (the Default Material for primitives); slots beyond the
    // mesh's section count are kept (a mesh swap may need them) but unused.
    std::vector<std::string> materials;

    // Extra skeletal mesh assets rendered as parts of the same actor. They
    // share this entity's transform and animation player.
    std::vector<std::string> additionalSkeletalMeshes;

    // Lumenite GI participation
    bool affectGI = true;
    f32 emissiveGIBoost = 1.0f;

    // Check if using mesh asset or primitive
    bool UsesMeshAsset() const { return !mesh.empty(); }
};

// Landscape asset blending (opt-in): add this to a mesh so that where it meets
// the ground, its surface inherits the landscape's and it looks embedded rather
// than placed on top. The editor compiles a blended variant of the mesh's
// material; the contact mask uses world height from the landscape surface cache.
// A game without terrain simply never adds this component.
struct LandscapeAssetBlendComponent {
    f32 distance = 0.75f;      // metres of vertical gap the blend fades over
    f32 strength = 0.76f;      // maximum blend toward the landscape (0..1)
    f32 falloff = 2.0f;        // higher hugs the ground more tightly
    bool baseColor = true;     // blend channels
    bool roughness = true;
    // Fallback surface the base blends toward where the terrain texture is not
    // available (off the landscape footprint).
    Math::Vec3 terrainColor{0.45f, 0.38f, 0.30f};
};

// Editable height-field terrain. Heights are stored in row-major vertex order;
// the editor rebuilds the render mesh after a sculpt stroke. Keeping the source
// samples in the scene makes landscapes portable and deterministically editable.
// A paint/target layer of the landscape (Unreal: Landscape Layer Info). The
// names follow the landscape material's layers (Grass, Rock, Snow, ...).
struct LandscapeLayer {
    std::string name = "Base";
    std::string material;  // optional layer material / layer info asset (virtual path)
    bool visible = true;
};

// A landscape (Unreal's ALandscape + its streaming proxies), modelled on the
// Unreal component/section layout: `componentsX * componentsY` components of
// `sectionSize x sectionSize` quads, one shared heightmap of
// (componentsX * sectionSize + 1) x (componentsY * sectionSize + 1) u16 samples.
// Components are grouped into World Partition streaming proxies of
// `gridSize x gridSize` components; proxies further than streamingDistance
// from the viewer are not resident. Heights live in the level (encoded text),
// as Unreal keeps landscape data in the level's packages.
struct LandscapeComponent {
    u32 sectionSize = 63;            // quads per component side (7, 15, 31, 63, 127, 255)
    u32 componentsX = 8;             // components along X
    u32 componentsY = 8;             // components along Z
    f32 quadSize = 1.0f;             // metres per quad (Unreal Scale X/Y = 100)
    f32 heightScale = 256.0f;        // metres for the full positive height range (Scale Z = 100)
    u32 gridSize = 2;                // World Partition Grid Size: components per proxy side
    u32 regionSize = 16;             // World Partition Region Size (components)
    f32 streamingDistance = 1024.0f; // proxies beyond this (metres) unload
    std::string material;            // landscape material (virtual path, "" = default)
    std::string heightData;          // TerrainIO::EncodeHeights of the u16 heightmap
    std::vector<LandscapeLayer> layers;  // hand-painted weight layers (none until added)
    u64 revision = 1;                // transient mesh invalidation counter

    u32 VertsX() const { return componentsX * sectionSize + 1; }
    u32 VertsY() const { return componentsY * sectionSize + 1; }
    f32 ExtentX() const { return static_cast<f32>(componentsX * sectionSize) * quadSize; }
    f32 ExtentY() const { return static_cast<f32>(componentsY * sectionSize) * quadSize; }
};

// A native, editable polygon mesh authored with ProMesh. The editable topology
// is the source of truth; the render mesh (triangles, split normals, material
// sections) is derived and rebuilt whenever `mesh.revision` changes. Material
// slots are virtual asset paths ("" = the Default Material).
struct ProMeshComponent {
    ProMesh::EditableMesh mesh;

    // Parametric primitive source. While `parametric` is true, `mesh` is a
    // regenerated copy of BuildPrimitive(primitiveKind, primitiveParams) and the
    // ProMesh panel shows editable shape properties (step count, radius, ...).
    // The first destructive topology edit (extrude, inset, delete, subdivide, a
    // geometry transform, ...) commits `mesh` to a free-form editable mesh and
    // clears `parametric`; this is one-way, mirroring Blender/Unreal primitives.
    bool parametric = false;
    ProMesh::PrimitiveKind primitiveKind = ProMesh::PrimitiveKind::Empty;
    ProMesh::PrimitiveParams primitiveParams{};

    // Editor display settings (persisted with the actor).
    bool showWireframe = true;
    bool showVertices = true;
    bool showFaces = false;
    bool castShadow = true;

    // Lumenite GI participation.
    bool affectGI = true;
    f32 emissiveGIBoost = 1.0f;

    // Optional source asset this mesh was converted from (virtual path).
    std::string sourceAsset;
};

// How a clip's root (hips) locomotion is handled:
//   None     - play as authored; a "with motion" clip slides the character
//              forward in place (the old behaviour).
//   InPlace  - strip the hips' horizontal travel so the clip animates on the
//              spot (for clips driven by a controller or motion matching).
//   Drive    - strip it from the pose and move the actor by it, so the
//              animation itself walks the character (root motion).
enum class RootMotionMode : u8 { None, InPlace, Drive };

struct AnimationPlayerComponent {
    std::string clip;
    bool playing = false;
    bool looping = true;
    f32 speed = 1.0f;
    f64 timeSeconds = 0.0;
    RootMotionMode rootMotion = RootMotionMode::None;
};

// Assigns a compiled Animation Blueprint asset to a skeletal mesh actor.  The
// editor owns the preview instance; only stable authoring settings are saved
// with the scene.
struct AnimationBlueprintComponent {
    std::string blueprint;
    bool playing = true;
    f32 speed = 1.0f;
};

// Minimal player-driven locomotion for a skeletal actor. Input is supplied by
// the active platform/game layer; the transient axes are deliberately not
// serialized with a scene.
struct CharacterControllerComponent {
    bool playerControlled = true;
    f32 moveSpeed = 3.5f;
    std::string speedParameter = "Speed";
    std::string movingParameter = "IsMoving";

    // Capsule + physics. When usePhysics is set and a physics system is active,
    // the character is a kinematic capsule: it collides with the world, is held
    // up by gravity (falls when unsupported), steps over small ledges and slides
    // along walls. With no physics system (or usePhysics off) it falls back to
    // the simple transform mover (no collision), so existing scenes still run.
    bool usePhysics = true;
    f32 capsuleHeight = 1.8f;    // total capsule height (m)
    f32 capsuleRadius = 0.35f;   // capsule radius (m)
    // Capsule centre relative to the entity transform. Mesh origins usually sit
    // at the feet, so the capsule is lifted by ~half its height to wrap the body
    // instead of sinking into the floor. Adjust to line the capsule up with the
    // character art.
    Math::Vec3 capsuleOffset{0.0f, 0.9f, 0.0f};
    f32 stepOffset = 0.35f;      // max step-up height (m)
    f32 slopeLimitDeg = 45.0f;   // max walkable slope
    f32 jumpSpeed = 5.0f;        // initial jump velocity (m/s)
    f32 airControl = 0.35f;      // steering authority while airborne (0..1)

    // --- Transient runtime state (not serialized) ---------------------------
    f32 inputForward = 0.0f;
    f32 inputRight = 0.0f;
    // World-space horizontal move direction for this step (magnitude <= 1); the
    // physics capsule consumes it (scaled by moveSpeed) instead of the simple
    // mover integrating the transform directly.
    Math::Vec3 desiredMove{0.0f, 0.0f, 0.0f};
    bool jumpRequested = false;  // edge-triggered; consumed by the physics step
    bool grounded = false;       // physics capsule rests on a surface this step
    bool physicsGoverned = false;// a physics system is driving this capsule
};

// Navigation authoring and runtime components. Their reflected fields are
// serialized with the scene; generated navigation remains scene-derived.
struct NavMeshBoundsVolumeComponent {
    Math::Vec3 boundsExtent{10.0f, 5.0f, 10.0f};
    bool enabled = true;
    bool buildOnLoad = true;
    bool autoRebuild = true;
    f32 cellSize = 0.20f;
    f32 agentRadius = 0.35f;
    f32 agentHeight = 1.8f;
    f32 maxStepHeight = 0.35f;
    f32 maxWalkableSlopeDegrees = 45.0f;
    bool showBounds = true;
    bool showNavigationMesh = true;
};

struct NavigationModifierComponent {
    Math::Vec3 boundsExtent{1.0f, 1.0f, 1.0f};
    bool enabled = true;
    bool excludeFromNavigation = false;
    f32 traversalCostMultiplier = 1.0f;
    f32 enteringCost = 0.0f;
};

struct NavigationObstacleComponent {
    Math::Vec3 boundsExtent{0.5f, 0.5f, 0.5f};
    bool enabled = true;
    bool dynamicObstacle = false;
    bool carveNavigation = true;
    f32 updateInterval = 0.25f;
};

// Connects two otherwise disconnected regions for jumps, doors, ladders, or
// scripted traversal. The link is included in the same generated data set as
// obstacle geometry, so regular path queries naturally select it.
struct NavigationLinkComponent {
    Math::Vec3 startOffset{-1.0f, 0.0f, 0.0f};
    Math::Vec3 endOffset{1.0f, 0.0f, 0.0f};
    bool enabled = true;
    bool bidirectional = true;
    f32 traversalCost = 1.0f;
};

enum class NavigationMovementStatus : u8 { Idle, PathPending, Moving, Paused, Repathing, Completed, Failed, Aborted };

struct NavigationAgentComponent {
    f32 agentRadius = 0.35f;
    f32 agentHeight = 1.8f;
    f32 maxStepHeight = 0.35f;
    f32 maxWalkableSlopeDegrees = 45.0f;
    f32 maxMovementSpeed = 3.5f;
    f32 acceleration = 8.0f;
    f32 deceleration = 10.0f;
    f32 turnSpeed = 540.0f;
    f32 acceptanceRadius = 0.15f;
    bool allowPartialPath = false;
    bool autoRepath = true;
    f32 repathInterval = 0.5f;
    bool enableAvoidance = true;
    f32 avoidanceRadius = 0.7f;
    f32 avoidancePriority = 0.5f;
    // Runtime state (intentionally omitted from serialized authoring behavior).
    Math::Vec3 currentDestination{};
    NavigationMovementStatus movementStatus = NavigationMovementStatus::Idle;
    bool hasValidPath = false;
    f32 remainingDistance = 0.0f;
    std::vector<Math::Vec3> pathPoints;  // transient, generated per request
    bool moveRequested = false;
};

struct PathFollowingComponent {
    bool paused = false;
    u32 currentWaypoint = 0;
    f32 stuckTimeout = 2.0f;
    f32 secondsWithoutProgress = 0.0f;
    f32 lastRemainingDistance = 0.0f;
};

// A transient editor/runtime pose supplied by an AnimationInstance. It is
// consumed by the skeletal scene bridge and is not serialized with scenes.
struct AnimationPoseOverrideComponent {
    std::vector<Math::Mat4> localTransforms;
};

// Editor-visible node in an imported skeletal hierarchy. The joint index maps
// this scene node back to the immutable skeleton asset used by skinning.
struct SkeletonJointComponent {
    std::string skeletonAsset;
    u32 jointIndex = 0;
    bool overrideAnimation = false;
};

enum class CanvasRenderMode : u8 { ScreenSpaceOverlay, ScreenSpaceCamera, WorldSpace };
enum class CanvasScaleMode : u8 { ConstantPixelSize, ScaleWithScreenSize, ConstantPhysicalSize };
enum class CanvasLifetime : u8 { Scene, Owner, Persistent };
enum class CanvasInputPolicy : u8 { PassThrough, Receive, BlockGameplay };

// Serialized scene configuration for a Canvas. The live Canvas Instance handle
// is owned by the runtime UI scene service and is intentionally not stored here.
struct CanvasComponent {
    std::string asset;        // virtual path to a .lcanvas asset; empty = unsaved document
    CanvasRenderMode renderMode = CanvasRenderMode::ScreenSpaceOverlay;
    CanvasScaleMode scaleMode = CanvasScaleMode::ScaleWithScreenSize;
    CanvasLifetime lifetime = CanvasLifetime::Scene;
    CanvasInputPolicy inputPolicy = CanvasInputPolicy::Receive;
    std::string targetCamera; // stable scene reference boundary; resolved by the runtime service
    i32 sortOrder = 0;
    bool instantiateOnStart = true;
    bool visibleOnStart = true;
    bool updateWhilePaused = false;
    f32 pixelsPerUnit = 100.0f;
};

// Assigns an XGraph Blueprint (.lxgraph) to an actor. The XGraph scene system
// loads and compiles the asset when play begins and drives its BeginPlay /
// Tick / Fixed Tick / EndPlay entry points with this entity as the owner; the
// component itself is pure authoring data.
struct XGraphComponent {
    std::string graph;             // XGraph Blueprint asset virtual path (no extension)
    bool enabled = true;           // run the graph at all
    bool runOnBeginPlay = true;    // fire BeginPlay entries when play starts
    bool runOnTick = true;         // fire Tick entries every frame
};

// A spawn point that stands in for the player in the authored scene (our take on
// Unreal's PlayerStart). Instead of placing a character actor in the scene, you
// drop a Start Position and fill its slots — skeletal mesh, Animation Blueprint,
// controller graph and (optional) input asset. When Play begins the spawn system
// instantiates the character at this actor's transform with a physics
// CharacterController, so the authored scene stays free of a placed character.
struct StartPositionComponent {
    std::string characterMesh;        // skeletal mesh virtual path
    std::string animationBlueprint;   // Animation Blueprint virtual path
    std::string controllerGraph;      // XGraph controller virtual path
    std::string inputAsset;           // Input Action asset (.linput) virtual path
    std::string defaultActionMap = "Player";
    f32 moveSpeed = 3.5f;             // move speed given to the spawned controller
    bool spawnOnPlay = true;
};

// Drives an entity from player input during Play (the built-in ControllerSystem
// reads it). Position/rotation live on the Transform; this component only tunes
// how input moves them. Attach it to a Camera for a first-person/fly game view,
// or to any entity to push it around. If a scene has a primary Camera but no
// Controller, Play attaches one with these defaults so the scene is playable out
// of the box (the authored scene is untouched — Play runs on a copy).
struct ControllerComponent {
    bool enabled = true;
    f32 moveSpeed = 6.0f;          // metres per second
    f32 sprintMultiplier = 3.0f;   // speed scale while the Sprint action is held
    f32 lookSensitivity = 0.15f;   // degrees of rotation per pixel of mouse motion
    // When true, mouse-look only applies while the right mouse button is held
    // (so the cursor is free otherwise). When false, the mouse always looks.
    bool holdRightMouseToLook = true;
    bool invertY = false;          // invert vertical mouse-look
    bool moveOnGroundPlane = false; // keep motion horizontal (ignore pitch for forward)
};

// Follows a target entity (found by its Name) with a position offset and an
// optional look-at, during Play. Attach to a Camera for a third-person or
// top-down view: the follow system updates the camera's Transform each frame so
// it trails the player without any parenting. Position/rotation live on the
// Transform; this only describes how to track the target.
struct CameraFollowComponent {
    bool enabled = true;
    std::string targetName;                       // the Name of the entity to follow ("" = off)
    Math::Vec3 offset{0.0f, 3.0f, -6.0f};         // camera position relative to the target (m)
    // When true the offset rotates with the target's yaw, so the camera stays
    // behind as the target turns (classic third-person). When false the offset is
    // in world space (good for a fixed top-down view).
    bool offsetInTargetSpace = false;
    bool lookAtTarget = true;                      // aim the camera at the target each frame
    Math::Vec3 lookAtOffset{0.0f, 1.0f, 0.0f};    // aim point above the target's origin (m)
    f32 positionSmoothing = 12.0f;                 // approach rate per second (0 = snap instantly)
};

// --- Audio -----------------------------------------------------------------

// Authoring mirrors of the runtime audio enums (Luma::Audio). Kept here so the
// Scene module stays independent of the Audio module; the Audio scene system
// maps these to Luma::Audio::AttenuationModel / SpatializationMode.
enum class AudioSpatialization : u8 { Is2D, Is3D };
enum class AudioAttenuationModel : u8 { None, Inverse, Linear, Exponential };

// Plays a Sound asset from this actor (our take on Unreal's Audio Component).
// Drag a sound onto it (or pick one), choose the mixer bus it routes to, set
// volume/pitch/loop, and whether it plays automatically when the scene starts
// ("Play On Wake"). A 3D source is positioned at the actor and attenuated by
// distance from the listener; a 2D source plays non-positionally (music, UI).
// Only authoring data is stored here; the live voice is owned by the Audio
// scene system (keyed by entity), so nothing runtime-only is serialized.
struct AudioSourceComponent {
    std::string sound;             // Sound asset virtual path ("/Game/.../S_Shot"); empty = silent
    std::string bus = "SFX";       // mixer bus name this source routes to ("Master" = root)

    f32 volume = 1.0f;             // linear volume multiplier (0..2)
    f32 pitch = 1.0f;              // playback rate / pitch (0.1..4)
    bool loop = false;             // restart when the sound finishes
    bool playOnWake = true;        // start automatically when play begins
    bool stream = false;           // stream from disk (long music/ambience) vs. decode
    f32 fadeInSeconds = 0.0f;      // fade the volume up over this many seconds on start
    i32 priority = 0;              // higher survives voice stealing at the polyphony cap

    // Spatialization.
    AudioSpatialization spatialization = AudioSpatialization::Is3D;
    f32 pan = 0.0f;                // 2D stereo pan (-1 left .. +1 right)

    // Distance attenuation (3D).
    AudioAttenuationModel attenuationModel = AudioAttenuationModel::Inverse;
    f32 minDistance = 1.0f;        // full volume within this radius (metres)
    f32 maxDistance = 100.0f;      // attenuated to the floor beyond this (metres)
    f32 attenuationRolloff = 1.0f; // curve strength (Inverse/Exponential)
    f32 dopplerFactor = 1.0f;      // pitch shift from relative motion (0 = off)
};

// Marks the entity whose transform is the ears of the world — the point 3D
// sources are heard relative to. The Audio scene system uses the active
// listener; with none present it falls back to the primary camera, so a default
// scene still has audio. Usually added to the Camera.
struct AudioListenerComponent {
    bool active = true;  // when several exist, the first active one is used
};

// A camera. Its position/orientation come from the entity's Transform; this
// component supplies the projection. `primary` marks the camera the game view
// renders through (the editor keeps its own separate fly camera).
enum class ProjectionType { Perspective, Orthographic };

struct CameraComponent {
    ProjectionType projection = ProjectionType::Perspective;
    f32 fovYDegrees = 60.0f;   // perspective vertical field of view
    f32 orthoHeight = 10.0f;   // orthographic view height in world units
    f32 nearZ = 0.1f;
    f32 farZ = 1000.0f;
    bool primary = true;

    // Vulkan clip (0..1 depth, Y-flipped for perspective) — see Math::Perspective.
    Math::Mat4 ProjectionMatrix(f32 aspect) const {
        using namespace Math;
        if (projection == ProjectionType::Orthographic) {
            f32 h = orthoHeight * 0.5f;
            f32 w = h * aspect;
            return Ortho(-w, w, -h, h, nearZ, farZ);
        }
        return Perspective(Radians(fovYDegrees), aspect, nearZ, farZ);
    }
};

// A light source. Position comes from the entity's Transform; the aim
// (spot/directional) comes from its rotation. A Directional light is the
// scene's sun: the scene builder uses its direction/color/intensity + disk
// settings to drive the sky atmosphere, the sun disk, and the directional
// light in every renderer (forward + deferred).
enum class LightType { Directional, Point, Spot, Tube, Rect };

struct LightComponent {
    LightType type = LightType::Directional;
    Math::Vec3 color{1.0f, 0.96f, 0.9f};
    f32 intensity = 3.0f;        // lighting scale (sun: also sky + IBL)
    f32 range = 14.0f;           // point/spot falloff distance
    f32 innerAngleDeg = 22.0f;   // spot: full-bright cone half-angle
    f32 outerAngleDeg = 30.0f;   // spot: cutoff half-angle

    // --- Sun disk (directional only) ---
    f32 sunDiskSizeDeg = 1.5f;   // sun angular diameter
    f32 sunDiskIntensity = 1.0f; // sun-disk brightness multiplier

    // --- Attenuation (point/spot/tube; physical inverse-square falloff) ---
    f32 attenuationRadius = 14.0f;  // radius where the light reaches zero
    f32 attenuationPower = 2.0f;    // falloff exponent (2 = inverse square)
    f32 length = 2.52f;             // tube/rect: emitter length (world units)

    // --- Area shape (LTC). Small defaults so a tube/area light reads correctly;
    //     set sourceRadius to 0 for a hard point light. ---
    f32 sourceRadius = 0.1f;        // point/spot: sphere radius; tube: tube radius
    f32 rectWidth = 1.0f;           // rect area light: width (world units)
    f32 rectHeight = 1.0f;          // rect area light: height (world units)

    // One-sided emission: point/tube lights emit only into the hemisphere the
    // entity faces (local +Z, the Inspector Direction), instead of all around.
    // Lets a tube/point light focus its light in a direction (ceiling fixture).
    bool oneSided = false;

    // --- Shadows ---
    bool castShadows = true;
    i32 shadowMapSize = 2048;    // shadow map resolution (per cascade for sun)
    f32 shadowBias = 0.0015f;    // depth bias (scaled by cascade distance)
    f32 normalBias = 0.02f;      // normal-offset bias (shadow acne on slopes)
    f32 shadowSoftness = 1.6f;   // PCSS penumbra size (bigger = softer)

    // --- Cascaded shadow maps (directional only) ---
    i32 cascadeCount = 4;        // 1..4 frustum-split cascades
    f32 shadowDistance = 80.0f;  // max world distance the cascades cover
    f32 cascadeSplitLambda = 0.6f;  // 0 = uniform splits, 1 = logarithmic

    // --- Lumenite GI ---
    bool affectGI = true;
    f32 indirectLightingIntensity = 1.0f;
};

// Drives the world's sky/atmosphere and ambient lighting. Attached by default
// to an Environment game object. The renderer evaluates a physically based
// single-scattering atmosphere (Rayleigh + Mie + ozone) from these values (see
// Luma::SkyParams / the Vulkan sky pass) — Unreal-SkyAtmosphere-style controls.
// The sun itself lives on a directional LightComponent; the scene builder wires
// that light's direction/color/disk into the sky here.
struct EnvironmentComponent {
    // --- Atmosphere (physical single scattering) ---
    bool skyEnabled = true;
    Math::Vec3 rayleighScattering{5.8e-6f, 13.6e-6f, 33.1e-6f};  // per meter
    f32 rayleighScaleHeight = 8000.0f;   // meters
    f32 mieScattering = 3.996e-6f;       // per meter
    f32 mieAbsorption = 4.4e-6f;         // per meter
    f32 mieScaleHeight = 1200.0f;        // meters
    f32 mieAnisotropy = 0.8f;            // Henyey-Greenstein phase g
    f32 ozoneScale = 1.0f;               // ozone layer density multiplier

    // --- Sky post-processing ---
    f32 skyIntensity = 1.0f;             // sky radiance scale (also scales the sky light)
    f32 saturation = 1.25f;              // saturation boost
    f32 exposure = 2.4f;                 // visible sky background brightness only (not lighting)
    Math::Vec3 skyTint{1.0f, 1.0f, 1.0f};

    // --- Ground & ambient ---
    Math::Vec3 groundColor{0.11f, 0.12f, 0.14f};   // below the horizon
    f32 iblIntensity = 1.0f;                       // ambient / image-based light
};

// Post Process Volume component — UE5-style post-process settings that override
// the renderer's defaults when this entity's PostProcessComponent is active.
// Attach to an entity with a Transform (position/rotation define the volume bounds;
// scale defines the volume extent). Priority determines which volume wins when
// multiple volumes overlap (higher = takes precedence).
// A post-process material in a volume's stack (Unreal: Post Process
// Materials / blendables). The material's own Blendable Location and
// Priority decide where in the post chain it runs.
struct PostProcessMaterial {
    std::string material;  // virtual path of a Post Process domain material
    f32 weight = 1.0f;     // 0..1 blend of its output over its input
    bool enabled = true;
};

struct PostProcessComponent {
    bool enabled = true;
    i32 priority = 0;              // higher wins when volumes overlap
    f32 blendRadius = 500.0f;      // world-unit blend distance outside the volume
    f32 blendWeight = 1.0f;        // 0..1 overall influence of this volume

    // --- Post Process Materials ---
    std::vector<PostProcessMaterial> materials;

    // --- Bloom ---
    bool bloomEnabled = true;
    f32 bloomIntensity = 0.3f;     // overall bloom multiplier
    f32 bloomThreshold = 1.0f;     // luminance threshold for bloom
    f32 bloomSoftThreshold = 0.5f; // knee width above threshold
    i32 bloomPasses = 5;           // downsample/upsample chain length (3..7)
    Math::Vec3 bloomTint{1.0f, 1.0f, 1.0f};  // color tint applied to bloom

    // --- Tone Mapping ---
    enum class ToneMapper : u8 { ACES, Reinhard, AgX, Linear };
    ToneMapper toneMapper = ToneMapper::ACES;
    f32 exposure = 1.0f;           // manual exposure compensation
    bool autoExposure = true;      // eye adaptation (luminance histogram); on by default like Unreal
    f32 autoExposureSpeed = 3.0f;  // adaptation speed (higher = faster; darkening runs at 1/3)
    f32 autoExposureMin = 0.03f;   // min average scene luminance adapted to (UE "Min Brightness")
    f32 autoExposureMax = 16.0f;   // max average scene luminance adapted to (UE "Max Brightness")
    f32 whitePoint = 10.0f;        // not used by the renderer yet

    // --- Ambient Occlusion ---
    bool ssaoEnabled = false;
    f32 ssaoRadius = 50.0f;        // world-space sample radius
    f32 ssaoIntensity = 1.0f;      // darkness multiplier
    f32 ssaoPower = 2.0f;          // distance falloff exponent
    f32 ssaoBias = 0.025f;         // depth bias to prevent self-occlusion
    i32 ssaoSamples = 16;          // sample count (quality)

    // --- Screen Space Reflections ---
    bool ssrEnabled = false;
    f32 ssrIntensity = 1.0f;       // reflection strength
    f32 ssrMaxDistance = 200.0f;    // max ray march distance
    i32 ssrSteps = 64;             // ray march step count
    f32 ssrThickness = 0.5f;       // depth thickness test

    // --- Motion Blur ---
    bool motionBlurEnabled = false;
    f32 motionBlurAmount = 0.5f;   // per-object blur strength
    f32 motionBlurMax = 1.0f;      // max blur length in screen pixels
    i32 motionBlurSamples = 12;    // directional samples per pixel

    // --- Depth of Field ---
    enum class DOFMethod : u8 { None, Gaussian, CircleBokeh };
    DOFMethod dofMethod = DOFMethod::None;
    f32 dofFocalDistance = 100.0f;  // focus distance from camera
    f32 dofFocalRadius = 10.0f;    // in-focus region depth
    f32 dofNearBlur = 5.0f;        // near-blur start distance
    f32 dofFarBlur = 100.0f;       // far-blur start distance
    f32 dofScale = 1.0f;           // overall DOF intensity
    i32 dofBokehSamples = 16;      // circle-of-confusion samples
    Math::Vec2 dofBokehShape{1.0f, 1.0f};  // hex shape (1,1 = circle)

    // --- Color Grading ---
    bool colorGradingEnabled = false;
    f32 colorGradingSaturation = 1.0f;
    f32 colorGradingContrast = 1.0f;
    f32 colorGradingGamma = 1.0f;  // 1.0 = neutral (enabling grading is a no-op until adjusted)
    Math::Vec3 colorGradingTint{1.0f, 1.0f, 1.0f};  // color multiply
    f32 colorGradingTemperature = 0.0f;   // -1..1 (blue..yellow shift)
    f32 colorGradingTintStrength = 0.0f;  // 0..1 strength of the tint

    // --- Vignette ---
    bool vignetteEnabled = false;
    f32 vignetteIntensity = 0.4f;  // strength (0 = off, 1 = full black edges)
    f32 vignetteRadius = 0.5f;     // inner radius where vignette starts
    f32 vignetteFalloff = 0.5f;    // smoothness of the falloff

    // --- Lumenite Global Illumination ---
    bool lumeniteGIEnabled = true;
    f32 lumeniteIndirectIntensity = 1.0f;
    Math::Vec3 vignetteColor{0.0f, 0.0f, 0.0f};  // edge color

    // --- Chromatic Aberration ---
    bool chromaticAberrationEnabled = false;
    f32 chromaticAberrationIntensity = 0.5f;  // RGB offset strength

    // --- Film Grain ---
    bool filmGrainEnabled = false;
    f32 filmGrainIntensity = 0.3f;  // grain visibility
    f32 filmGrainSize = 1.0f;       // grain scale

    // --- Lens Flares ---
    bool lensFlaresEnabled = false;
    f32 lensFlaresIntensity = 1.0f;
    f32 lensFlaresThreshold = 5.0f; // brightness threshold
};

}  // namespace Luma

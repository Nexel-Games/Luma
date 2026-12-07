#pragma once

#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

struct FluidDomainComponent {
    bool enabled = true;
    u32 maxParticles = 8192;
    Math::Vec3 boundsHalfExtents{3.0f, 2.0f, 3.0f};
    f32 particleSpacing = 0.14f;
    f32 smoothingRadius = 0.28f;
    f32 particleRadius = 0.10f;
    Math::Vec3 initialFillHalfExtents{1.2f, 0.7f, 1.2f};
    bool initializeFilled = true;
    bool visible = true;
    Math::Vec3 debugColor{0.08f, 0.48f, 0.95f};
    std::string surfaceMaterial = "/Game/Materials/Waterscape/M_Waterscape_Water";
    u32 activeParticles = 0;
};

// Open ocean of the fluid system: a GPU spectral (FFT) wave surface out to the
// horizon, shaded with the fluid water optics. The wind sets the sea state.
// Particle splashes where bodies interact with it come from fluid domains.
struct FluidOceanComponent {
    bool enabled = true;
    f32 windSpeed = 10.0f;                  // m/s
    f32 windDirectionDegrees = 15.0f;       // 0 = towards +X, 90 = towards +Z
    f32 waveHeightScale = 1.0f;
    f32 choppiness = 1.0f;                  // sharp crests (horizontal displacement)
    f32 timeScale = 1.0f;
    f32 whitecaps = 1.0f;                   // foam where crests fold
    f32 reflectionIntensity = 1.0f;
    // Water look (colours, clarity, refraction): a water material asset with
    // the water parameters (Shallow/Deep Color + Opacity, Depth Fade Distance,
    // Absorption, Index Of Refraction, Water Roughness, Contact Foam ...).
    std::string surfaceMaterial = "/Engine/Materials/Water/M_Ocean_Clear";
    // Wave spectrum.
    f32 fetchKm = 300.0f;                   // open water the wind has blown over
    f32 peakEnhancement = 3.3f;             // JONSWAP gamma (1 = fully developed)
    f32 directionalSpread = 2.0f;           // cos^n exponent: higher = waves aligned with the wind
    f32 crossWaves = 0.1f;                  // energy travelling in every direction
    f32 waterDepth = 0.0f;                  // m, 0 = deep ocean
    f32 smallWaveCutoff = 0.005f;           // m, shortest waves kept
    u32 seed = 0;
    // Swell: long waves from a distant storm, independent of the local wind.
    f32 swellHeight = 0.0f;                 // m (significant height)
    f32 swellPeriod = 12.0f;                // s
    f32 swellDirectionDegrees = 0.0f;
    // Foam.
    f32 foamThreshold = 0.3f;               // how easily crests break (higher = more)
    f32 foamLifetime = 2.2f;                // s
    Math::Vec3 foamColor{0.9f, 0.9f, 0.9f};
    f32 foamDetailScale = 1.0f;
    // Shading.
    f32 sunGlitter = 1.0f;
    f32 subsurfaceScattering = 1.0f;
    f32 normalStrength = 1.0f;
    f32 horizonFogDistance = 9000.0f;       // m
};

// Makes a dynamic rigid body (RigidBody + Box/Sphere collider) float on the
// fluid ocean: Archimedes buoyancy from the real wave surface, sampled at
// eight hull probes so the body pitches and rolls with the waves, plus water
// drag. Probe volume comes from the collider (or volumeOverride).
struct FluidBuoyancyComponent {
    bool enabled = true;
    // Default (useMass off): the body floats with `floatLevel` of its hull
    // under water whatever its RigidBody mass, so Rigid Body + collider +
    // Fluid Buoyancy floats with no tuning. useMass: real Archimedes from the
    // body's mass and waterDensity (light bodies float high, heavy ones sink).
    f32 floatLevel = 0.5f;               // 0..1, fraction under water at rest (auto)
    bool useMass = false;
    f32 buoyancy = 1.0f;                 // multiplier on the displaced-water force
    f32 waterDensity = 1025.0f;          // kg/m^3 (sea water), useMass only
    f32 linearDrag = 1.0f;               // 1/s while fully submerged
    f32 angularDrag = 1.0f;              // 1/s while fully submerged
    f32 volumeOverride = 0.0f;           // m^3, 0 = from the collider
    f32 submergedFraction = 0.0f;        // runtime output
};

// Shallow water: a water body of depth-averaged water simulated on the GPU
// (shallow-water equations) and drawn as a surface with ocean-style optics -
// rivers, lakes, ponds, floods, dam breaks. A river / lake takes its shape
// from the SplineComponent on the same actor, which the user places by
// clicking in the viewport ("Create New River / Lake Body"), then "Generate
// Water Body" turns on the water (and, with affectLandscape, carves the
// landscape under the spline: raising the spline raises the terrain, lowering
// it digs in). A rectangle needs no spline. The bed is the landscape under the
// body (or the floor at the entity's height), shaped by the spline and raised
// by the static colliders inside it (rocks, banks, dams), so water flows
// downhill and around obstacles. Water Sources / Drains add and remove water;
// floating bodies ride the current and drag the water.
enum class ShallowWaterShape : u32 { Rectangle = 0, River = 1, Lake = 2 };

struct FluidShallowWaterComponent {
    bool enabled = true;
    u32 shape = static_cast<u32>(ShallowWaterShape::River);
    // River: the spline runs along the water surface, upstream first. Lake:
    // the closed spline is the shoreline at the entity's height (the surface).
    // Legacy: points saved on the component before SplineComponent existed;
    // moved onto the actor's SplineComponent on load (always empty after).
    std::vector<Math::Vec3> splinePoints;
    bool generated = false;              // river / lake: the water body was generated from its spline
    bool affectLandscape = true;         // carve / raise the landscape along the spline
    f32 bankFalloff = 6.0f;              // m over which the shaped terrain blends back into the landscape
    // Landscape heights this body replaced (restored before re-shaping and
    // when the body is removed): "landscapeEntityId,x0,z0,w,h;" + encoded u16
    // heights (Terrain::TerrainIO). Empty = the landscape is untouched.
    std::string landscapePatch;
    u32 regenerate = 0;                  // bumped by "Regenerate Water": restarts the simulation
    f32 matchSplineRate = 0.5f;          // 1/s: running water relaxes to the level its spline sets
    f32 removeOutsideRate = 0.5f;        // 1/s: water that spilled outside the shape drains away
    f32 width = 5.0f;                    // river channel width (m)
    f32 depth = 1.2f;                    // river channel / lake basin depth below the surface (m)
    f32 shoreWidth = 3.0f;               // lake: distance from the shore to full depth (m)
    f32 riverFlow = 2.0f;                // river: m^3/s in at the first point, out at the last
    bool followTerrain = true;           // the landscape under the body is its bed
    Math::Vec2 size{24.0f, 24.0f};       // rectangle: extent along X and Z (m)
    f32 cellSize = 0.2f;                 // simulation cell (m)
    f32 initialDepth = 0.5f;             // m of water over the floor at start
    Math::Vec2 initialVelocity{0.0f, 0.0f};
    Math::Vec2 floorSlope{0.0f, 0.0f};   // floor rise (m per m) along X and Z
    f32 bedRoughness = 0.02f;            // Manning n (smooth concrete 0.012, river 0.03-0.05)
    bool openPosX = false;               // open (outflow) edges; closed edges are walls
    bool openNegX = false;
    bool openPosZ = false;
    bool openNegZ = false;
    bool collidersShapeBed = true;       // static colliders in the region are part of the bed
    std::string surfaceMaterial = "/Engine/Materials/Water/M_Lake";
    f32 foamAmount = 1.0f;
    Math::Vec3 foamColor{0.95f, 0.97f, 1.0f};
    f32 waterVolume = 0.0f;              // runtime output (m^3)
};

// Water interaction: the object disturbs the Waterscape ocean where it touches
// the surface - capillary ring ripples, waterline foam, a Kelvin foam wake
// while it moves and an expanding impact ring + foam burst when it drops in.
// Works on anything with a transform (characters, kinematic movers, dynamic
// bodies); it does not float the object (that is Fluid Buoyancy, whose bodies
// interact automatically - add this to them only to tune the effect).
struct FluidWaterInteractionComponent {
    bool enabled = true;
    f32 radius = 0.0f;            // horizontal footprint (m), 0 = from the collider
    f32 rippleStrength = 1.0f;    // ring ripples
    f32 wakeStrength = 1.0f;      // Kelvin foam wake behind moving objects
    f32 foamStrength = 1.0f;      // waterline foam around the object
    f32 splashStrength = 1.0f;    // impact ring + foam burst on water entry
    bool inWater = false;         // runtime output
};

// Running water: an emitter is an inlet box (radius x transform scale) inside
// a fluid domain that pushes water with initialVelocity; a drain is a box where
// water leaves. Drained particles re-enter at an inlet, so a river, channel or
// waterfall flows continuously with a fixed particle budget.
struct FluidDrainComponent {
    bool enabled = true;
    Math::Vec3 halfExtents{0.5f, 0.5f, 0.5f};
};

struct FluidEmitterComponent {
    bool enabled = true;
    f32 emissionRate = 120.0f;
    f32 flowRate = 1.0f;          // m^3/s into a shallow-water region
    Math::Vec3 initialVelocity{0.0f, -0.5f, 0.0f};
    f32 radius = 0.25f;
};

}  // namespace Luma::Fluid

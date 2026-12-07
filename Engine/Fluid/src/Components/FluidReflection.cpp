#include "Luma/Fluid/Components/FluidReflection.h"
#include "Luma/Scene/ComponentReflection.h"

namespace Luma {
template <> const TypeInfo<Fluid::FluidDomainComponent>& GetTypeInfo<Fluid::FluidDomainComponent>() {
    static const TypeInfo<Fluid::FluidDomainComponent> info = [] { TypeBuilder<Fluid::FluidDomainComponent> b("FluidDomain");
        b.Property("enabled", &Fluid::FluidDomainComponent::enabled).Category("Simulation");
        b.Property("maxParticles", &Fluid::FluidDomainComponent::maxParticles).Category("Simulation").Range(1024, 65536);
        b.Property("boundsHalfExtents", &Fluid::FluidDomainComponent::boundsHalfExtents).Category("Bounds");
        b.Property("particleSpacing", &Fluid::FluidDomainComponent::particleSpacing).Category("Particles").Range(0.02, 1.0).Tooltip("Distance between initial particles; changing it resets the domain.");
        b.Property("smoothingRadius", &Fluid::FluidDomainComponent::smoothingRadius).Category("Particles").Range(0.02, 2.0).Tooltip("Neighbor radius for the fluid solver; changing it resets the domain.");
        b.Property("particleRadius", &Fluid::FluidDomainComponent::particleRadius).Category("Rendering").Range(0.01, 1.0).Tooltip("Rendered particle radius and collision radius; changing it resets the domain.");
        b.Property("initialFillHalfExtents", &Fluid::FluidDomainComponent::initialFillHalfExtents).Category("Initial State");
        b.Property("initializeFilled", &Fluid::FluidDomainComponent::initializeFilled).Category("Initial State");
        b.Property("visible", &Fluid::FluidDomainComponent::visible).Category("Rendering");
        b.Property("debugColor", &Fluid::FluidDomainComponent::debugColor).Category("Rendering").Color();
        b.Property("surfaceMaterial", &Fluid::FluidDomainComponent::surfaceMaterial).Category("Rendering").DisplayName("Water Material").Tooltip("Material graph asset used for fluid water optics.");
        b.Property("activeParticles", &Fluid::FluidDomainComponent::activeParticles).Category("Debugging").ReadOnly(); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidOceanComponent>& GetTypeInfo<Fluid::FluidOceanComponent>() {
    static const TypeInfo<Fluid::FluidOceanComponent> info = [] { TypeBuilder<Fluid::FluidOceanComponent> b("FluidOcean");
        b.Property("enabled", &Fluid::FluidOceanComponent::enabled).Category("Ocean");
        b.Property("windSpeed", &Fluid::FluidOceanComponent::windSpeed).Category("Wind").DisplayName("Wind Speed (m/s)").Range(0.5, 40.0).Tooltip("Sets the sea state: wave height and length.");
        b.Property("windDirectionDegrees", &Fluid::FluidOceanComponent::windDirectionDegrees).Category("Wind").DisplayName("Wind Direction (deg)").Range(-360.0, 360.0);
        b.Property("waveHeightScale", &Fluid::FluidOceanComponent::waveHeightScale).Category("Waves").Range(0.0, 4.0);
        b.Property("choppiness", &Fluid::FluidOceanComponent::choppiness).Category("Waves").Range(0.0, 2.5).Tooltip("Sharpens crests by horizontal displacement.");
        b.Property("timeScale", &Fluid::FluidOceanComponent::timeScale).Category("Waves").Range(0.0, 4.0);
        b.Property("whitecaps", &Fluid::FluidOceanComponent::whitecaps).Category("Foam").Range(0.0, 4.0);
        b.Property("reflectionIntensity", &Fluid::FluidOceanComponent::reflectionIntensity).Category("Shading").Range(0.0, 2.0);
        b.Property("surfaceMaterial", &Fluid::FluidOceanComponent::surfaceMaterial).Category("Water").DisplayName("Water Material").Tooltip("Water material: colour, clarity (see-through depth), absorption, refraction and contact foam. Engine presets in /Engine/Materials/Water.");
        b.Property("fetchKm", &Fluid::FluidOceanComponent::fetchKm).Category("Waves").DisplayName("Fetch (km)").Range(0.5, 2000.0).Tooltip("Distance of open water the wind has blown over: short fetch = small, steep, young waves; long fetch = big developed seas.");
        b.Property("peakEnhancement", &Fluid::FluidOceanComponent::peakEnhancement).Category("Waves").Range(1.0, 7.0).Tooltip("JONSWAP peak enhancement: 1 = fully developed sea, higher = more energy in the dominant wave.");
        b.Property("directionalSpread", &Fluid::FluidOceanComponent::directionalSpread).Category("Waves").Range(1.0, 32.0).Tooltip("Higher = waves aligned with the wind (long parallel crests); lower = confused sea.");
        b.Property("crossWaves", &Fluid::FluidOceanComponent::crossWaves).Category("Waves").Range(0.0, 1.0).Tooltip("Fraction of wave energy travelling in all directions (including against the wind).");
        b.Property("waterDepth", &Fluid::FluidOceanComponent::waterDepth).Category("Waves").DisplayName("Water Depth (m)").Range(0.0, 500.0).Tooltip("0 = deep ocean. Shallow water slows waves down (finite-depth dispersion).");
        b.Property("smallWaveCutoff", &Fluid::FluidOceanComponent::smallWaveCutoff).Category("Waves").DisplayName("Small Wave Cutoff (m)").Range(0.001, 2.0).Tooltip("Waves shorter than this are damped: raise for a smoother, glassier surface.");
        b.Property("seed", &Fluid::FluidOceanComponent::seed).Category("Waves").Tooltip("Random wave pattern.");
        b.Property("swellHeight", &Fluid::FluidOceanComponent::swellHeight).Category("Swell").DisplayName("Swell Height (m)").Range(0.0, 15.0).Tooltip("Long waves from a distant storm, independent of the local wind.");
        b.Property("swellPeriod", &Fluid::FluidOceanComponent::swellPeriod).Category("Swell").DisplayName("Swell Period (s)").Range(4.0, 25.0);
        b.Property("swellDirectionDegrees", &Fluid::FluidOceanComponent::swellDirectionDegrees).Category("Swell").DisplayName("Swell Direction (deg)").Range(-360.0, 360.0);
        b.Property("foamThreshold", &Fluid::FluidOceanComponent::foamThreshold).Category("Foam").Range(-1.0, 1.0).Tooltip("How easily crests break into foam (higher = more whitecaps).");
        b.Property("foamLifetime", &Fluid::FluidOceanComponent::foamLifetime).Category("Foam").DisplayName("Foam Lifetime (s)").Range(0.1, 20.0);
        b.Property("foamColor", &Fluid::FluidOceanComponent::foamColor).Category("Foam").Color();
        b.Property("foamDetailScale", &Fluid::FluidOceanComponent::foamDetailScale).Category("Foam").Range(0.1, 10.0).Tooltip("Size of the foam patches (higher = finer).");
        b.Property("sunGlitter", &Fluid::FluidOceanComponent::sunGlitter).Category("Shading").Range(0.0, 4.0).Tooltip("Sun reflection sparkle on the waves.");
        b.Property("subsurfaceScattering", &Fluid::FluidOceanComponent::subsurfaceScattering).Category("Shading").Range(0.0, 4.0).Tooltip("Light glowing through thin wave crests.");
        b.Property("normalStrength", &Fluid::FluidOceanComponent::normalStrength).Category("Shading").Range(0.0, 3.0).Tooltip("Strength of the surface detail in lighting.");
        b.Property("horizonFogDistance", &Fluid::FluidOceanComponent::horizonFogDistance).Category("Shading").DisplayName("Horizon Haze (m)").Range(100.0, 100000.0).Tooltip("Distance over which the sea fades into the horizon haze."); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidBuoyancyComponent>& GetTypeInfo<Fluid::FluidBuoyancyComponent>() {
    static const TypeInfo<Fluid::FluidBuoyancyComponent> info = [] { TypeBuilder<Fluid::FluidBuoyancyComponent> b("FluidBuoyancy");
        b.Property("enabled", &Fluid::FluidBuoyancyComponent::enabled).Category("Buoyancy");
        b.Property("floatLevel", &Fluid::FluidBuoyancyComponent::floatLevel).Category("Buoyancy").Range(0.05, 0.95).Tooltip("How deep the object sits at rest: 0.5 = half under water. Works for any mass.");
        b.Property("useMass", &Fluid::FluidBuoyancyComponent::useMass).Category("Buoyancy").DisplayName("Use Object Mass").Tooltip("Advanced: real Archimedes from the Rigid Body mass and the water density instead of Float Level (objects denser than water sink).");
        b.Property("buoyancy", &Fluid::FluidBuoyancyComponent::buoyancy).Category("Buoyancy").Range(0.0, 10.0).Tooltip("Multiplier on the lift: 1 = normal, higher floats higher, below 1 sinks slowly.");
        b.Property("waterDensity", &Fluid::FluidBuoyancyComponent::waterDensity).Category("Buoyancy").DisplayName("Water Density (kg/m3)").Range(100.0, 3000.0).Tooltip("Used with Use Object Mass.");
        b.Property("linearDrag", &Fluid::FluidBuoyancyComponent::linearDrag).Category("Buoyancy").Range(0.0, 20.0).Tooltip("Water resistance to movement while submerged (1/s).");
        b.Property("angularDrag", &Fluid::FluidBuoyancyComponent::angularDrag).Category("Buoyancy").Range(0.0, 20.0).Tooltip("Water resistance to rotation while submerged (1/s).");
        b.Property("volumeOverride", &Fluid::FluidBuoyancyComponent::volumeOverride).Category("Buoyancy").DisplayName("Volume Override (m3)").Range(0.0, 100000.0).Tooltip("0 = volume of the Box/Sphere collider.");
        b.Property("submergedFraction", &Fluid::FluidBuoyancyComponent::submergedFraction).Category("Buoyancy").ReadOnly().Tooltip("Runtime: fraction of the hull under water."); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidShallowWaterComponent>& GetTypeInfo<Fluid::FluidShallowWaterComponent>() {
    static const TypeInfo<Fluid::FluidShallowWaterComponent> info = [] { TypeBuilder<Fluid::FluidShallowWaterComponent> b("FluidShallowWater");
        using C = Fluid::FluidShallowWaterComponent;
        b.Property("enabled", &C::enabled).Category("Shallow Water");
        b.Property("shape", &C::shape).Category("Shape").Enum({"Rectangle", "River", "Lake"}).Tooltip("River: open spline with a carved channel. Lake: closed spline shoreline with a basin. Rectangle: Size.");
        b.Property("splinePoints", &C::splinePoints).Category("Shape").Hidden();
        b.Property("generated", &C::generated).Category("Shape").Hidden();
        b.Property("affectLandscape", &C::affectLandscape).Category("Landscape").DisplayName("Shape Landscape").Tooltip("The spline shapes the landscape under it: raising the spline raises the terrain, lowering it digs the channel / basin in.");
        b.Property("bankFalloff", &C::bankFalloff).Category("Landscape").DisplayName("Bank Falloff (m)").Range(0.0, 200.0).Tooltip("Distance over which the shaped terrain blends back into the landscape.");
        b.Property("landscapePatch", &C::landscapePatch).Category("Landscape").Hidden();
        b.Property("regenerate", &C::regenerate).Category("Shallow Water").Hidden();
        b.Property("matchSplineRate", &C::matchSplineRate).Category("Shape").DisplayName("Match Spline (1/s)").Range(0.0, 10.0).Tooltip("River / lake: how fast the running water settles to the level its spline sets (0 = free).");
        b.Property("removeOutsideRate", &C::removeOutsideRate).Category("Shape").DisplayName("Drain Outside Shape (1/s)").Range(0.0, 50.0).Tooltip("River / lake: water that spills out of its shape onto the terrain drains away at this rate (0 = it stays).");
        b.Property("width", &C::width).Category("Shape").DisplayName("River Width (m)").Range(0.2, 500.0);
        b.Property("depth", &C::depth).Category("Shape").DisplayName("Depth (m)").Range(0.0, 200.0).Tooltip("River channel / lake basin depth below the water surface.");
        b.Property("shoreWidth", &C::shoreWidth).Category("Shape").DisplayName("Shore Width (m)").Range(0.0, 500.0).Tooltip("Lake: distance from the shoreline to full depth.");
        b.Property("riverFlow", &C::riverFlow).Category("Shape").DisplayName("River Flow (m3/s)").Range(0.0, 10000.0).Tooltip("Water entering at the first spline point and leaving at the last.");
        b.Property("followTerrain", &C::followTerrain).Category("Bed").DisplayName("Follow Terrain").Tooltip("The landscape under the water body is its bed.");
        b.Property("size", &C::size).Category("Shape").DisplayName("Rectangle Size (m)").Tooltip("Rectangle shape: extent along X and Z, centred on the actor (axis-aligned).");
        b.Property("cellSize", &C::cellSize).Category("Shallow Water").DisplayName("Cell Size (m)").Range(0.05, 4.0).Tooltip("Simulation resolution. Smaller = more detail and cost (at most 1024 cells per side).");
        b.Property("initialDepth", &C::initialDepth).Category("Shallow Water").DisplayName("Initial Depth (m)").Range(0.0, 100.0).Tooltip("Water over the floor when the simulation starts (0 = dry; fill it with Water Sources).");
        b.Property("initialVelocity", &C::initialVelocity).Category("Shallow Water").DisplayName("Initial Velocity (m/s)").Tooltip("Starting current along X and Z.");
        b.Property("floorSlope", &C::floorSlope).Category("Bed").DisplayName("Floor Slope (m/m)").Tooltip("Rise of the floor per metre along X and Z (negative X = water flows towards +X).");
        b.Property("bedRoughness", &C::bedRoughness).Category("Bed").DisplayName("Bed Roughness (Manning n)").Range(0.0, 0.2).Tooltip("Friction of the bed: 0.012 concrete, 0.03 river, 0.05+ rocky/weedy.");
        b.Property("collidersShapeBed", &C::collidersShapeBed).Category("Bed").DisplayName("Colliders Shape Bed").Tooltip("Static Box/Sphere/Capsule colliders in the region become rocks, banks and dams the water flows around.");
        b.Property("openPosX", &C::openPosX).Category("Edges").DisplayName("Open +X").Tooltip("Water flows out of this edge (otherwise it is a wall).");
        b.Property("openNegX", &C::openNegX).Category("Edges").DisplayName("Open -X");
        b.Property("openPosZ", &C::openPosZ).Category("Edges").DisplayName("Open +Z");
        b.Property("openNegZ", &C::openNegZ).Category("Edges").DisplayName("Open -Z");
        b.Property("surfaceMaterial", &C::surfaceMaterial).Category("Water").DisplayName("Water Material");
        b.Property("foamAmount", &C::foamAmount).Category("Water").Range(0.0, 5.0).Tooltip("White water from rapids, hydraulic jumps and obstacles.");
        b.Property("foamColor", &C::foamColor).Category("Water").Color();
        b.Property("waterVolume", &C::waterVolume).Category("Shallow Water").DisplayName("Water Volume (m3)").ReadOnly().Tooltip("Runtime: total water in the region."); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidWaterInteractionComponent>& GetTypeInfo<Fluid::FluidWaterInteractionComponent>() {
    static const TypeInfo<Fluid::FluidWaterInteractionComponent> info = [] { TypeBuilder<Fluid::FluidWaterInteractionComponent> b("FluidWaterInteraction");
        b.Property("enabled", &Fluid::FluidWaterInteractionComponent::enabled).Category("Water Interaction");
        b.Property("radius", &Fluid::FluidWaterInteractionComponent::radius).Category("Water Interaction").DisplayName("Radius (m)").Range(0.0, 50.0).Tooltip("Horizontal size of the object on the water. 0 = from its Box/Sphere/Capsule collider.");
        b.Property("rippleStrength", &Fluid::FluidWaterInteractionComponent::rippleStrength).Category("Water Interaction").Range(0.0, 5.0).Tooltip("Ring ripples spreading from the object.");
        b.Property("wakeStrength", &Fluid::FluidWaterInteractionComponent::wakeStrength).Category("Water Interaction").Range(0.0, 5.0).Tooltip("Foam wake behind the object while it moves.");
        b.Property("foamStrength", &Fluid::FluidWaterInteractionComponent::foamStrength).Category("Water Interaction").Range(0.0, 5.0).Tooltip("Foam along the waterline around the object.");
        b.Property("splashStrength", &Fluid::FluidWaterInteractionComponent::splashStrength).Category("Water Interaction").Range(0.0, 5.0).Tooltip("Impact ring and foam burst when the object drops into the water.");
        b.Property("inWater", &Fluid::FluidWaterInteractionComponent::inWater).Category("Water Interaction").DisplayName("In Water").ReadOnly().Tooltip("Runtime: the object touches the water."); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidDrainComponent>& GetTypeInfo<Fluid::FluidDrainComponent>() {
    static const TypeInfo<Fluid::FluidDrainComponent> info = [] { TypeBuilder<Fluid::FluidDrainComponent> b("FluidDrain");
        b.Property("enabled", &Fluid::FluidDrainComponent::enabled).Category("Drain");
        b.Property("halfExtents", &Fluid::FluidDrainComponent::halfExtents).Category("Drain").Tooltip("Box (scaled by the transform) where water leaves the domain and re-enters at an emitter."); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidEmitterComponent>& GetTypeInfo<Fluid::FluidEmitterComponent>() {
    static const TypeInfo<Fluid::FluidEmitterComponent> info = [] { TypeBuilder<Fluid::FluidEmitterComponent> b("FluidEmitter");
        b.Property("enabled", &Fluid::FluidEmitterComponent::enabled).Category("Emitter");
        b.Property("emissionRate", &Fluid::FluidEmitterComponent::emissionRate).Category("Emitter").Range(0.0, 100000.0).Tooltip("Particles per second into a fluid simulation domain.");
        b.Property("flowRate", &Fluid::FluidEmitterComponent::flowRate).Category("Emitter").DisplayName("Flow Rate (m3/s)").Range(0.0, 10000.0).Tooltip("Water volume per second into a shallow-water region.");
        b.Property("initialVelocity", &Fluid::FluidEmitterComponent::initialVelocity).Category("Emitter").DisplayName("Flow Velocity").Tooltip("Velocity water is pushed with inside the inlet, in the source's local space (it turns with the actor's rotation).");
        b.Property("radius", &Fluid::FluidEmitterComponent::radius).Category("Emitter").Range(0.01, 10.0).Tooltip("Inlet box half size; the box moves, scales and rotates with the actor."); return b.Build(); }(); return info;
}
}  // namespace Luma

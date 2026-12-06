#include "Luma/Waterscape/Components/WaterReflection.h"

namespace Luma::Waterscape {

namespace {
ComponentDesc MakeWaterDesc(std::string id, std::string display, std::string tooltip) {
    ComponentDesc d;
    d.id = std::move(id);
    d.displayName = std::move(display);
    d.category = "Water System";
    d.tooltip = std::move(tooltip);
    d.icon = "Water";
    d.owner = "Engine.WaterSystem";
    return d;
}
}  // namespace

RegistrationSet RegisterWaterComponents(ComponentRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register<WaterBodyComponent>(
        MakeWaterDesc("WaterBody", "Water Body", "Defines a water body (Ocean, Lake, River, Pond, Custom, Volume).")));
    set.Add(registry.Register<WaterSurfaceComponent>(
        MakeWaterDesc("WaterSurface", "Water Surface", "Surface mesh, Gerstner wave, and optical rendering settings.")));
    set.Add(registry.Register<WaterSplineComponent>(
        MakeWaterDesc("WaterSpline", "Water Spline", "Spline control points and flow profile for rivers.")));
    set.Add(registry.Register<BuoyancyComponent>(
        MakeWaterDesc("Buoyancy", "Buoyancy", "Archimedes pontoon buoyancy integrated with CRXSH physics.")));
    set.Add(registry.Register<WaterInteractionComponent>(
        MakeWaterDesc("WaterInteraction", "Water Interaction", "Generates shallow-water ripples and wakes when moving through water.")));
    set.Add(registry.Register<WaterFlowComponent>(
        MakeWaterDesc("WaterFlow", "Water Flow", "Directional flow velocity and turbulence.")));
    set.Add(registry.Register<SwimmingComponent>(
        MakeWaterDesc("Swimming", "Swimming", "Character swimming state and neutral buoyancy depth.")));
    set.Add(registry.Register<UnderwaterEffectsComponent>(
        MakeWaterDesc("UnderwaterEffects", "Underwater Effects", "Underwater fog, absorption, scattering, and refraction.")));
    set.Add(registry.Register<WaterExclusionVolumeComponent>(
        MakeWaterDesc("WaterExclusionVolume", "Water Exclusion Volume", "Excludes an interior volume from water submersion and buoyancy.")));
    return set;
}

}  // namespace Luma::Waterscape

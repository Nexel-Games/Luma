#pragma once

#include <unordered_map>
#include <vector>

#include "Luma/Fluid/Ocean/OceanSpectrum.h"
#include "Luma/Fluid/Ocean/OceanSurface.h"
#include "Luma/Fluid/ShallowWater/ShallowWaterService.h"
#include "Luma/Scene/Scene.h"

// Per-scene runtime of the fluid ocean (first enabled FluidOceanComponent):
// owns the ocean clock and the wave spectrum (shared with the renderer), and
// in play floats FluidBuoyancyComponent bodies on the CPU ocean surface.
namespace Luma::Fluid {

struct FluidWaterInteractionComponent;

// An object touching the ocean surface as the surface sees it (ring ripples,
// waterline foam, Kelvin wake): floating bodies and Water Interaction objects.
struct OceanWakeSource {
    Math::Vec3 position{};
    f32 radius = 0.5f;        // horizontal footprint (m)
    Math::Vec3 velocity{};
    f32 immersion = 0.0f;     // fraction of the object under water
    f32 ripple = 1.0f;        // effect strengths (Water Interaction tuning)
    f32 wake = 1.0f;
    f32 foam = 1.0f;
};

// An object that dropped into the water: an expanding ring wave packet and a
// foam burst, `age` seconds after the hit.
struct OceanImpact {
    Math::Vec3 position{};
    f32 radius = 0.5f;
    f32 strength = 1.0f;      // ~ entry speed (0..2)
    f32 age = 0.0f;           // s
};

class FluidOceanService {
public:
    // Advances the ocean clock by `seconds` (scaled by the ocean's time scale)
    // and regenerates the spectrum when its settings changed. With
    // `simulateBodies`, evaluates the surface and applies buoyancy forces
    // through the active physics system.
    void Tick(Scene& scene, f32 seconds, bool simulateBodies);

    [[nodiscard]] bool Active() const { return m_active; }
    [[nodiscard]] f32 Time() const { return m_time; }
    [[nodiscard]] f32 WaterLevel() const { return m_waterLevel; }
    [[nodiscard]] const std::vector<f32>& Spectrum() const { return m_spectrum; }
    [[nodiscard]] u64 SpectrumKey() const { return m_spectrumKey; }
    // Objects touching the surface in the last simulated step (play only).
    [[nodiscard]] const std::vector<OceanWakeSource>& WakeSources() const { return m_wakeSources; }
    // Recent water entries, newest last (play only).
    [[nodiscard]] const std::vector<OceanImpact>& Impacts() const { return m_impacts; }
    static constexpr usize kMaxImpacts = 6;
    static constexpr f32 kImpactLifetime = 3.5f;  // s

    // World height of the ocean surface at (x, z); false without an ocean or
    // before the surface was evaluated (play only).
    bool SampleHeight(f32 x, f32 z, f32& outY) const;
    // Water (shallow-water regions, then the ocean) at world (x, z): surface
    // height and water velocity. False where there is no water.
    bool SampleWater(f32 x, f32 z, f32& outY, Math::Vec3& outVelocity) const;

    // Shallow-water regions of the scene (rivers, lakes, floods).
    [[nodiscard]] ShallowWaterService& Shallow() { return m_shallow; }
    [[nodiscard]] const ShallowWaterService& Shallow() const { return m_shallow; }

private:
    struct ContactState {
        Math::Vec3 position{};
        f32 immersion = 0.0f;
        u64 stamp = 0;
    };

    void ApplyBuoyancy(Scene& scene, f32 seconds);
    void ApplyInteractions(Scene& scene, f32 seconds);
    // Records one object at the surface: wake source while it cuts the
    // surface, impact when it enters the water moving down. `velocity` null =
    // estimated from the previous step's position.
    void AddContact(Entity e, const Math::Vec3& centre, f32 radius, f32 immersion,
                    const Math::Vec3* velocity, const FluidWaterInteractionComponent* tuning,
                    f32 seconds);
    void ClearContacts();

    OceanSurface m_surface;
    ShallowWaterService m_shallow;
    std::vector<f32> m_spectrum;
    std::vector<OceanWakeSource> m_wakeSources;
    std::vector<OceanImpact> m_impacts;
    std::unordered_map<Entity, ContactState> m_contacts;
    u64 m_stamp = 0;
    u64 m_spectrumKey = 0;
    f32 m_time = 0.0f;
    f32 m_waterLevel = 0.0f;
    f32 m_choppiness = 1.0f;
    f32 m_depth = 0.0f;
    bool m_active = false;
};

}  // namespace Luma::Fluid

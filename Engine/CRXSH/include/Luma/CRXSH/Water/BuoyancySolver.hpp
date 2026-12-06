#pragma once

#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Water/WaterSurface.hpp>
#include <vector>

namespace Luma::CRXSH::Water {

struct BuoyancyBodyDesc {
    BodyHandle handle{NullBodyHandle};
    Real fluidDensity{1000.0f};       // kg/m^3 (fresh water = 1000, sea water = 1025)
    Real linearDrag{1.5f};            // Water resistance against translation
    Real angularDrag{1.2f};           // Water resistance against rotation
    Real buoyancyScale{1.0f};         // Multiplier for floatation tuning
    std::vector<Math::Vec3> localSamplePoints; // Sample probes in body local space
    Real totalVolume{1.0f};           // m^3 (used to distribute displaced volume)
};

class BuoyancySolver {
public:
    BuoyancySolver() = default;

    // Register dynamic body for buoyancy
    void registerBody(const BuoyancyBodyDesc& desc);
    void unregisterBody(BodyHandle handle);
    void clear();

    // Helper to generate sample probes from a box
    static BuoyancyBodyDesc createBoxBuoyancy(
        BodyHandle handle,
        const Math::Vec3& halfExtents,
        Real fluidDensity = 1000.0f,
        Real buoyancyScale = 1.0f);

    // Helper to generate sample probes from a sphere
    static BuoyancyBodyDesc createSphereBuoyancy(
        BodyHandle handle,
        Real radius,
        Real fluidDensity = 1000.0f,
        Real buoyancyScale = 1.0f);

    // Apply hydrodynamic forces for all registered bodies
    void step(
        PhysicsWorld& world,
        const IWaterSurface& waterSurface,
        Real dt,
        Real currentTime = 0.0f);

    [[nodiscard]] size_t getRegisteredCount() const noexcept { return m_bodies.size(); }

private:
    std::vector<BuoyancyBodyDesc> m_bodies;
};

} // namespace Luma::CRXSH::Water

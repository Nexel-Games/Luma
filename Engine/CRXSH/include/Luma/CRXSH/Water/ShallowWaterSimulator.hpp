#pragma once

#include <Luma/CRXSH/Water/WaterSurface.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <vector>
#include <cstdint>
#include <cmath>

namespace Luma::CRXSH::Water {

struct ShallowWaterDesc {
    uint32_t resolutionX{64};       // Grid columns
    uint32_t resolutionZ{64};       // Grid rows
    Real domainSizeX{20.0f};         // Width in meters
    Real domainSizeZ{20.0f};         // Depth in meters
    Math::Vec3 origin{0.0f, 0.0f, 0.0f}; // Center of the domain
    Real waveSpeed{6.0f};            // Wave propagation c (m/s)
    Real damping{0.015f};            // Wave dissipation factor
    Real baseWaterHeight{0.0f};      // Rest surface Y (m)
};

class ShallowWaterSimulator : public IWaterSurface {
public:
    explicit ShallowWaterSimulator(const ShallowWaterDesc& desc = {});

    void reset(const ShallowWaterDesc& desc);

    // Simulation advance
    void step(Real dt);

    // Dynamic disturbances
    void injectImpulse(const Math::Vec3& worldPos, Real radius, Real strength);
    void injectWake(const Math::Vec3& worldPos, const Math::Vec3& velocity, Real radius, Real strength);

    // IWaterSurface interface
    [[nodiscard]] Real sampleHeight(const Math::Vec3& worldPos, Real time = 0.0f) const noexcept override;
    [[nodiscard]] Math::Vec3 sampleNormal(const Math::Vec3& worldPos, Real time = 0.0f) const noexcept override;
    [[nodiscard]] Math::Vec3 sampleVelocity(const Math::Vec3& worldPos, Real time = 0.0f) const noexcept override;

    // Accessors
    [[nodiscard]] const ShallowWaterDesc& getDesc() const noexcept { return m_desc; }
    [[nodiscard]] Real getAverageWaveEnergy() const noexcept;

    // Visualization mesh
    void extractRenderMesh(
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

private:
    [[nodiscard]] size_t getIndex(uint32_t i, uint32_t j) const noexcept {
        return static_cast<size_t>(j) * m_desc.resolutionX + i;
    }

    void worldToGrid(const Math::Vec3& worldPos, int32_t& outI, int32_t& outJ) const noexcept;

    ShallowWaterDesc m_desc;
    Real m_dx{0.3f};
    Real m_dz{0.3f};
    std::vector<Real> m_height;
    std::vector<Real> m_velocity;
    std::vector<Math::Vec3> m_normals;
    std::vector<uint32_t> m_indices;
};

} // namespace Luma::CRXSH::Water

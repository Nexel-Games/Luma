#pragma once

#include <Luma/CRXSH/Water/WaterSurface.hpp>
#include <Luma/CRXSH/Math/Vec2.hpp>
#include <vector>
#include <cstdint>
#include <cmath>

namespace Luma::CRXSH::Water {

struct GerstnerWave {
    Math::Vec2 direction{1.0f, 0.0f}; // Normalized propagation direction (X, Z)
    Real amplitude{0.5f};              // Wave height / amplitude A (m)
    Real wavelength{10.0f};            // Distance between crests L (m)
    Real steepness{0.6f};             // Trochoidal sharpness Q in [0, 1]
    Real speed{0.0f};                 // Optional override (0 = auto sqrt(g * 2*pi / L))
};

struct GerstnerFieldDesc {
    Real baseWaterHeight{0.0f};       // Resting water plane Y (m)
    Real gravity{9.81f};              // Gravitational acceleration (m/s^2)
    std::vector<GerstnerWave> waves;
};

class GerstnerWaveField : public IWaterSurface {
public:
    explicit GerstnerWaveField(const GerstnerFieldDesc& desc = {});

    void setDesc(const GerstnerFieldDesc& desc);
    [[nodiscard]] const GerstnerFieldDesc& getDesc() const noexcept { return m_desc; }

    // Presets
    static GerstnerWaveField createCalmLake(Real baseHeight = 0.0f);
    static GerstnerWaveField createChoppyOcean(Real baseHeight = 0.0f);
    static GerstnerWaveField createStorm(Real baseHeight = 0.0f);

    // IWaterSurface interface
    [[nodiscard]] Real sampleHeight(const Math::Vec3& worldPos, Real time) const noexcept override;
    [[nodiscard]] Math::Vec3 sampleNormal(const Math::Vec3& worldPos, Real time) const noexcept override;
    [[nodiscard]] Math::Vec3 sampleVelocity(const Math::Vec3& worldPos, Real time) const noexcept override;

    // Displaced 3D surface point including horizontal Gerstner displacement
    [[nodiscard]] Math::Vec3 sampleDisplacedPoint(const Math::Vec3& worldPos, Real time) const noexcept;

    // Mesh extraction for large open ocean rendering
    void generateOceanMesh(
        Real minX, Real minZ, Real maxX, Real maxZ,
        uint32_t resolutionX, uint32_t resolutionZ,
        Real time,
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

private:
    struct InternalWave {
        Math::Vec2 dir{1.0f, 0.0f};
        Real amplitude{0.5f};
        Real k{0.628f};      // Wavenumber 2*pi / L
        Real omega{2.48f};   // Angular frequency sqrt(g * k)
        Real qA{0.3f};       // Q * A
    };

    void recomputeInternalWaves();

    GerstnerFieldDesc m_desc;
    std::vector<InternalWave> m_internalWaves;
};

} // namespace Luma::CRXSH::Water

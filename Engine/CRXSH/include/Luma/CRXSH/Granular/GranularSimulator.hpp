#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Fluid/SpatialHashGrid.hpp>
#include <vector>
#include <cstdint>

namespace Luma::CRXSH::Granular {

struct Grain {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    Math::Vec3 force{0.0f, 0.0f, 0.0f};
    Real radius{0.08f};
    Real mass{0.05f};
    Real invMass{20.0f};
};

struct GranularDesc {
    Real grainRadius{0.08f};
    Real grainMass{0.05f};
    Real restitution{0.08f};            // Inelastic particle collisions
    Real frictionCoeff{0.65f};          // Mohr-Coulomb friction (~33 degree angle of repose)
    Real contactStiffness{15000.0f};    // Penalty contact spring
    Real contactDamping{150.0f};        // Dissipative shock absorption
    Math::Vec3 boundsMin{-10.0f, 0.0f, -10.0f};
    Math::Vec3 boundsMax{10.0f, 20.0f, 10.0f};
    uint32_t maxGrains{3000};
};

class LUMA_API GranularSimulator {
public:
    explicit GranularSimulator(const GranularDesc& desc = {});

    void reset(const GranularDesc& desc);

    void addGrain(const Math::Vec3& position, const Math::Vec3& initialVelocity = Math::Vec3::zero());

    // Pour grains from a funnel or emitter
    void emitGrains(const Math::Vec3& emitterPos, const Math::Vec3& direction, Real speed, uint32_t count = 3);

    void step(Real dt, const Math::Vec3& gravity);

    [[nodiscard]] size_t getGrainCount() const noexcept { return m_grains.size(); }
    [[nodiscard]] const std::vector<Grain>& getGrains() const noexcept { return m_grains; }
    [[nodiscard]] std::vector<Grain>& getGrains() noexcept { return m_grains; }
    [[nodiscard]] const GranularDesc& getDesc() const noexcept { return m_desc; }

    // Computes average height and angle of repose of the pile
    [[nodiscard]] Real computePileHeight() const noexcept;
    [[nodiscard]] Real computeEffectiveAngleOfReposeDegrees() const noexcept;

private:
    void solveInterGrainContacts(Real dt);
    void solveBoundaryContacts();

    GranularDesc m_desc;
    std::vector<Grain> m_grains;
    Fluid::SpatialHashGrid m_grid;
    std::vector<uint32_t> m_neighborBuffer;
};

} // namespace Luma::CRXSH::Granular

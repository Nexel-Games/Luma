#pragma once

#include <Luma/CRXSH/Common/Result.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp> // For SphereCollider, BoxCollider
#include <vector>
#include <cstdint>

namespace Luma::CRXSH::Particles {

struct RopeDesc {
    uint32_t segmentCount{20};
    Real totalLength{5.0f};
    Real totalMass{1.0f};
    Math::Vec3 startPoint{0.0f, 6.0f, 0.0f};
    Math::Vec3 endPoint{3.0f, 6.0f, 0.0f};
    bool pinStart{true};
    bool pinEnd{false};
    Real compliance{0.00001f}; // High stretch resistance
    Real bendingCompliance{0.005f};
    Real damping{0.01f};
};

class RopeSimulator {
public:
    explicit RopeSimulator(const RopeDesc& desc = {});

    void reset(const RopeDesc& desc);

    void step(Real dt, const Math::Vec3& gravity, const WindField* wind = nullptr, Real currentTime = 0.0f);

    // Anchor control
    void setStartPoint(const Math::Vec3& pos);
    void setEndPoint(const Math::Vec3& pos);
    void pinParticle(uint32_t index, bool pinned = true);

    // Colliders
    void setGroundCollision(bool enabled, Real groundY = 0.0f) {
        m_groundCollision = enabled;
        m_groundY = groundY;
    }
    void addSphereCollider(const SphereCollider& sphere) { m_sphereColliders.push_back(sphere); }
    void addBoxCollider(const BoxCollider& box) { m_boxColliders.push_back(box); }
    void clearColliders() {
        m_sphereColliders.clear();
        m_boxColliders.clear();
    }

    // Diagnostics & conservation
    [[nodiscard]] Real computeCurrentLength() const noexcept;
    [[nodiscard]] Real getTargetLength() const noexcept { return m_desc.totalLength; }
    [[nodiscard]] Real computeLengthErrorFraction() const noexcept;

    // Accessors
    [[nodiscard]] uint32_t getParticleCount() const noexcept { return static_cast<uint32_t>(m_particles.size()); }
    [[nodiscard]] const std::vector<Particle>& getParticles() const noexcept { return m_particles; }
    [[nodiscard]] std::vector<Particle>& getParticles() noexcept { return m_particles; }
    [[nodiscard]] const RopeDesc& getDesc() const noexcept { return m_desc; }

    // Visualization line buffer
    void extractRenderPoints(std::vector<Math::Vec3>& outPoints) const;

private:
    void generateRope();
    void solveCollisions();

    RopeDesc m_desc;
    std::vector<Particle> m_particles;
    std::vector<XPBDDistanceConstraint> m_distanceConstraints;
    std::vector<XPBDBendingConstraint> m_bendingConstraints;

    bool m_groundCollision{true};
    Real m_groundY{0.0f};
    std::vector<SphereCollider> m_sphereColliders;
    std::vector<BoxCollider> m_boxColliders;
    uint32_t m_solverIterations{12};
};

} // namespace Luma::CRXSH::Particles

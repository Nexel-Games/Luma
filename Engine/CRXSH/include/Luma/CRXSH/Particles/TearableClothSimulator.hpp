#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp> // For SphereCollider, BoxCollider
#include <Luma/CRXSH/Particles/WindField.hpp>
#include <vector>
#include <cstdint>

namespace Luma::CRXSH::Particles {

struct TearableConstraint {
    uint32_t particleA{0};
    uint32_t particleB{0};
    Real restLength{1.0f};
    Real compliance{0.00001f};
    Real maxStrain{0.35f}; // Strain (deltaL / restL) beyond which edge snaps
    Real lambda{0.0f};
    bool broken{false};

    void solve(std::vector<Particle>& particles, Real dt) noexcept;
};

struct TearableClothDesc {
    uint32_t resolutionX{16};
    uint32_t resolutionZ{16};
    Real width{3.0f};
    Real height{3.0f};
    Math::Vec3 origin{0.0f, 5.0f, 0.0f};
    Real totalMass{2.0f};
    Real compliance{0.00001f};
    Real tearStrainThreshold{0.40f}; // 40% elongation snaps constraint
    Real damping{0.015f};
    bool pinTopEdge{true};
};

class LUMA_API TearableClothSimulator {
public:
    explicit TearableClothSimulator(const TearableClothDesc& desc = {});

    void reset(const TearableClothDesc& desc);

    void step(Real dt, const Math::Vec3& gravity, const WindField* wind = nullptr, Real currentTime = 0.0f);

    void pinParticle(uint32_t index, bool pinned = true);
    [[nodiscard]] bool isParticlePinned(uint32_t index) const;

    // Apply incision / cut at world ray
    bool applyCut(const Math::Vec3& cutStart, const Math::Vec3& cutEnd);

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

    // Diagnostics
    [[nodiscard]] size_t getBrokenConstraintCount() const noexcept { return m_brokenCount; }
    [[nodiscard]] size_t getTotalConstraintCount() const noexcept { return m_constraints.size(); }
    [[nodiscard]] bool isTorn() const noexcept { return m_brokenCount > 0; }
    [[nodiscard]] const std::vector<Particle>& getParticles() const noexcept { return m_particles; }
    [[nodiscard]] std::vector<Particle>& getParticles() noexcept { return m_particles; }
    [[nodiscard]] const TearableClothDesc& getDesc() const noexcept { return m_desc; }

    // Visualization: only outputs triangles whose edges are intact
    void extractRenderMesh(
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

private:
    void generateMesh();
    void solveCollisions();

    TearableClothDesc m_desc;
    std::vector<Particle> m_particles;
    std::vector<TearableConstraint> m_constraints;

    struct TriangleRef {
        uint32_t v0, v1, v2;
        int edge0, edge1, edge2; // Indices into m_constraints (-1 if none)
    };
    std::vector<TriangleRef> m_triangles;

    size_t m_brokenCount{0};
    bool m_groundCollision{true};
    Real m_groundY{0.0f};
    std::vector<SphereCollider> m_sphereColliders;
    std::vector<BoxCollider> m_boxColliders;
    uint32_t m_solverIterations{10};
};

} // namespace Luma::CRXSH::Particles

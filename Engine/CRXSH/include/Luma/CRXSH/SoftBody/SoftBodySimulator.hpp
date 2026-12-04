#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp> // For SphereCollider, BoxCollider
#include <vector>
#include <array>
#include <cstdint>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::SoftBody {

enum class SoftBodyMaterialPreset : uint8_t {
    Custom = 0,
    Jello = 1,
    SoftRubber = 2,
    Foam = 3,
    StiffRubber = 4
};

struct Tetrahedron {
    std::array<uint32_t, 4> indices{0, 0, 0, 0};
    Real restVolume{1.0f};
    Real compliance{0.0001f}; // Volume preservation compliance
    Real lambda{0.0f};

    void solve(std::vector<Particles::Particle>& particles, Real dt) noexcept;
};

struct SoftBodyDesc {
    Math::Vec3 center{0.0f, 3.0f, 0.0f};
    Math::Vec3 halfExtents{0.75f, 0.75f, 0.75f};
    uint32_t resolutionX{3}; // 3x3x3 lattice
    uint32_t resolutionY{3};
    uint32_t resolutionZ{3};
    Real totalMass{3.0f};

    // High-level Softness / Stiffness controls (0.0 = squishy/jelly, 1.0 = firm rubber)
    Real stiffness{0.35f};
    Real edgeCompliance{0.0001f};   // Structural spring compliance (smaller = stiffer)

    // Volume preservation / Incompressibility (0.0 = compressible foam, 1.0 = incompressible jello)
    Real volumePreservation{0.90f};
    Real volumeCompliance{0.00005f}; // Hydrostatic volume compliance (jello incompressibility)

    Real damping{0.015f};
    SoftBodyMaterialPreset preset{SoftBodyMaterialPreset::Jello};

    bool groundCollision{true};
    Real groundY{0.0f};
    bool collideWithRigidBodies{true};
    uint32_t solverIterations{8};

    void applyPreset(SoftBodyMaterialPreset p) noexcept {
        preset = p;
        switch (p) {
            case SoftBodyMaterialPreset::Jello:
                stiffness = 0.25f;
                volumePreservation = 0.95f;
                damping = 0.015f;
                break;
            case SoftBodyMaterialPreset::SoftRubber:
                stiffness = 0.60f;
                volumePreservation = 0.85f;
                damping = 0.040f;
                break;
            case SoftBodyMaterialPreset::Foam:
                stiffness = 0.20f;
                volumePreservation = 0.10f;
                damping = 0.080f;
                break;
            case SoftBodyMaterialPreset::StiffRubber:
                stiffness = 0.85f;
                volumePreservation = 0.90f;
                damping = 0.050f;
                break;
            case SoftBodyMaterialPreset::Custom:
            default:
                break;
        }
        recomputeCompliances();
    }

    void setSoftness(Real s, Real vp = 0.9f) noexcept {
        stiffness = std::clamp(s, Real(0.0), Real(1.0));
        volumePreservation = std::clamp(vp, Real(0.0), Real(1.0));
        preset = SoftBodyMaterialPreset::Custom;
        recomputeCompliances();
    }

    void recomputeCompliances() noexcept {
        const Real s = std::clamp(stiffness, Real(0.0), Real(1.0));
        edgeCompliance = Real(0.05) * std::pow(Real(0.00002), s);

        const Real v = std::clamp(volumePreservation, Real(0.0), Real(1.0));
        volumeCompliance = Real(0.01) * std::pow(Real(0.00005), v);
    }
};

class SoftBodySimulator {
public:
    explicit SoftBodySimulator(const SoftBodyDesc& desc = {});

    void reset(const SoftBodyDesc& desc);

    void step(Real dt, const Math::Vec3& gravity);

    // Forces & Impulses
    void applyCentralForce(const Math::Vec3& force) noexcept;
    void applyCentralImpulse(const Math::Vec3& impulse) noexcept;

    // Runtime stiffness modification
    void setStiffness(Real stiffness, Real volumePreservation) noexcept;
    void setSolverIterations(uint32_t iters) noexcept { m_solverIterations = iters; }

    // Colliders
    void addSphereCollider(const Particles::SphereCollider& sphere) { m_sphereColliders.push_back(sphere); }
    void addBoxCollider(const Particles::BoxCollider& box) { m_boxColliders.push_back(box); }
    void clearColliders() {
        m_sphereColliders.clear();
        m_boxColliders.clear();
    }
    void setGroundCollision(bool enabled, Real groundY = 0.0f) {
        m_groundCollision = enabled;
        m_groundY = groundY;
    }

    // Diagnostics & Bounds
    [[nodiscard]] Real computeTotalVolume() const noexcept;
    [[nodiscard]] Real computeInitialVolume() const noexcept { return m_initialTotalVolume; }
    [[nodiscard]] Real computeVolumeErrorFraction() const noexcept;
    [[nodiscard]] Math::Vec3 computeCenterOfMass() const noexcept;
    [[nodiscard]] Math::AABB computeAABB() const noexcept;
    [[nodiscard]] Math::Transform computePrincipalTransform() const noexcept;

    // Accessors
    [[nodiscard]] const std::vector<Particles::Particle>& getParticles() const noexcept { return m_particles; }
    [[nodiscard]] std::vector<Particles::Particle>& getParticles() noexcept { return m_particles; }
    [[nodiscard]] const SoftBodyDesc& getDesc() const noexcept { return m_desc; }

    // Visualization surface extraction
    void extractRenderMesh(
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

private:
    void generateLattice();
    void solveCollisions();

    SoftBodyDesc m_desc;
    std::vector<Particles::Particle> m_particles;
    std::vector<Particles::XPBDDistanceConstraint> m_edgeConstraints;
    std::vector<Tetrahedron> m_tetrahedra;
    std::vector<uint32_t> m_surfaceIndices;

    Real m_initialTotalVolume{1.0f};
    bool m_groundCollision{true};
    Real m_groundY{0.0f};
    std::vector<Particles::SphereCollider> m_sphereColliders;
    std::vector<Particles::BoxCollider> m_boxColliders;
    uint32_t m_solverIterations{8};
};

} // namespace Luma::CRXSH::SoftBody

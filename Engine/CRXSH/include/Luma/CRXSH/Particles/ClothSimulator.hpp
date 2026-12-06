#pragma once

#include <Luma/CRXSH/Common/Result.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <Luma/CRXSH/Particles/WindField.hpp>
#include <vector>
#include <cstdint>
#include <algorithm>

namespace Luma::CRXSH::Particles {

enum class ClothOrientation {
    VerticalXY,
    HorizontalXZ
};

enum class ClothMaterialPreset : uint8_t {
    Custom = 0,
    Cotton = 1,
    Silk = 2,
    Denim = 3,
    RubberSheet = 4
};

struct ClothDesc {
    uint32_t resolutionX{16};
    uint32_t resolutionZ{16};
    Real width{3.0f};
    Real height{3.0f};
    Math::Vec3 origin{0.0f, 5.0f, 0.0f};
    ClothOrientation orientation{ClothOrientation::HorizontalXZ};
    Real totalMass{2.0f};
    Real structuralCompliance{0.00001f}; // Stiff stretching
    Real shearCompliance{0.0002f};       // Diagonal shear
    Real bendingCompliance{0.08f};       // Soft fabric bending (higher = more folds/drape)
    Real damping{0.015f};
    Real friction{0.75f};                // Tangential contact friction against ground & colliders
    Real airDrag{0.35f};                 // Aerodynamic normal drag (billowing & natural fall)
    bool selfCollision{true};            // Prevent cloth layers from collapsing flat through each other
    Real selfCollisionThickness{0.05f};  // Minimum separation between non-adjacent cloth particles
    bool groundCollision{true};
    Real groundY{0.0f};
    bool collideWithRigidBodies{true};
    uint32_t solverIterations{8};
    bool pinTopEdge{true};
    bool pinCornersOnly{false};
    ClothMaterialPreset preset{ClothMaterialPreset::Cotton};

    void applyPreset(ClothMaterialPreset p) noexcept {
        preset = p;
        switch (p) {
            case ClothMaterialPreset::Cotton:
                structuralCompliance = 0.00001f;
                shearCompliance = 0.0002f;
                bendingCompliance = 0.08f;
                damping = 0.015f;
                friction = 0.75f;
                airDrag = 0.35f;
                break;
            case ClothMaterialPreset::Silk:
                structuralCompliance = 0.000005f;
                shearCompliance = 0.0008f;
                bendingCompliance = 0.25f;
                damping = 0.008f;
                friction = 0.35f;
                airDrag = 0.60f;
                break;
            case ClothMaterialPreset::Denim:
                structuralCompliance = 0.000005f;
                shearCompliance = 0.00005f;
                bendingCompliance = 0.015f;
                damping = 0.025f;
                friction = 0.85f;
                airDrag = 0.20f;
                break;
            case ClothMaterialPreset::RubberSheet:
                structuralCompliance = 0.002f;
                shearCompliance = 0.004f;
                bendingCompliance = 0.03f;
                damping = 0.03f;
                friction = 0.90f;
                airDrag = 0.15f;
                break;
            case ClothMaterialPreset::Custom:
            default:
                break;
        }
    }
};

struct SphereCollider {
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    Real radius{1.0f};
};

struct BoxCollider {
    Math::Vec3 center{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{1.0f, 1.0f, 1.0f};
};

class ClothSimulator {
public:
    explicit ClothSimulator(const ClothDesc& desc = {});

    void reset(const ClothDesc& desc);

    void step(Real dt, const Math::Vec3& gravity, const WindField* wind = nullptr, Real currentTime = 0.0f);

    // Pin / unpin particle
    void pinParticle(uint32_t index, bool pinned = true);
    [[nodiscard]] bool isParticlePinned(uint32_t index) const;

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

    // Runtime parameter tuning
    void setBendingCompliance(Real compliance) noexcept;
    void setStructuralCompliance(Real compliance) noexcept;
    void setFriction(Real friction) noexcept { m_desc.friction = std::clamp(friction, Real(0.0), Real(1.0)); }
    void setSelfCollision(bool enabled) noexcept { m_desc.selfCollision = enabled; }
    void setSolverIterations(uint32_t iters) noexcept { m_solverIterations = std::max(1u, iters); }

    // Diagnostics & Bounds
    [[nodiscard]] Math::Vec3 computeCenterOfMass() const noexcept;
    [[nodiscard]] Math::AABB computeAABB() const noexcept;

    // Accessors
    [[nodiscard]] uint32_t getParticleCount() const noexcept { return static_cast<uint32_t>(m_particles.size()); }
    [[nodiscard]] const std::vector<Particle>& getParticles() const noexcept { return m_particles; }
    [[nodiscard]] std::vector<Particle>& getParticles() noexcept { return m_particles; }
    [[nodiscard]] const std::vector<uint32_t>& getIndices() const noexcept { return m_indices; }
    [[nodiscard]] const ClothDesc& getDesc() const noexcept { return m_desc; }

    // Visualization buffers separate from solver state
    void extractRenderMesh(std::vector<Math::Vec3>& outPositions,
                           std::vector<Math::Vec3>& outNormals,
                           std::vector<uint32_t>& outIndices) const;

private:
    void generateMesh();
    void updateNormals();
    void solveCollisions();
    void solveSelfCollisions();

    ClothDesc m_desc;
    std::vector<Particle> m_particles;
    std::vector<XPBDDistanceConstraint> m_distanceConstraints;
    std::vector<XPBDBendingConstraint> m_bendingConstraints;
    std::vector<uint32_t> m_indices;

    bool m_groundCollision{true};
    Real m_groundY{0.0f};
    std::vector<SphereCollider> m_sphereColliders;
    std::vector<BoxCollider> m_boxColliders;
    uint32_t m_solverIterations{8};
};

} // namespace Luma::CRXSH::Particles

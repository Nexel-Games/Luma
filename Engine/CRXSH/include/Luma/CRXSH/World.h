#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Luma/CRXSH/Body.h"
#include "Luma/CRXSH/Collision.h"
#include "Luma/CRXSH/Solver.h"
#include "Luma/Math/Geometry.h"

// The CRXSH rigid-body world: owns the bodies, runs one fixed step (integrate
// forces -> broadphase -> narrowphase -> sequential-impulse solve -> integrate
// positions -> sleeping), and warm-starts contacts across steps. Engine
// agnostic: it knows nothing about the ECS. The scene-system bridge mirrors
// transforms in and out.

namespace Luma::CRXSH {

struct WorldParams {
    Vec3 gravity{0.0f, -9.81f, 0.0f};
    SolverParams solver;
    bool enableSleeping = true;
    f32 sleepLinearVelocity = 0.05f;   // m/s
    f32 sleepAngularVelocity = 0.05f;  // rad/s
    f32 timeToSleep = 0.5f;            // seconds below the thresholds
    f32 aabbMargin = 0.05f;            // broadphase fattening
};

class World {
public:
    World() = default;
    explicit World(const WorldParams& params) : m_params(params) {}

    WorldParams& Params() { return m_params; }
    const WorldParams& Params() const { return m_params; }
    void SetGravity(const Vec3& g) { m_params.gravity = g; }

    BodyId AddBody(const RigidBody& body) {
        m_bodies.push_back(body);
        return static_cast<BodyId>(m_bodies.size() - 1);
    }
    usize BodyCount() const { return m_bodies.size(); }
    RigidBody& Body(BodyId id) { return m_bodies[id]; }
    const RigidBody& Body(BodyId id) const { return m_bodies[id]; }
    std::vector<RigidBody>& Bodies() { return m_bodies; }
    const std::vector<RigidBody>& Bodies() const { return m_bodies; }

    // Advances the simulation by one fixed step `dt` (seconds).
    void Step(f32 dt);

    // Broadphase candidate pairs for the current state (exposed for tests).
    std::vector<std::pair<BodyId, BodyId>> BroadphasePairs() const;

    // World-space AABB of a body including the broadphase margin.
    Math::AABB ComputeAABB(const RigidBody& body) const;

    i32 ActiveContactCount() const { return m_contactCount; }

private:
    struct CachedPoint {
        u32 featureId = 0;
        f32 normalImpulse = 0.0f;
        f32 tangentImpulse[2] = {0.0f, 0.0f};
    };
    struct CachedManifold {
        i32 count = 0;
        std::array<CachedPoint, kMaxContactPoints> pts{};
    };

    static u64 PairKey(BodyId a, BodyId b) {
        u32 lo = a < b ? a : b;
        u32 hi = a < b ? b : a;
        return (static_cast<u64>(hi) << 32) | static_cast<u64>(lo);
    }

    void IntegrateVelocities(f32 dt);
    void IntegratePositions(f32 dt);
    void UpdateSleeping(f32 dt);
    void ApplyConstraints(RigidBody& body) const;

    WorldParams m_params;
    std::vector<RigidBody> m_bodies;
    ContactSolver m_solver;
    std::unordered_map<u64, CachedManifold> m_cache;
    i32 m_contactCount = 0;
};

}  // namespace Luma::CRXSH

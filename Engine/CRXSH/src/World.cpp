#include "Luma/CRXSH/World.h"

#include <algorithm>
#include <cmath>

#include "Luma/Math/MathUtils.h"

namespace Luma::CRXSH {

Math::AABB World::ComputeAABB(const RigidBody& body) const {
    // Use the support function along each world axis so any shape is covered.
    const f32 g = m_params.aabbMargin;
    Math::AABB box;
    box.max = Vec3{Dot(body.Support(Vec3{1, 0, 0}), Vec3{1, 0, 0}) + g,
                   Dot(body.Support(Vec3{0, 1, 0}), Vec3{0, 1, 0}) + g,
                   Dot(body.Support(Vec3{0, 0, 1}), Vec3{0, 0, 1}) + g};
    box.min = Vec3{Dot(body.Support(Vec3{-1, 0, 0}), Vec3{1, 0, 0}) - g,
                   Dot(body.Support(Vec3{0, -1, 0}), Vec3{0, 1, 0}) - g,
                   Dot(body.Support(Vec3{0, 0, -1}), Vec3{0, 0, 1}) - g};
    return box;
}

std::vector<std::pair<BodyId, BodyId>> World::BroadphasePairs() const {
    const usize n = m_bodies.size();
    std::vector<Math::AABB> boxes(n);
    for (usize i = 0; i < n; ++i) boxes[i] = ComputeAABB(m_bodies[i]);

    // Sort-and-sweep on the X axis.
    std::vector<usize> order(n);
    for (usize i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](usize a, usize b) { return boxes[a].min.x < boxes[b].min.x; });

    std::vector<std::pair<BodyId, BodyId>> pairs;
    for (usize ii = 0; ii < n; ++ii) {
        usize i = order[ii];
        for (usize jj = ii + 1; jj < n; ++jj) {
            usize j = order[jj];
            if (boxes[j].min.x > boxes[i].max.x) break;  // no more X overlap
            const RigidBody& bi = m_bodies[i];
            const RigidBody& bj = m_bodies[j];
            // Two immovable bodies never generate contacts.
            if (!bi.CanMove() && !bj.CanMove()) continue;
            if (Math::Overlaps(boxes[i], boxes[j])) {
                pairs.emplace_back(static_cast<BodyId>(i), static_cast<BodyId>(j));
            }
        }
    }
    return pairs;
}

void World::IntegrateVelocities(f32 dt) {
    for (RigidBody& b : m_bodies) {
        if (b.type != BodyType::Dynamic || b.sleeping) continue;
        if (b.useGravity) b.linearVelocity = b.linearVelocity + m_params.gravity * (b.gravityScale * dt);
        b.linearVelocity = b.linearVelocity + b.force * (b.invMass * dt);
        b.angularVelocity = b.angularVelocity + b.InverseInertiaWorld() * (b.torque * dt);
        // Exponential damping.
        b.linearVelocity = b.linearVelocity * (1.0f / (1.0f + b.linearDamping * dt));
        b.angularVelocity = b.angularVelocity * (1.0f / (1.0f + b.angularDamping * dt));
        b.force = Vec3{0, 0, 0};
        b.torque = Vec3{0, 0, 0};
    }
}

void World::ApplyConstraints(RigidBody& body) const {
    if (body.constraints & kFreezePosX) body.linearVelocity.x = 0.0f;
    if (body.constraints & kFreezePosY) body.linearVelocity.y = 0.0f;
    if (body.constraints & kFreezePosZ) body.linearVelocity.z = 0.0f;
    if (body.constraints & kFreezeRotX) body.angularVelocity.x = 0.0f;
    if (body.constraints & kFreezeRotY) body.angularVelocity.y = 0.0f;
    if (body.constraints & kFreezeRotZ) body.angularVelocity.z = 0.0f;
}

void World::IntegratePositions(f32 dt) {
    for (RigidBody& b : m_bodies) {
        if (b.type == BodyType::Static) continue;
        if (b.type == BodyType::Dynamic && b.sleeping) continue;
        ApplyConstraints(b);
        b.position = b.position + b.linearVelocity * dt;
        b.orientation = IntegrateOrientation(b.orientation, b.angularVelocity, dt);
    }
}

void World::UpdateSleeping(f32 dt) {
    if (!m_params.enableSleeping) return;
    const f32 linSq = m_params.sleepLinearVelocity * m_params.sleepLinearVelocity;
    const f32 angSq = m_params.sleepAngularVelocity * m_params.sleepAngularVelocity;
    for (RigidBody& b : m_bodies) {
        if (b.type != BodyType::Dynamic) continue;
        if (LengthSq(b.linearVelocity) < linSq && LengthSq(b.angularVelocity) < angSq) {
            b.sleepTimer += dt;
            if (b.sleepTimer >= m_params.timeToSleep) {
                b.sleeping = true;
                b.linearVelocity = Vec3{0, 0, 0};
                b.angularVelocity = Vec3{0, 0, 0};
            }
        } else {
            b.sleepTimer = 0.0f;
            b.sleeping = false;
        }
    }
}

void World::Step(f32 dt) {
    if (!(dt > 0.0f) || !std::isfinite(dt)) return;

    IntegrateVelocities(dt);

    // Broadphase + narrowphase -> contact constraints, warm-started from cache.
    std::vector<std::pair<BodyId, BodyId>> pairs = BroadphasePairs();
    std::vector<ContactConstraint> contacts;
    contacts.reserve(pairs.size());
    std::unordered_map<u64, CachedManifold> nextCache;

    for (const auto& [ai, bi] : pairs) {
        RigidBody& a = m_bodies[ai];
        RigidBody& b = m_bodies[bi];
        Manifold m;
        if (!Collide(a, b, m) || m.count == 0) continue;

        // Wake a sleeping body when the other is moving appreciably.
        auto moving = [&](const RigidBody& body) {
            return body.type != BodyType::Static && !body.sleeping &&
                   (LengthSq(body.linearVelocity) > 1e-6f ||
                    LengthSq(body.angularVelocity) > 1e-6f);
        };
        if (a.sleeping && moving(b)) a.WakeUp();
        if (b.sleeping && moving(a)) b.WakeUp();
        if (!a.SolverMovable() && !b.SolverMovable()) continue;  // nothing to solve

        ContactConstraint c;
        c.a = ai;
        c.b = bi;
        c.normal = m.normal;
        c.friction = std::sqrt(std::max(a.friction, 0.0f) * std::max(b.friction, 0.0f));
        c.restitution = std::max(a.restitution, b.restitution);
        c.count = m.count;

        const CachedManifold* prev = nullptr;
        if (auto it = m_cache.find(PairKey(ai, bi)); it != m_cache.end()) prev = &it->second;

        for (i32 k = 0; k < m.count; ++k) {
            ContactPointConstraint& p = c.points[k];
            p.point = m.points[k].point;
            p.penetration = m.points[k].penetration;
            p.featureId = m.points[k].featureId;
            if (prev) {
                for (i32 q = 0; q < prev->count; ++q) {
                    if (prev->pts[static_cast<usize>(q)].featureId == p.featureId) {
                        p.normalImpulse = prev->pts[static_cast<usize>(q)].normalImpulse;
                        p.tangentImpulse[0] = prev->pts[static_cast<usize>(q)].tangentImpulse[0];
                        p.tangentImpulse[1] = prev->pts[static_cast<usize>(q)].tangentImpulse[1];
                        break;
                    }
                }
            }
        }
        contacts.push_back(c);
    }
    m_contactCount = static_cast<i32>(contacts.size());

    // Solve.
    m_solver.Prepare(m_bodies, contacts, dt, m_params.solver);
    m_solver.WarmStart(m_bodies, contacts);
    for (i32 iter = 0; iter < m_params.solver.velocityIterations; ++iter)
        m_solver.SolveVelocities(m_bodies, contacts);

    IntegratePositions(dt);
    UpdateSleeping(dt);

    // Persist impulses for next frame's warm start.
    for (const ContactConstraint& c : contacts) {
        CachedManifold cm;
        cm.count = c.count;
        for (i32 k = 0; k < c.count; ++k) {
            cm.pts[static_cast<usize>(k)].featureId = c.points[k].featureId;
            cm.pts[static_cast<usize>(k)].normalImpulse = c.points[k].normalImpulse;
            cm.pts[static_cast<usize>(k)].tangentImpulse[0] = c.points[k].tangentImpulse[0];
            cm.pts[static_cast<usize>(k)].tangentImpulse[1] = c.points[k].tangentImpulse[1];
        }
        nextCache[PairKey(c.a, c.b)] = cm;
    }
    m_cache.swap(nextCache);
}

}  // namespace Luma::CRXSH

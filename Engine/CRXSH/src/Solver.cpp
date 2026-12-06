#include "Luma/CRXSH/Solver.h"

#include "Luma/Math/MathUtils.h"

namespace Luma::CRXSH {
namespace {

void ApplyImpulse(RigidBody& body, const Mat3& invI, const Vec3& p, const Vec3& r) {
    if (!body.SolverMovable()) return;
    body.linearVelocity = body.linearVelocity + p * body.SolveInvMass();
    body.angularVelocity = body.angularVelocity + invI * Cross(r, p);
}

Vec3 PointVelocity(const RigidBody& body, const Vec3& r) {
    return body.linearVelocity + Cross(body.angularVelocity, r);
}

// Effective mass along a unit direction for a contact point.
f32 EffectiveMass(const RigidBody& a, const RigidBody& b, const Mat3& invIA,
                  const Mat3& invIB, const Vec3& rA, const Vec3& rB, const Vec3& dir) {
    Vec3 rnA = Cross(rA, dir);
    Vec3 rnB = Cross(rB, dir);
    f32 k = a.SolveInvMass() + b.SolveInvMass() + Dot(rnA, invIA * rnA) +
            Dot(rnB, invIB * rnB);
    return k > 0.0f ? 1.0f / k : 0.0f;
}

}  // namespace

void ContactSolver::Prepare(std::vector<RigidBody>& bodies,
                            std::vector<ContactConstraint>& contacts, f32 dt,
                            const SolverParams& params) {
    m_dt = dt;
    m_params = params;
    m_invInertiaWorld.resize(bodies.size());
    for (usize i = 0; i < bodies.size(); ++i)
        m_invInertiaWorld[i] = bodies[i].SolveInvInertiaWorld();

    for (ContactConstraint& c : contacts) {
        RigidBody& a = bodies[c.a];
        RigidBody& b = bodies[c.b];
        const Mat3& invIA = m_invInertiaWorld[c.a];
        const Mat3& invIB = m_invInertiaWorld[c.b];
        OrthonormalBasis(c.normal, c.t1, c.t2);
        for (i32 k = 0; k < c.count; ++k) {
            ContactPointConstraint& p = c.points[k];
            p.rA = p.point - a.position;
            p.rB = p.point - b.position;
            p.normalMass = EffectiveMass(a, b, invIA, invIB, p.rA, p.rB, c.normal);
            p.tangentMass[0] = EffectiveMass(a, b, invIA, invIB, p.rA, p.rB, c.t1);
            p.tangentMass[1] = EffectiveMass(a, b, invIA, invIB, p.rA, p.rB, c.t2);
            // Restitution from the approach velocity at this contact.
            Vec3 vrel = PointVelocity(b, p.rB) - PointVelocity(a, p.rA);
            f32 vn = Dot(vrel, c.normal);
            p.velocityBias = 0.0f;
            if (vn < -params.restitutionThreshold) p.velocityBias = -c.restitution * vn;
        }
    }
}

void ContactSolver::WarmStart(std::vector<RigidBody>& bodies,
                              std::vector<ContactConstraint>& contacts) {
    for (ContactConstraint& c : contacts) {
        RigidBody& a = bodies[c.a];
        RigidBody& b = bodies[c.b];
        const Mat3& invIA = m_invInertiaWorld[c.a];
        const Mat3& invIB = m_invInertiaWorld[c.b];
        for (i32 k = 0; k < c.count; ++k) {
            ContactPointConstraint& p = c.points[k];
            Vec3 impulse = c.normal * p.normalImpulse + c.t1 * p.tangentImpulse[0] +
                           c.t2 * p.tangentImpulse[1];
            ApplyImpulse(b, invIB, impulse, p.rB);
            ApplyImpulse(a, invIA, -impulse, p.rA);
        }
    }
}

void ContactSolver::SolveVelocities(std::vector<RigidBody>& bodies,
                                    std::vector<ContactConstraint>& contacts) {
    for (ContactConstraint& c : contacts) {
        RigidBody& a = bodies[c.a];
        RigidBody& b = bodies[c.b];
        const Mat3& invIA = m_invInertiaWorld[c.a];
        const Mat3& invIB = m_invInertiaWorld[c.b];

        // Friction first (uses last iteration's normal impulse) for stability.
        for (i32 k = 0; k < c.count; ++k) {
            ContactPointConstraint& p = c.points[k];
            f32 maxFriction = c.friction * p.normalImpulse;
            for (int ti = 0; ti < 2; ++ti) {
                const Vec3& tangent = ti == 0 ? c.t1 : c.t2;
                Vec3 vrel = PointVelocity(b, p.rB) - PointVelocity(a, p.rA);
                f32 vt = Dot(vrel, tangent);
                f32 lambda = -p.tangentMass[ti] * vt;
                f32 old = p.tangentImpulse[ti];
                f32 clamped = Math::Clamp(old + lambda, -maxFriction, maxFriction);
                lambda = clamped - old;
                p.tangentImpulse[ti] = clamped;
                Vec3 impulse = tangent * lambda;
                ApplyImpulse(b, invIB, impulse, p.rB);
                ApplyImpulse(a, invIA, -impulse, p.rA);
            }
        }

        // Normal (non-penetration + restitution + Baumgarte).
        for (i32 k = 0; k < c.count; ++k) {
            ContactPointConstraint& p = c.points[k];
            Vec3 vrel = PointVelocity(b, p.rB) - PointVelocity(a, p.rA);
            f32 vn = Dot(vrel, c.normal);
            f32 baumgarte = 0.0f;
            f32 correction = p.penetration - m_params.penetrationSlop;
            if (correction > 0.0f) {
                baumgarte = m_params.baumgarte / m_dt * correction;
                if (baumgarte > m_params.maxCorrectionVel) baumgarte = m_params.maxCorrectionVel;
            }
            f32 lambda = -p.normalMass * (vn - p.velocityBias - baumgarte);
            f32 old = p.normalImpulse;
            f32 clamped = old + lambda;
            if (clamped < 0.0f) clamped = 0.0f;
            lambda = clamped - old;
            p.normalImpulse = clamped;
            Vec3 impulse = c.normal * lambda;
            ApplyImpulse(b, invIB, impulse, p.rB);
            ApplyImpulse(a, invIA, -impulse, p.rA);
        }
    }
}

}  // namespace Luma::CRXSH

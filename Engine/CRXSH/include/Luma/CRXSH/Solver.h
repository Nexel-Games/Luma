#pragma once

#include <vector>

#include "Luma/CRXSH/Body.h"
#include "Luma/CRXSH/Collision.h"
#include "Luma/CRXSH/LinAlg.h"

// Sequential-impulse contact solver for the CRXSH core. Each contact point gets
// a non-penetration constraint (with Baumgarte position bias and restitution)
// and two Coulomb friction constraints. Accumulated impulses are clamped and
// carried between frames (warm starting) for stable stacking and resting.

namespace Luma::CRXSH {

struct SolverParams {
    i32 velocityIterations = 10;
    f32 baumgarte = 0.2f;            // position-correction stiffness
    f32 penetrationSlop = 0.005f;    // allowed overlap before correction
    f32 restitutionThreshold = 1.0f;  // |vn| below this => no bounce
    f32 maxCorrectionVel = 4.0f;     // clamp Baumgarte velocity (m/s)
};

struct ContactPointConstraint {
    Vec3 rA{0, 0, 0}, rB{0, 0, 0};
    f32 normalMass = 0.0f;
    f32 tangentMass[2] = {0.0f, 0.0f};
    f32 normalImpulse = 0.0f;
    f32 tangentImpulse[2] = {0.0f, 0.0f};
    f32 velocityBias = 0.0f;  // restitution target
    f32 penetration = 0.0f;
    u32 featureId = 0;
    Vec3 point{0, 0, 0};
};

struct ContactConstraint {
    BodyId a = kInvalidBody;
    BodyId b = kInvalidBody;
    Vec3 normal{0, 1, 0};  // A->B
    Vec3 t1{1, 0, 0}, t2{0, 0, 1};
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    i32 count = 0;
    ContactPointConstraint points[kMaxContactPoints];
};

// Per-body world-space inverse inertia tensors, parallel to the body array.
class ContactSolver {
public:
    void Prepare(std::vector<RigidBody>& bodies, std::vector<ContactConstraint>& contacts,
                 f32 dt, const SolverParams& params);
    void WarmStart(std::vector<RigidBody>& bodies, std::vector<ContactConstraint>& contacts);
    void SolveVelocities(std::vector<RigidBody>& bodies,
                         std::vector<ContactConstraint>& contacts);

private:
    std::vector<Mat3> m_invInertiaWorld;
    f32 m_dt = 0.0f;
    SolverParams m_params;
};

}  // namespace Luma::CRXSH

#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Mat3.hpp>
#include <Luma/CRXSH/Collision/ContactManifold.hpp>
#include <vector>

namespace Luma::CRXSH::Dynamics {

struct VelocityConstraintPoint {
    Math::Vec3 rA; // Vector from body A center of mass to contact point
    Math::Vec3 rB; // Vector from body B center of mass to contact point
    Math::Vec3 normal;
    Math::Vec3 tangent1;
    Math::Vec3 tangent2;
    Real normalMass{0.0f};
    Real tangentMass1{0.0f};
    Real tangentMass2{0.0f};
    Real normalBias{0.0f};
    Real accumulatedNormalImpulse{0.0f};
    Real accumulatedTangentImpulse1{0.0f};
    Real accumulatedTangentImpulse2{0.0f};
    Real friction{0.5f};
    Real restitution{0.0f};
};

struct ContactConstraint {
    BodyHandle bodyA;
    BodyHandle bodyB;
    VelocityConstraintPoint points[4];
    uint8_t pointCount{0};
    Real friction{0.5f};
    Real restitution{0.0f};
};

} // namespace Luma::CRXSH::Dynamics

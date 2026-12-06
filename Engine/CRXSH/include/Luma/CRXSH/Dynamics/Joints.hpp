#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>

namespace Luma::CRXSH::Dynamics {

enum class JointType : uint8_t {
    Distance = 0,
    BallAndSocket,
    Fixed,
    Hinge,
    Slider
};

struct DistanceJointDesc {
    BodyHandle bodyA;
    BodyHandle bodyB;
    Math::Vec3 localAnchorA{Math::Vec3::zero()};
    Math::Vec3 localAnchorB{Math::Vec3::zero()};
    Real targetDistance{1.0f};
    Real stiffness{1.0f};
    Real damping{0.1f};
};

struct BallSocketJointDesc {
    BodyHandle bodyA;
    BodyHandle bodyB;
    Math::Vec3 localAnchorA{Math::Vec3::zero()};
    Math::Vec3 localAnchorB{Math::Vec3::zero()};
};

struct FixedJointDesc {
    BodyHandle bodyA;
    BodyHandle bodyB;
    Math::Vec3 localAnchorA{Math::Vec3::zero()};
    Math::Vec3 localAnchorB{Math::Vec3::zero()};
};

struct HingeJointDesc {
    BodyHandle bodyA;
    BodyHandle bodyB;
    Math::Vec3 localAnchorA{Math::Vec3::zero()};
    Math::Vec3 localAnchorB{Math::Vec3::zero()};
    Math::Vec3 localAxisA{Math::Vec3::unitY()};
    Math::Vec3 localAxisB{Math::Vec3::unitY()};
    bool enableLimit{false};
    Real minAngle{-Math::HalfPi};
    Real maxAngle{Math::HalfPi};
    bool enableMotor{false};
    Real motorTargetVelocity{0.0f}; // rad/s
    Real maxMotorTorque{50.0f};
};

struct SliderJointDesc {
    BodyHandle bodyA;
    BodyHandle bodyB;
    Math::Vec3 localAnchorA{Math::Vec3::zero()};
    Math::Vec3 localAnchorB{Math::Vec3::zero()};
    Math::Vec3 localAxisA{Math::Vec3::unitX()};
    bool enableLimit{false};
    Real minDistance{-1.0f};
    Real maxDistance{1.0f};
    bool enableMotor{false};
    Real motorTargetVelocity{0.0f}; // m/s
    Real maxMotorForce{50.0f};
};

} // namespace Luma::CRXSH::Dynamics

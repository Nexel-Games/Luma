#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>

namespace Luma::CRXSH {

enum class MotionType : uint8_t {
    Static = 0,
    Kinematic,
    Dynamic
};

struct RigidBodyDesc {
    Math::Transform transform{Math::Vec3::zero(), Math::Quat::identity()};
    Math::Vec3 linearVelocity{Math::Vec3::zero()};
    Math::Vec3 angularVelocity{Math::Vec3::zero()};
    MotionType motionType{MotionType::Dynamic};
    Real mass{1.0f};             // kg; must be > 0 for Dynamic
    Real linearDamping{0.0f};     // >= 0
    Real angularDamping{0.05f};   // >= 0
    bool gravityEnabled{true};
};

} // namespace Luma::CRXSH

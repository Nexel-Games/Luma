#pragma once

#include "Luma/Math/Math.h"
#include "Luma/Math/Transform.h"

#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>

// Conversions between engine math (Luma::Math) and CRXSH kernel math
// (Luma::CRXSH::Math). Both use a right-handed, Y-up, metres/kg/seconds
// convention and an {x,y,z[,w]} component layout, so the mapping is direct.
//
// Rotation crosses the boundary as a quaternion. On the engine side a
// TransformComponent stores Euler degrees composed Ry*Rx*Rz (see
// TransformComponent::Matrix / Math::EulerYXZDegrees); these helpers build and
// extract with the matching order so a round-trip is stable.

namespace Luma::CRXSH::EngineBridge {

inline Luma::CRXSH::Math::Vec3 ToKernel(const Luma::Math::Vec3& v) {
    return Luma::CRXSH::Math::Vec3{v.x, v.y, v.z};
}

inline Luma::Math::Vec3 ToEngine(const Luma::CRXSH::Math::Vec3& v) {
    return Luma::Math::Vec3{v.x, v.y, v.z};
}

inline Luma::CRXSH::Math::Quat ToKernel(const Luma::Math::Quat& q) {
    return Luma::CRXSH::Math::Quat{q.x, q.y, q.z, q.w};
}

inline Luma::Math::Quat ToEngineQuat(const Luma::CRXSH::Math::Quat& q) {
    return Luma::Math::Quat{q.x, q.y, q.z, q.w};
}

// Euler degrees (Ry*Rx*Rz) -> engine quaternion, matching TransformComponent.
inline Luma::Math::Quat EulerDegYXZToQuat(const Luma::Math::Vec3& deg) {
    using Luma::Math::Quat;
    using Luma::Math::Vec3;
    using Luma::Math::Radians;
    const Quat qx = Quat::FromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, Radians(deg.x));
    const Quat qy = Quat::FromAxisAngle(Vec3{0.0f, 1.0f, 0.0f}, Radians(deg.y));
    const Quat qz = Quat::FromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, Radians(deg.z));
    return qy * qx * qz;
}

// Engine quaternion -> Euler degrees (Ry*Rx*Rz) for writing back a Transform.
inline Luma::Math::Vec3 QuatToEulerDegYXZ(const Luma::Math::Quat& q) {
    return Luma::Math::EulerYXZDegrees(q);
}

// Convenience: build a kernel transform from an engine position + Euler degrees.
inline Luma::CRXSH::Math::Transform ToKernelTransform(const Luma::Math::Vec3& position,
                                                      const Luma::Math::Vec3& eulerDeg) {
    return Luma::CRXSH::Math::Transform{ToKernel(position), ToKernel(EulerDegYXZToQuat(eulerDeg))};
}

}  // namespace Luma::CRXSH::EngineBridge

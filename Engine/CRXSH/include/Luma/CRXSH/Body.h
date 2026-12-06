#pragma once

#include "Luma/CRXSH/LinAlg.h"
#include "Luma/CRXSH/Shapes.h"
#include "Luma/Core/Types.h"

// A rigid body in the CRXSH world. The body origin is its center of mass; the
// collider's localOffset shifts geometry relative to it. Orientation is a unit
// quaternion; the inverse inertia tensor is kept diagonal in the local frame
// and rotated into world space each step.

namespace Luma::CRXSH {

enum class BodyType : u8 {
    Static,     // never moves; infinite mass
    Kinematic,  // moved by its velocity only; unaffected by forces/contacts
    Dynamic,    // full simulation
};

// Freeze flags lock individual world-axis degrees of freedom.
enum ConstraintFlags : u32 {
    kFreezeNone = 0,
    kFreezePosX = 1u << 0,
    kFreezePosY = 1u << 1,
    kFreezePosZ = 1u << 2,
    kFreezeRotX = 1u << 3,
    kFreezeRotY = 1u << 4,
    kFreezeRotZ = 1u << 5,
};

using BodyId = u32;
inline constexpr BodyId kInvalidBody = 0xffffffffu;

struct RigidBody {
    BodyType type = BodyType::Dynamic;
    Collider collider;

    // State
    Vec3 position{0, 0, 0};            // center of mass, world space
    Quat orientation = Quat::Identity();
    Vec3 linearVelocity{0, 0, 0};
    Vec3 angularVelocity{0, 0, 0};     // rad/s, world space

    // Mass properties (derived from mass + collider via FinalizeMass()).
    f32 invMass = 0.0f;
    Vec3 invInertiaLocal{0, 0, 0};     // diagonal of the inverse local tensor

    // Material / damping
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    f32 linearDamping = 0.01f;
    f32 angularDamping = 0.05f;
    f32 gravityScale = 1.0f;
    bool useGravity = true;

    u32 constraints = kFreezeNone;

    // Sleeping
    bool sleeping = false;
    f32 sleepTimer = 0.0f;

    // Force accumulators (cleared each step after integration).
    Vec3 force{0, 0, 0};
    Vec3 torque{0, 0, 0};

    // Sets invMass / invInertiaLocal from a mass value (<= 0 => static-like).
    void FinalizeMass(f32 mass) {
        if (type != BodyType::Dynamic || mass <= 0.0f) {
            invMass = 0.0f;
            invInertiaLocal = Vec3{0, 0, 0};
            return;
        }
        invMass = 1.0f / mass;
        Vec3 inertia = collider.InertiaDiagonal(mass);
        invInertiaLocal = Vec3{inertia.x > 0.0f ? 1.0f / inertia.x : 0.0f,
                               inertia.y > 0.0f ? 1.0f / inertia.y : 0.0f,
                               inertia.z > 0.0f ? 1.0f / inertia.z : 0.0f};
    }

    bool IsDynamic() const { return type == BodyType::Dynamic; }
    bool CanMove() const { return type != BodyType::Static; }

    // A sleeping or non-dynamic body is immovable from the solver's point of
    // view (infinite mass), so contacts rest against it without pushing it.
    bool SolverMovable() const { return type == BodyType::Dynamic && !sleeping; }
    f32 SolveInvMass() const { return SolverMovable() ? invMass : 0.0f; }

    // Inverse inertia tensor in world space: R * diag(invInertiaLocal) * R^T.
    Mat3 InverseInertiaWorld() const {
        if (invInertiaLocal.x == 0.0f && invInertiaLocal.y == 0.0f &&
            invInertiaLocal.z == 0.0f) {
            return Mat3::Zero();
        }
        Mat3 r = Mat3::FromQuat(orientation);
        return r * Mat3::Diagonal(invInertiaLocal) * r.Transposed();
    }

    // Inverse inertia the solver should use (zero when immovable this step).
    Mat3 SolveInvInertiaWorld() const {
        return SolverMovable() ? InverseInertiaWorld() : Mat3::Zero();
    }

    // Rotates a world vector into the body's local frame (inverse rotation).
    Vec3 InverseRotate(const Vec3& v) const {
        Quat inv{-orientation.x, -orientation.y, -orientation.z, orientation.w};
        return inv.Rotate(v);
    }

    // World-space support point of the collider along `dir` (for GJK/EPA):
    // rotate the direction into local space, take the shape's support, then map
    // the resulting point back to world space.
    Vec3 Support(const Vec3& dir) const {
        Vec3 dLocal = InverseRotate(dir);
        Vec3 sLocal = collider.SupportLocal(dLocal) + collider.localOffset;
        return position + orientation.Rotate(sLocal);
    }

    // World-space center of the collider geometry (origin + offset).
    Vec3 ShapeCenterWorld() const {
        return position + orientation.Rotate(collider.localOffset);
    }

    void WakeUp() {
        if (type == BodyType::Dynamic) {
            sleeping = false;
            sleepTimer = 0.0f;
        }
    }
};

}  // namespace Luma::CRXSH

#include "Luma/CRXSH/Engine/PhysicsFluidColliders.h"

#include <algorithm>
#include <cmath>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
namespace {

Math::Vec3 Column(const Math::Mat4& m, int c) {
    return Math::Normalize(Math::Vec3{m.m[c * 4 + 0], m.m[c * 4 + 1], m.m[c * 4 + 2]});
}

bool Overlaps(const Math::Vec3& center, const Math::Vec3& extent, const Math::Vec3& lo,
              const Math::Vec3& hi) {
    return center.x + extent.x >= lo.x && center.x - extent.x <= hi.x &&
           center.y + extent.y >= lo.y && center.y - extent.y <= hi.y &&
           center.z + extent.z >= lo.z && center.z - extent.z <= hi.z;
}

}  // namespace

u32 CollectFluidColliders(const Scene& scene, const Math::Vec3& boundsMin,
                          const Math::Vec3& boundsMax, std::vector<FluidCollider>& out) {
    using namespace Math;
    const auto& reg = scene.Registry();
    const usize before = out.size();
    for (Entity entity : reg.view<const TransformComponent>()) {
        const auto& tf = reg.get<const TransformComponent>(entity);
        const Mat4 model = tf.Matrix();
        const Vec3 ax = Column(model, 0), ay = Column(model, 1), az = Column(model, 2);
        const Vec3 scale{std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)};
        FluidCollider c;
        Vec3 extent;  // world AABB half size, for the overlap test
        if (const auto* box = reg.try_get<const BoxColliderComponent>(entity)) {
            if (box->isTrigger) continue;
            const Vec3 h{box->halfExtents.x * scale.x, box->halfExtents.y * scale.y,
                         box->halfExtents.z * scale.z};
            c.centerKind = {tf.position.x, tf.position.y, tf.position.z,
                            static_cast<f32>(FluidCollider::Box)};
            c.axisX = {ax.x, ax.y, ax.z, h.x};
            c.axisY = {ay.x, ay.y, ay.z, h.y};
            c.axisZ = {az.x, az.y, az.z, h.z};
            extent = {std::abs(ax.x) * h.x + std::abs(ay.x) * h.y + std::abs(az.x) * h.z,
                      std::abs(ax.y) * h.x + std::abs(ay.y) * h.y + std::abs(az.y) * h.z,
                      std::abs(ax.z) * h.x + std::abs(ay.z) * h.y + std::abs(az.z) * h.z};
        } else if (const auto* sphere = reg.try_get<const SphereColliderComponent>(entity)) {
            if (sphere->isTrigger) continue;
            const f32 r = sphere->radius * std::max({scale.x, scale.y, scale.z});
            c.centerKind = {tf.position.x, tf.position.y, tf.position.z,
                            static_cast<f32>(FluidCollider::Sphere)};
            c.velocityRadius = {0.0f, 0.0f, 0.0f, r};
            extent = {r, r, r};
        } else {
            f32 radius = 0.0f, halfHeight = 0.0f;
            if (const auto* capsule = reg.try_get<const CapsuleColliderComponent>(entity)) {
                if (capsule->isTrigger) continue;
                radius = capsule->radius * std::max(scale.x, scale.z);
                halfHeight = capsule->halfHeight * scale.y;
            } else if (const auto* character =
                           reg.try_get<const PhysicsCharacterControllerComponent>(entity)) {
                radius = character->radius;
                halfHeight = std::max(0.0f, character->height * 0.5f - character->radius);
            } else {
                continue;
            }
            c.centerKind = {tf.position.x, tf.position.y, tf.position.z,
                            static_cast<f32>(FluidCollider::Capsule)};
            c.axisY = {ay.x, ay.y, ay.z, halfHeight};
            c.velocityRadius = {0.0f, 0.0f, 0.0f, radius};
            extent = {std::abs(ay.x) * halfHeight + radius, std::abs(ay.y) * halfHeight + radius,
                      std::abs(ay.z) * halfHeight + radius};
        }
        if (Overlaps(tf.position, extent, boundsMin, boundsMax)) out.push_back(c);
    }
    return static_cast<u32>(out.size() - before);
}

}  // namespace Luma

#include "Luma/CRXSH/Engine/PhysicsComponents.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "Luma/Navigation/NavigationService.h"
#include "Luma/Scene/NavigationSceneSystem.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma {
namespace {
Math::Vec3 AbsScale(const Math::Vec3& scale) {
    return {std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)};
}

bool IsDynamic(const entt::registry& registry, Entity entity) {
    const auto* body = registry.try_get<RigidBodyComponent>(entity);
    return body && body->motionType == BodyMotionType::Dynamic;
}

class ColliderNavigationSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "CRXSH.NavigationGeometry"; }

    void OnPlayBegin(Scene& scene) override {
        auto& registry = scene.Registry();
        std::vector<Navigation::Bounds> blockers;
        for (auto [entity, collider, transform] : registry.view<BoxColliderComponent, TransformComponent>().each()) {
            if (collider.isTrigger || IsDynamic(registry, entity)) continue;
            // A broad, thin horizontal box is a floor surface, not a wall. The
            // current grid build's walkable plane handles it; multi-elevation
            // height sampling is tracked separately from blocker extraction.
            const Math::Vec3 scale = AbsScale(transform.scale);
            const Math::Vec3 half{collider.halfExtents.x * scale.x, collider.halfExtents.y * scale.y, collider.halfExtents.z * scale.z};
            if (half.y <= 0.15f && half.x >= half.y * 4.0f && half.z >= half.y * 4.0f) continue;
            blockers.push_back({transform.position - half, transform.position + half});
        }
        for (auto [entity, collider, transform] : registry.view<SphereColliderComponent, TransformComponent>().each()) {
            if (collider.isTrigger || IsDynamic(registry, entity)) continue;
            const Math::Vec3 scale = AbsScale(transform.scale);
            const f32 radius = collider.radius * std::max({scale.x, scale.y, scale.z});
            const Math::Vec3 extent{radius, radius, radius};
            blockers.push_back({transform.position - extent, transform.position + extent});
        }
        for (auto [entity, collider, transform] : registry.view<CapsuleColliderComponent, TransformComponent>().each()) {
            if (collider.isTrigger || IsDynamic(registry, entity)) continue;
            const Math::Vec3 scale = AbsScale(transform.scale);
            const f32 radius = collider.radius * std::max(scale.x, scale.z);
            const f32 halfHeight = collider.halfHeight * scale.y + radius;
            const Math::Vec3 extent{radius, halfHeight, radius};
            blockers.push_back({transform.position - extent, transform.position + extent});
        }
        BuildNavigation(scene, nullptr, blockers);
    }
};
}  // namespace

std::unique_ptr<ISceneSystem> CreateColliderNavigationSystem() {
    return std::make_unique<ColliderNavigationSystem>();
}
}  // namespace Luma

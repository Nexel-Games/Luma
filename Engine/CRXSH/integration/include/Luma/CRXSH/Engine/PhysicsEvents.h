#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/Scene.h"  // Entity

// Engine-facing physics events and query results. These carry ECS entities, not
// kernel handles, so gameplay code never sees a Luma::CRXSH handle.

namespace Luma {

enum class PhysicsEventType : u8 {
    CollisionEnter = 0,
    CollisionStay,
    CollisionExit,
    TriggerEnter,
    TriggerStay,
    TriggerExit
};

struct PhysicsContactEvent {
    PhysicsEventType type = PhysicsEventType::CollisionEnter;
    Entity a = kNullEntity;
    Entity b = kNullEntity;
    Math::Vec3 point{0.0f, 0.0f, 0.0f};
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
};

struct PhysicsRayHit {
    Entity entity = kNullEntity;
    Math::Vec3 point{0.0f, 0.0f, 0.0f};
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    f32 distance = 0.0f;
    bool hit = false;
};

}  // namespace Luma

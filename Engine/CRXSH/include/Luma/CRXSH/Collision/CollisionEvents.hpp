#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Collision/ContactManifold.hpp>

namespace Luma::CRXSH::Collision {

enum class CollisionEventType : uint8_t {
    CollisionEnter = 0,
    CollisionStay,
    CollisionExit,
    TriggerEnter,
    TriggerStay,
    TriggerExit
};

struct CollisionEvent {
    CollisionEventType type{CollisionEventType::CollisionEnter};
    BodyHandle bodyA;
    BodyHandle bodyB;
    ContactManifold manifold;
};

class ICollisionEventListener {
public:
    virtual ~ICollisionEventListener() = default;
    virtual void onCollisionEvent(const CollisionEvent& event) = 0;
};

} // namespace Luma::CRXSH::Collision

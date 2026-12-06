#include "Luma/CRXSH/PhysicsSystem.h"

#include <cmath>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Luma/CRXSH/World.h"
#include "Luma/Core/Log.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Quat.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma {
namespace {

using CRXSH::BodyId;
using CRXSH::RigidBody;
using CRXSH::World;
using Math::Quat;
using Math::Vec3;

// Euler (degrees, YXZ intrinsic) -> quaternion, matching TransformComponent::Matrix
// (RotY * RotX * RotZ).
Quat QuatFromEulerDegrees(const Vec3& deg) {
    Quat qx = Quat::FromAxisAngle(Vec3{1, 0, 0}, Math::Radians(deg.x));
    Quat qy = Quat::FromAxisAngle(Vec3{0, 1, 0}, Math::Radians(deg.y));
    Quat qz = Quat::FromAxisAngle(Vec3{0, 0, 1}, Math::Radians(deg.z));
    return qy * qx * qz;
}

// Quaternion -> Euler (degrees, YXZ) consistent with the above.
Vec3 EulerDegreesFromQuat(const Quat& q) {
    CRXSH::Mat3 r = CRXSH::Mat3::FromQuat(q);
    // (row, col) at m[col*3 + row].
    f32 m12 = r.m[7];  // R12
    f32 x, y, z;
    f32 clamped = Math::Clamp(-m12, -1.0f, 1.0f);
    x = std::asin(clamped);
    if (std::abs(m12) < 0.99999f) {
        y = std::atan2(r.m[6], r.m[8]);  // atan2(R02, R22)
        z = std::atan2(r.m[1], r.m[4]);  // atan2(R10, R11)
    } else {
        z = 0.0f;
        if (-m12 > 0.0f)
            y = std::atan2(r.m[3], r.m[0]);   // atan2(R01, R00)
        else
            y = std::atan2(-r.m[3], r.m[0]);  // atan2(-R01, R00)
    }
    return Vec3{Math::Degrees(x), Math::Degrees(y), Math::Degrees(z)};
}

f32 MaxComponent(const Vec3& v) {
    return Math::Max(Math::Max(std::abs(v.x), std::abs(v.y)), std::abs(v.z));
}

// Builds a CRXSH collider from the component, scaled by the transform scale.
CRXSH::Collider MakeCollider(const ColliderComponent& cc, const Vec3& scale) {
    CRXSH::Collider col;
    col.localOffset = CRXSH::Mul(cc.offset, scale);
    switch (cc.shape) {
        case ColliderShape::Box:
            col.type = CRXSH::ShapeType::Box;
            col.halfExtents = CRXSH::Mul(cc.halfExtents, scale);
            break;
        case ColliderShape::Sphere:
            col.type = CRXSH::ShapeType::Sphere;
            col.radius = cc.radius * MaxComponent(scale);
            break;
        case ColliderShape::Capsule:
            col.type = CRXSH::ShapeType::Capsule;
            col.radius = cc.radius * Math::Max(std::abs(scale.x), std::abs(scale.z));
            col.halfHeight = cc.halfHeight * std::abs(scale.y);
            break;
        case ColliderShape::Convex:
            col.type = CRXSH::ShapeType::Convex;
            if (cc.convexPoints.empty()) {
                // Fall back to the box corners so the shape is still a real hull.
                Vec3 he = CRXSH::Mul(cc.halfExtents, scale);
                for (int sx = -1; sx <= 1; sx += 2)
                    for (int sy = -1; sy <= 1; sy += 2)
                        for (int sz = -1; sz <= 1; sz += 2)
                            col.points.push_back(Vec3{he.x * static_cast<f32>(sx),
                                                      he.y * static_cast<f32>(sy),
                                                      he.z * static_cast<f32>(sz)});
            } else {
                col.points.reserve(cc.convexPoints.size());
                for (const Vec3& p : cc.convexPoints) col.points.push_back(CRXSH::Mul(p, scale));
            }
            break;
    }
    return col;
}

CRXSH::BodyType ToCrxshType(PhysicsBodyType t) {
    switch (t) {
        case PhysicsBodyType::Static: return CRXSH::BodyType::Static;
        case PhysicsBodyType::Kinematic: return CRXSH::BodyType::Kinematic;
        default: return CRXSH::BodyType::Dynamic;
    }
}

u32 ConstraintFlags(const RigidBodyComponent& rb) {
    u32 f = CRXSH::kFreezeNone;
    if (rb.freezePositionX) f |= CRXSH::kFreezePosX;
    if (rb.freezePositionY) f |= CRXSH::kFreezePosY;
    if (rb.freezePositionZ) f |= CRXSH::kFreezePosZ;
    if (rb.freezeRotationX) f |= CRXSH::kFreezeRotX;
    if (rb.freezeRotationY) f |= CRXSH::kFreezeRotY;
    if (rb.freezeRotationZ) f |= CRXSH::kFreezeRotZ;
    return f;
}

// --- The scene system ---------------------------------------------------------

class PhysicsSceneSystem : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Physics"; }

    void OnPlayBegin(Scene& scene) override {
        PhysicsSettings s = PhysicsSettingsGlobal();
        CRXSH::WorldParams wp;
        wp.gravity = s.gravity;
        wp.enableSleeping = s.enableSleeping;
        wp.solver.velocityIterations = s.velocityIterations;
        wp.solver.baumgarte = s.baumgarte;
        wp.solver.penetrationSlop = s.penetrationSlop;

        SceneState state;
        state.world = World(wp);

        entt::registry& reg = scene.Registry();
        for (auto [e, collider] : reg.view<ColliderComponent>().each()) {
            const TransformComponent* tr = reg.try_get<TransformComponent>(e);
            TransformComponent identity;
            const TransformComponent& t = tr ? *tr : identity;

            RigidBody body;
            body.collider = MakeCollider(collider, t.scale);
            body.friction = collider.friction;
            body.restitution = collider.restitution;
            body.position = t.position;
            body.orientation = QuatFromEulerDegrees(t.rotationEuler);

            const RigidBodyComponent* rb = reg.try_get<RigidBodyComponent>(e);
            if (rb) {
                body.type = ToCrxshType(rb->bodyType);
                body.linearDamping = rb->linearDamping;
                body.angularDamping = rb->angularDamping;
                body.gravityScale = rb->gravityScale;
                body.useGravity = rb->useGravity;
                body.linearVelocity = rb->initialLinearVelocity;
                body.angularVelocity = rb->initialAngularVelocity;
                body.constraints = ConstraintFlags(*rb);
                body.FinalizeMass(rb->mass);
            } else {
                body.type = CRXSH::BodyType::Static;  // collider-only => static
                body.FinalizeMass(0.0f);
            }

            BodyId id = state.world.AddBody(body);
            state.entities.push_back(e);
            state.bodies.push_back(id);
        }

        m_scenes[&scene] = std::move(state);
        LUMA_LOG_INFO("Physics", "Play begin: {} physics bodies",
                      m_scenes[&scene].world.BodyCount());
    }

    void FixedUpdate(Scene& scene, f64 dt) override {
        auto it = m_scenes.find(&scene);
        if (it == m_scenes.end()) return;
        SceneState& state = it->second;
        entt::registry& reg = scene.Registry();

        // Mirror kinematic bodies from their (possibly scripted) transforms.
        for (usize i = 0; i < state.entities.size(); ++i) {
            RigidBody& body = state.world.Body(state.bodies[i]);
            if (body.type != CRXSH::BodyType::Kinematic) continue;
            Entity e = state.entities[i];
            if (const TransformComponent* t = reg.try_get<TransformComponent>(e)) {
                body.position = t->position;
                body.orientation = QuatFromEulerDegrees(t->rotationEuler);
            }
        }

        state.world.Step(static_cast<f32>(dt));

        // Write dynamic/kinematic poses back to the transforms.
        for (usize i = 0; i < state.entities.size(); ++i) {
            const RigidBody& body = state.world.Body(state.bodies[i]);
            if (body.type == CRXSH::BodyType::Static) continue;
            Entity e = state.entities[i];
            if (TransformComponent* t = reg.try_get<TransformComponent>(e)) {
                t->position = body.position;
                t->rotationEuler = EulerDegreesFromQuat(body.orientation);
            }
        }
    }

    void OnPlayEnd(Scene& scene) override { m_scenes.erase(&scene); }

private:
    struct SceneState {
        World world;
        std::vector<Entity> entities;
        std::vector<BodyId> bodies;
    };
    std::unordered_map<Scene*, SceneState> m_scenes;
};

}  // namespace

PhysicsSettings& PhysicsSettingsGlobal() {
    static PhysicsSettings settings;
    return settings;
}

RegistrationToken RegisterCrxshPhysics(SceneSystemRegistry& registry) {
    // Order 0: physics runs before gameplay Update systems. FixedUpdate is what
    // steps the world.
    return registry.Register(std::make_unique<PhysicsSceneSystem>(), 0);
}

void EnsureCrxshPhysics() {
    static RegistrationToken token = RegisterCrxshPhysics(SceneSystems());
    (void)token;
}

}  // namespace Luma

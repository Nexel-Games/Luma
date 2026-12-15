#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/CRXSH/Engine/PhysicsEvents.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/SceneSystems.h"

// The CRXSH physics scene system.
//
// Registered through SceneSystems(). It owns one kernel PhysicsWorld per active
// play session and drives the full Play lifecycle:
//   OnPlayBegin  - build kernel bodies/colliders from the play copy's physics
//                  components (never the authoring scene).
//   FixedUpdate  - push kinematic transforms in, step the world, write dynamic
//                  body transforms back to the ECS.
//   OnPlayEnd    - release the world; the play scene (and its transient body
//                  references) is discarded by the SceneRunner.
//
// Physics therefore runs only in Play/Simulate and never mutates authoring data.

namespace Luma::CRXSH {
class PhysicsWorld;
}

namespace Luma {

struct MeshData;  // Luma/RHI/MeshData.h

class PhysicsSceneSystem : public ISceneSystem {
public:
    explicit PhysicsSceneSystem(Math::Vec3 gravity = Math::Vec3{0.0f, -9.81f, 0.0f});
    ~PhysicsSceneSystem() override;

    std::string_view Id() const override { return "CRXSH.Physics"; }

    void OnPlayBegin(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 dt) override;
    void OnPlayEnd(Scene& scene) override;

    void SetGravity(Math::Vec3 gravity) { m_gravity = gravity; }
    Math::Vec3 Gravity() const { return m_gravity; }

    // Number of kernel bodies built for a scene's active session (0 if none).
    usize ActiveBodyCount(Scene& scene) const;

    // --- Character controllers ---------------------------------------------
    usize ActiveCharacterCount(Scene& scene) const;
    // True if the entity has an active character controller that is grounded.
    bool IsCharacterGrounded(Scene& scene, Entity entity) const;

    // --- Vehicles ----------------------------------------------------------
    usize ActiveVehicleCount(Scene& scene) const;
    // Forward speed (m/s) of the entity's vehicle; false if it has none.
    bool GetVehicleForwardSpeed(Scene& scene, Entity entity, f32& out) const;

    // --- Deformables (cloth, soft body) ------------------------------------
    usize ActiveClothCount(Scene& scene) const;
    // Fills `out` with the entity's current deformed cloth surface (positions +
    // normals + indices, one section). The render/editor layer uploads this via
    // SceneRenderer::UploadMesh once, then SceneRenderer::UpdateDynamicMesh each
    // frame. False if the entity has no active cloth.
    bool GetClothRenderMesh(Scene& scene, Entity entity, MeshData& out) const;

    usize ActiveSoftBodyCount(Scene& scene) const;
    // Current deformed soft-body surface; same upload/update contract as cloth.
    bool GetSoftBodyRenderMesh(Scene& scene, Entity entity, MeshData& out) const;

    // --- Runtime API (valid for a scene with an active play session) --------

    // Collision/trigger events accumulated since the last call, in order. The
    // session's queue is emptied by this call.
    std::vector<PhysicsContactEvent> DrainContactEvents(Scene& scene);

    // Closest body hit by the ray. `layerMask` filters which collider layers are
    // eligible. Returns false (and out.hit == false) if nothing is hit.
    bool Raycast(Scene& scene, const Math::Vec3& origin, const Math::Vec3& direction,
                 f32 maxDistance, PhysicsRayHit& out, u32 layerMask = 0xFFFFFFFFu) const;

    // Forces/velocity on a dynamic body, addressed by its entity. No-op (returns
    // false) if the entity has no active body.
    bool ApplyImpulse(Scene& scene, Entity entity, const Math::Vec3& impulse);
    bool ApplyForce(Scene& scene, Entity entity, const Math::Vec3& force);
    bool ApplyForceAtPoint(Scene& scene, Entity entity, const Math::Vec3& force, const Math::Vec3& worldPoint);
    bool ApplyTorque(Scene& scene, Entity entity, const Math::Vec3& torque);
    bool SetLinearVelocity(Scene& scene, Entity entity, const Math::Vec3& velocity);
    bool GetLinearVelocity(Scene& scene, Entity entity, Math::Vec3& out) const;
    bool GetAngularVelocity(Scene& scene, Entity entity, Math::Vec3& out) const;

    // --- Mesh collider geometry ---------------------------------------------
    // Loads a mesh's CPU triangle soup (local space, before entity scale) by
    // virtual asset path, for MeshCollider components that reference an imported
    // static mesh. Injected by the host (editor/runtime) so the physics module
    // stays free of any asset-pipeline dependency. Return false if the mesh
    // cannot be loaded.
    using MeshGeometryResolver =
        std::function<bool(const std::string& virtualPath, std::vector<Math::Vec3>& outPositions,
                           std::vector<u32>& outIndices)>;
    void SetMeshGeometryResolver(MeshGeometryResolver resolver) { m_meshResolver = std::move(resolver); }

private:
    struct Session;
    Session* FindSession(Scene& scene);
    const Session* FindSession(Scene& scene) const;

    Math::Vec3 m_gravity;
    MeshGeometryResolver m_meshResolver;
    std::unordered_map<Scene*, std::unique_ptr<Session>> m_sessions;
};

// The physics system currently simulating `scene` (set between OnPlayBegin and
// OnPlayEnd), or null. Lets the Unified Engine API reach the live world without a
// global "current world". Main-thread only.
PhysicsSceneSystem* ActivePhysicsSystem(Scene& scene);

}  // namespace Luma

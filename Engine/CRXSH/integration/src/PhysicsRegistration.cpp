#include "Luma/CRXSH/Engine/PhysicsRegistration.h"

#include <memory>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsReflection.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma {

std::unique_ptr<ISceneSystem> CreateColliderNavigationSystem();

namespace {

ComponentDesc PhysicsComponent(std::string id, std::string displayName, std::string tooltip,
                               std::string icon) {
    ComponentDesc d;
    d.id = std::move(id);
    d.displayName = std::move(displayName);
    d.category = "Physics";
    d.tooltip = std::move(tooltip);
    d.icon = std::move(icon);
    d.owner = "Engine";
    return d;
}

}  // namespace

RegistrationSet RegisterCrxshPhysics(ComponentRegistry& components, SceneSystemRegistry& systems,
                                     Math::Vec3 gravity,
                                     PhysicsSceneSystem::MeshGeometryResolver meshResolver) {
    RegistrationSet set;

    set.Add(components.Register<RigidBodyComponent>(PhysicsComponent(
        "RigidBody", "Rigid Body",
        "Simulates this entity as a static, dynamic or kinematic physics body.", "RigidBody")));
    set.Add(components.Register<BoxColliderComponent>(PhysicsComponent(
        "BoxCollider", "Box Collider", "A box collision shape for physics.", "Cube")));
    set.Add(components.Register<SphereColliderComponent>(PhysicsComponent(
        "SphereCollider", "Sphere Collider", "A sphere collision shape for physics.", "Sphere")));
    set.Add(components.Register<CapsuleColliderComponent>(PhysicsComponent(
        "CapsuleCollider", "Capsule Collider", "A capsule collision shape for physics.",
        "Cylinder")));
    set.Add(components.Register<MeshColliderComponent>(PhysicsComponent(
        "MeshCollider", "Mesh Collider",
        "A collider built from a mesh (this entity's ProMesh or static mesh, or an explicit mesh "
        "asset). Convex Hull works for any body; Triangle Mesh is concave and static-only.",
        "Mesh")));
    set.Add(components.Register<TerrainColliderComponent>(PhysicsComponent(
        "TerrainCollider", "Terrain Collider",
        "Collision for the landscape on this actor: objects rest on and collide with the terrain.",
        "Landscape")));
    set.Add(components.Register<JointComponent>(PhysicsComponent(
        "Joint", "Physics Joint",
        "Constrains this body to another body or the world (distance, hinge, slider, ball-socket).",
        "PhysicsJoint")));
    set.Add(components.Register<PhysicsCharacterControllerComponent>(PhysicsComponent(
        "PhysicsCharacterController", "Physics Character Controller",
        "A kinematic capsule controller that walks, climbs steps and slides on slopes.",
        "CharacterController")));
    set.Add(components.Register<VehicleComponent>(PhysicsComponent(
        "Vehicle", "Vehicle",
        "A raycast vehicle (suspension, steering, drive) built on this entity's chassis body.",
        "Vehicle")));
    set.Add(components.Register<ClothComponent>(PhysicsComponent(
        "Cloth", "Cloth",
        "A simulated XPBD cloth sheet that drapes, folds and collides.",
        "Cloth")));
    set.Add(components.Register<SoftBodyComponent>(PhysicsComponent(
        "SoftBody", "Soft Body",
        "A deformable volumetric soft body (XPBD tetrahedral jello).",
        "ActorCube")));

    std::string error;
    auto physicsSystem = std::make_unique<PhysicsSceneSystem>(gravity);
    if (meshResolver) physicsSystem->SetMeshGeometryResolver(std::move(meshResolver));
    RegistrationToken systemToken = systems.Register(std::move(physicsSystem), /*order=*/0, &error);
    set.Add(std::move(systemToken));
    RegistrationToken navigationToken =
        systems.Register(CreateColliderNavigationSystem(), /*order=*/-5, &error);
    set.Add(std::move(navigationToken));

    return set;
}

RegistrationSet RegisterCrxshPhysics(Math::Vec3 gravity,
                                     PhysicsSceneSystem::MeshGeometryResolver meshResolver) {
    return RegisterCrxshPhysics(Components(), SceneSystems(), gravity, std::move(meshResolver));
}

}  // namespace Luma

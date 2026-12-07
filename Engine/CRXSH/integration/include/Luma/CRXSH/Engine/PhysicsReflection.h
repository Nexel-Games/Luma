#pragma once

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/Serialization/Reflection.h"

// Reflection descriptors for the CRXSH physics components. These drive scene
// serialization and the default (reflection-based) Inspector drawer, exactly
// like the built-in scene components in Luma/Scene/ComponentReflection.h.

namespace Luma {

template <>
const TypeInfo<RigidBodyComponent>& GetTypeInfo<RigidBodyComponent>();
template <>
const TypeInfo<BoxColliderComponent>& GetTypeInfo<BoxColliderComponent>();
template <>
const TypeInfo<SphereColliderComponent>& GetTypeInfo<SphereColliderComponent>();
template <>
const TypeInfo<CapsuleColliderComponent>& GetTypeInfo<CapsuleColliderComponent>();
template <>
const TypeInfo<MeshColliderComponent>& GetTypeInfo<MeshColliderComponent>();
template <>
const TypeInfo<TerrainColliderComponent>& GetTypeInfo<TerrainColliderComponent>();
template <>
const TypeInfo<JointComponent>& GetTypeInfo<JointComponent>();
template <>
const TypeInfo<PhysicsCharacterControllerComponent>& GetTypeInfo<PhysicsCharacterControllerComponent>();
template <>
const TypeInfo<VehicleComponent>& GetTypeInfo<VehicleComponent>();
template <>
const TypeInfo<ClothComponent>& GetTypeInfo<ClothComponent>();
template <>
const TypeInfo<SoftBodyComponent>& GetTypeInfo<SoftBodyComponent>();

}  // namespace Luma

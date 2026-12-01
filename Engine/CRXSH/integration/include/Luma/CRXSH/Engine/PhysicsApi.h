#pragma once

#include <vector>

#include "Luma/API/Context.h"
#include "Luma/API/Handles.h"
#include "Luma/API/Result.h"
#include "Luma/CRXSH/Engine/PhysicsEvents.h"
#include "Luma/Math/Math.h"

// Physics API — the CRXSH gameplay surface in the Unified Engine API.
//
// These free functions mirror the other API domains (TransformApi, etc.): they
// act on an ApiContext whose scene is simulating under a CRXSH PhysicsSceneSystem
// (Play/Simulate). They take a non-const context because physics is a runtime
// system; queries still only need ReadScene, writes need WriteComponents + the
// owner thread. Entities are addressed by EntityHandle, never kernel handles.
//
// Living in the physics module keeps Engine/API free of any physics dependency.

namespace Luma::API::PhysicsApi {

// Closest body hit by a world-space ray. Status::ResourceUnavailable if the
// scene has no active physics session; NotFound if the ray hits nothing.
Result<PhysicsRayHit> Raycast(ApiContext& ctx, Math::Vec3 origin, Math::Vec3 direction,
                              f32 maxDistance, u32 layerMask = 0xFFFFFFFFu);

// Central force / impulse / velocity on a dynamic body (WriteComponents + owner thread).
VoidResult ApplyImpulse(ApiContext& ctx, EntityHandle entity, Math::Vec3 impulse);
VoidResult ApplyForce(ApiContext& ctx, EntityHandle entity, Math::Vec3 force);
VoidResult SetLinearVelocity(ApiContext& ctx, EntityHandle entity, Math::Vec3 velocity);
Result<Math::Vec3> GetLinearVelocity(ApiContext& ctx, EntityHandle entity);

// Collision/trigger events since the last drain (requires the Events permission).
Result<std::vector<PhysicsContactEvent>> DrainContactEvents(ApiContext& ctx);

}  // namespace Luma::API::PhysicsApi

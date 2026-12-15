#pragma once

#include <string>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// NOTE: component field changes here must be mirrored in PhysicsReflection.cpp.

// ECS components for the CRXSH Physics Framework.
//
// These are engine-side authoring data (plain, reflected, serialized, Inspector
// drawn). The CRXSH kernel (Luma::CRXSH::PhysicsWorld) never sees them: the
// physics scene system (PhysicsSceneSystem) translates them into kernel bodies
// and colliders at play begin and writes simulated transforms back each step.
//
// They live in namespace Luma (like the other built-in components) so the scene
// serializer and component registry treat them exactly like any other component.

namespace Luma {

// Simulated motion of a body. Mirrors Luma::CRXSH::MotionType but is an engine
// type so no kernel header leaks into the scene/serialization layer.
enum class BodyMotionType : u8 {
    Static = 0,   // never moves (ground, walls)
    Dynamic,      // fully simulated (falls, collides, reacts to forces)
    Kinematic     // moved by code/animation, pushes dynamic bodies
};

// Marks an entity as a rigid body. A collider component on the same entity gives
// it shape; a collider with no RigidBody is treated as a Static body.
struct RigidBodyComponent {
    BodyMotionType motionType = BodyMotionType::Dynamic;
    f32 mass = 1.0f;              // kg; > 0 for Dynamic
    f32 linearDamping = 0.0f;    // >= 0
    f32 angularDamping = 0.05f;  // >= 0
    bool gravityEnabled = true;
};

// Collision filtering, shared by every collider. `layer` is this collider's
// membership bitmask; `collidesWith` is the mask of layers it may touch. Two
// colliders interact only if each is in the other's mask. A trigger (sensor)
// reports enter/stay/exit events but produces no physical contact response.
//
// Defaults (layer 1, collidesWith all) mean "collides with everything".

// Shared collider settings. Each concrete collider carries its own shape fields.
struct BoxColliderComponent {
    Math::Vec3 halfExtents{0.5f, 0.5f, 0.5f};  // metres, before entity scale
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    bool isTrigger = false;
    u32 layer = 1;
    u32 collidesWith = 0xFFFFFFFFu;
};

struct SphereColliderComponent {
    f32 radius = 0.5f;  // metres, before entity scale
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    bool isTrigger = false;
    u32 layer = 1;
    u32 collidesWith = 0xFFFFFFFFu;
};

// How a MeshCollider turns geometry into a collision shape.
//   ConvexHull   - the mesh (or each connected piece) collapses to its convex
//                  hull. Works for static, dynamic and kinematic bodies; a
//                  concave shape is approximated.
//   TriangleMesh - every triangle is kept, so concave interiors (rooms, bowls,
//                  pipes, ramps, stairs) collide exactly. STATIC ONLY: on a
//                  dynamic/kinematic body it falls back to the convex hull.
enum class MeshColliderKind : u8 { ConvexHull = 0, TriangleMesh };

// A collider built from a mesh when play starts, so editing or re-importing the
// mesh updates the collision with no extra sync. Geometry source, in order: the
// explicit `mesh` asset if set; else a ProMeshComponent on the same entity;
// else the entity's MeshRendererComponent static mesh. (Built-in primitives are
// not auto-collided — use a Box/Sphere/Capsule collider for those.)
struct MeshColliderComponent {
    MeshColliderKind kind = MeshColliderKind::ConvexHull;
    // Optional explicit source mesh as a virtual path ("/Game/.../SM_Rock");
    // empty uses the entity's own ProMesh or static mesh.
    std::string mesh;
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    bool isTrigger = false;
    u32 layer = 1;
    u32 collidesWith = 0xFFFFFFFFu;
};

enum class CapsuleAxis : u8 { X = 0, Y, Z };

struct CapsuleColliderComponent {
    f32 radius = 0.5f;      // metres, before entity scale
    f32 halfHeight = 0.5f;  // half the cylinder section, before entity scale
    f32 friction = 0.5f;
    f32 restitution = 0.0f;
    bool isTrigger = false;
    u32 layer = 1;
    u32 collidesWith = 0xFFFFFFFFu;
};

// Collision for the landscape on the same entity: a static height field built
// from its heightmap (and the entity transform) when play starts, so bodies,
// characters and vehicles rest on and collide with the terrain. Added to every
// new landscape.
struct TerrainColliderComponent {
    bool enabled = true;
    f32 friction = 0.8f;
    f32 restitution = 0.0f;
    u32 layer = 1;
    u32 collidesWith = 0xFFFFFFFFu;
};

// A physics constraint between this entity's rigid body and another body (or the
// world). The connected body is named: `connectedEntity` is the display name of
// the other entity; empty means "the world" (a fixed anchor at the connected
// anchor point). Names are resolved against the play scene at OnPlayBegin; give
// jointed entities unique names (the first match wins).
enum class JointKind : u8 { Distance = 0, BallSocket, Hinge, Slider };

struct JointComponent {
    JointKind kind = JointKind::Distance;
    std::string connectedEntity;              // "" = world

    Math::Vec3 localAnchor{0.0f, 0.0f, 0.0f};      // anchor on this body (local)
    Math::Vec3 connectedAnchor{0.0f, 0.0f, 0.0f};  // anchor on the other body / world point
    Math::Vec3 axis{0.0f, 1.0f, 0.0f};             // hinge/slider axis (local)

    // Distance joint.
    f32 distance = 1.0f;
    f32 stiffness = 1.0f;
    f32 damping = 0.1f;

    // Limits — hinge in degrees, slider in metres.
    bool enableLimit = false;
    f32 lowerLimit = -45.0f;
    f32 upperLimit = 45.0f;

    // Motor — hinge target in deg/s, slider in m/s.
    bool enableMotor = false;
    f32 motorTargetVelocity = 0.0f;
    f32 maxMotorForce = 50.0f;
};

// A kinematic, collision-driven character controller (a capsule that walks,
// climbs steps and slides on slopes) — distinct from the animation-only
// CharacterControllerComponent in the Scene module. An entity with this moves by
// `moveInput`/`jumpRequested` (set by gameplay each frame via the physics API or
// directly); the physics system drives it against the world and writes the
// resulting position to the Transform. The input fields are transient (not saved).
struct PhysicsCharacterControllerComponent {
    f32 height = 1.8f;
    f32 radius = 0.35f;
    f32 stepOffset = 0.35f;
    f32 slopeLimitDeg = 45.0f;
    f32 walkSpeed = 6.0f;
    f32 jumpSpeed = 5.5f;
    f32 airControl = 0.35f;
    f32 skinWidth = 0.03f;

    // Transient control inputs (consumed each fixed step; not serialized).
    Math::Vec3 moveInput{0.0f, 0.0f, 0.0f};  // world-space horizontal desired direction
    bool jumpRequested = false;
};

// A raycast vehicle built on this entity's chassis rigid body. Four wheels are
// derived from the track/wheelbase/mount parameters (front wheels steer); the
// chassis body must be Dynamic with a collider. Driven by transient throttle/
// steer/brake inputs. The chassis transform is synced like any dynamic body.
struct VehicleComponent {
    f32 trackWidth = 1.6f;            // left-right wheel separation (m)
    f32 wheelBase = 2.6f;            // front-rear wheel separation (m)
    f32 wheelMountHeight = 0.3f;     // wheel mount below the chassis centre (m)
    f32 wheelRadius = 0.35f;
    f32 suspensionRestLength = 0.5f;
    f32 suspensionStiffness = 35000.0f;
    f32 suspensionDamping = 3000.0f;
    f32 frictionSlip = 1.2f;
    f32 sideFrictionStiffness = 28000.0f;
    f32 maxDriveTorque = 1500.0f;
    f32 maxBrakeTorque = 3000.0f;
    f32 maxSteerAngleDeg = 31.5f;

    // Transient control inputs (not serialized).
    f32 throttle = 0.0f;  // -1..1
    f32 steer = 0.0f;     // -1..1
    f32 brake = 0.0f;     // 0..1
};

// A simulated cloth sheet (XPBD) whose deformed surface is produced each frame as
// a render mesh (see PhysicsSceneSystem::GetClothRenderMesh). The sheet's origin
// is the entity's Transform position. Orientation 0 = horizontal (XZ), 1 = vertical (XY).
struct ClothComponent {
    u32 resolutionX = 16;
    u32 resolutionZ = 16;
    f32 width = 3.0f;
    f32 height = 3.0f;
    u8 orientation = 0;  // 0 = HorizontalXZ, 1 = VerticalXY
    f32 totalMass = 2.0f;
    f32 bendingCompliance = 0.08f;  // higher = softer/drapier
    f32 damping = 0.015f;
    f32 airDrag = 0.35f;
    u32 solverIterations = 8;
    bool pinTopEdge = true;
    bool pinCornersOnly = false;
    bool groundCollision = true;
    f32 groundY = 0.0f;
    bool collideWithRigidBodies = true;
};

// A deformable volumetric soft body (XPBD tetrahedral lattice) centred on the
// entity's Transform. Its deformed surface is read back each frame as a render
// mesh (PhysicsSceneSystem::GetSoftBodyRenderMesh), the same way as cloth.
struct SoftBodyComponent {
    Math::Vec3 halfExtents{0.75f, 0.75f, 0.75f};
    u32 resolutionX = 3;
    u32 resolutionY = 3;
    u32 resolutionZ = 3;
    f32 totalMass = 3.0f;
    f32 stiffness = 0.35f;
    f32 edgeCompliance = 0.0001f;       // smaller = stiffer structure
    f32 volumePreservation = 0.90f;
    f32 volumeCompliance = 0.00005f;    // smaller = more incompressible (jello)
    f32 damping = 0.015f;
    u32 solverIterations = 8;
    bool groundCollision = true;
    f32 groundY = 0.0f;
    bool collideWithRigidBodies = true;
};

}  // namespace Luma

#pragma once

#include "Luma/Core/Registration.h"
#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/SceneSystems.h"

// Bridge between the engine-agnostic CRXSH physics core and the Scene/ECS. It
// registers a scene system that, per play session, builds a physics world from
// the RigidBody + Collider components, steps it on FixedUpdate, and writes the
// resulting poses back to each entity's Transform. Worlds are isolated per
// Scene*, so concurrent play sessions never share state.

namespace Luma {

// Global physics tuning. The editor's Project Settings "Physics" page binds to
// this; the physics scene system snapshots it when a play session begins.
// (Fixed timestep and substeps are not here — they live in SimulationSettings,
// which SceneRunner already consumes.)
struct PhysicsSettings {
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    i32 velocityIterations = 10;    // sequential-impulse solver iterations
    f32 baumgarte = 0.2f;           // position-correction stiffness (0..1)
    f32 penetrationSlop = 0.005f;   // allowed overlap before correction (m)
    bool enableSleeping = true;     // let settled bodies sleep
};

// Process-wide physics settings. Mutable; read at each play start.
PhysicsSettings& PhysicsSettingsGlobal();

// Registers the physics scene system into `registry`. The returned token owns
// the registration (destroying it unregisters). Called once via
// EnsureCrxshPhysics().
RegistrationToken RegisterCrxshPhysics(SceneSystemRegistry& registry = SceneSystems());

// Registers the physics scene system exactly once into the global registry.
// Call during engine/editor startup before entering play. Idempotent.
void EnsureCrxshPhysics();

}  // namespace Luma

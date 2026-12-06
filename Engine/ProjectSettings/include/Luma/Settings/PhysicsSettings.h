#pragma once

#include <string_view>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project physics settings (Config/Physics.json, section "Project.Physics").
// These mirror the CRXSH runtime's Luma::PhysicsSettings 1:1 (gravity + solver +
// sleeping) so the editor can copy them straight into PhysicsSettingsGlobal() at
// play start once the CRXSH module is present. The fixed time step and substeps
// are NOT here: they belong to Luma::SimulationSettings (Scene), which the
// SceneRunner already consumes and the Project > Simulation page edits.

namespace Luma::Settings {

inline constexpr std::string_view kPhysicsConfigFile = "Physics.json";
inline constexpr std::string_view kPhysicsPageId = "Project.Physics";

struct PhysicsSettings {
    // World gravity in m/s^2 (default: Earth, -Y up).
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    // Constraint solver velocity iterations (higher = stiffer, costlier).
    i32 velocityIterations = 10;
    // Baumgarte position-correction factor [0,1] (how hard penetration is pushed out).
    f32 baumgarte = 0.2f;
    // Allowed penetration before correction kicks in (metres).
    f32 penetrationSlop = 0.005f;
    // Let bodies that stay still be put to sleep (skipped by the solver).
    bool enableSleeping = true;
};

void Sanitize(PhysicsSettings& s);
SerialValue SavePhysics(const PhysicsSettings& s);
PhysicsSettings LoadPhysics(const SerialValue& section);  // Null/missing -> defaults

}  // namespace Luma::Settings

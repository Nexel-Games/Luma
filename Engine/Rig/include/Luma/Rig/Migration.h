// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Luma/Rig/BoneMapping.h"

// Migrate-on-import: rebuild any imported skeleton onto the Luma rig. Given a
// source skeleton (Mixamo, Blender, ...), auto-map its bones onto a rig template,
// validate, and generate the Luma control rig. The result persists beside the
// skeleton asset as a `.lrig` sidecar so every character arrives rigged and the
// mapping is consistent across re-imports and clip imports.

namespace Luma::Rig {

// The migration result for one skeleton: the mapping, its validation and the
// generated control rig, plus required-slot coverage so callers can tell a
// character skeleton (maps most required slots) from a prop.
struct RigMigration {
    RigTemplate templateType = RigTemplate::Humanoid;
    std::vector<BoneMappingSlot> slots;   // template slots with their assignments
    BoneMappingValidation validation;     // issues against `slots`
    RigBuild rig;                         // the generated control rig (empty if invalid)
    int requiredSlots = 0;
    int requiredMapped = 0;

    // A skeleton that fills most required slots is a character of this template.
    f32 RequiredCoverage() const {
        return requiredSlots > 0 ? static_cast<f32>(requiredMapped) / static_cast<f32>(requiredSlots)
                                 : 0.0f;
    }
};

// Auto-maps, validates and builds the control rig for `joints` against `type`.
// Deterministic; does not touch disk.
RigMigration MigrateSkeleton(std::span<const RigJointInput> joints,
                             RigTemplate type = RigTemplate::Humanoid);

// Writes `migration` as a `.lrig` JSON document at `path` (pretty-printed).
// Returns false on an I/O error.
bool WriteRigDocument(const std::filesystem::path& path, const RigMigration& migration);

// Reads a `.lrig` document. The validation field is recomputed lazily by the
// caller if needed (not stored). Returns nullopt on a missing / malformed file.
std::optional<RigMigration> ReadRigDocument(const std::filesystem::path& path);

}  // namespace Luma::Rig

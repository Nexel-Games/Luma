// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include <span>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// Semantic bone mapping: which bone of an imported skeleton plays which role of
// a Luma rig template (pelvis, left upper arm, ...). This is the first step of
// rebuilding any imported character (Mixamo, Blender, ...) onto the Luma
// canonical rig. Backed by the vendored Luma Rig Builder auto-mapper and
// validator; this header speaks only plain engine types.

namespace Luma::Rig {

// One joint of the source skeleton, parent-before-child (parentIndex -1 = root).
struct RigJointInput {
    std::string name;
    int parentIndex = -1;
    Math::Mat4 localBind = Math::Mat4::Identity();  // bind pose relative to the parent
};

enum class RigTemplate { Humanoid, Quadruped, Bird, Mechanical };
inline constexpr RigTemplate kRigTemplates[] = {RigTemplate::Humanoid, RigTemplate::Quadruped,
                                                RigTemplate::Bird, RigTemplate::Mechanical};
const char* RigTemplateName(RigTemplate type);

// A semantic slot of a rig template and the source joint assigned to it.
struct BoneMappingSlot {
    std::string key;          // stable id ("left_upper_arm")
    std::string displayName;  // "Left Upper Arm"
    std::string category;     // "Left Arm"
    std::string parentKey;    // slot expected to be an ancestor ("" = none)
    bool required = false;
    int jointIndex = -1;      // index into the source joints, -1 = unassigned
};

struct BoneMappingIssue {
    enum class Severity { Info, Warning, Error };
    Severity severity = Severity::Info;
    std::string code;        // "LRB_MAP_MISSING_REQUIRED", ...
    std::string message;
    std::string resolution;  // suggested fix ("" = none)
};

struct BoneMappingValidation {
    bool valid = true;
    std::vector<BoneMappingIssue> issues;
};

// The template's slots, all unassigned, in template order.
std::vector<BoneMappingSlot> MakeTemplateSlots(RigTemplate type);

// Fills `slots` (from MakeTemplateSlots(type)) from the joints' names, known
// prefixes (mixamorig, Bip01, DEF-, ...), left/right hints and hierarchy.
// `overwrite` clears every assignment first; otherwise only unassigned slots
// are filled and assigned joints are not reused. Returns the slots newly mapped.
int AutoMapBones(std::span<const RigJointInput> joints, RigTemplate type,
                 std::vector<BoneMappingSlot>& slots, bool overwrite = true);

// Checks required slots, out-of-range assignments, joints mapped twice and
// slots that are not descendants of their parent slot's joint.
BoneMappingValidation ValidateBoneMapping(std::span<const RigJointInput> joints, RigTemplate type,
                                          std::span<const BoneMappingSlot> slots);

// --- Control rig -------------------------------------------------------------------
// The Luma rig: a semantic control rig generated from the skeleton + mapping.
// Controls are keyed by slot, so a pose authored against the controls of one
// character reproduces on any other character mapped to the same template -
// how animation carries across characters without forcing identical skeletons.

enum class RigControlShape { Circle, Box, Sphere, Diamond, Arrow, Locator };
const char* RigControlShapeName(RigControlShape shape);

struct RigControl {
    std::string name;             // "CTRL_left_hand"
    std::string slotKey;          // mapped slot ("" for pole vectors)
    std::string category;         // "Left Arm", "Pole Vectors", ...
    int drivenJoint = -1;         // source joint this control drives (-1 = none)
    int parent = -1;              // parent control (index into `controls`, -1 = none)
    RigControlShape shape = RigControlShape::Circle;
    Math::Vec3 color{0.96f, 0.55f, 0.14f};
    f32 size = 0.15f;                     // control radius in world units
    Math::Vec3 restPosition{};            // world-space bind position (viewport gizmos)
    Math::Vec3 restDirection{0, 1, 0};    // bone axis (to parent), for ring orientation
};

struct RigBuild {
    bool success = false;
    std::string name;                  // "Humanoid_ControlRig"
    std::vector<RigControl> controls;  // root first, then slots, then pole vectors
};

// Generates the control rig from the mapped skeleton. Fails (success = false,
// no controls) when the mapping is invalid (see ValidateBoneMapping), since a
// rig needs its required slots. Deterministic: the same inputs give the same rig.
RigBuild BuildControlRig(std::span<const RigJointInput> joints, RigTemplate type,
                         std::span<const BoneMappingSlot> slots);

}  // namespace Luma::Rig

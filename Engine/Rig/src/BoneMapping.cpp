// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include "Luma/Rig/BoneMapping.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "Luma/Rig/RigMath.h"
#include "LumaRig/BoneMapping/AutoBoneMapper.hpp"
#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"
#include "LumaRig/BoneMapping/BoneMappingValidator.hpp"
#include "LumaRig/Rig/RigGenerator.hpp"
#include "LumaRig/Rig/RigTypes.hpp"
#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

namespace Luma::Rig {
namespace {

namespace lbm = lrb::bonemapping;
namespace lsk = lrb::skeleton;

lbm::RigTemplateType ToLrb(RigTemplate type) {
    switch (type) {
        case RigTemplate::Humanoid: return lbm::RigTemplateType::Humanoid;
        case RigTemplate::Quadruped: return lbm::RigTemplateType::Quadruped;
        case RigTemplate::Bird: return lbm::RigTemplateType::Bird;
        case RigTemplate::Mechanical: return lbm::RigTemplateType::Mechanical;
    }
    return lbm::RigTemplateType::Humanoid;
}

// Column-major TRS matrix -> LRB transform (shear is dropped).
lrb::math::Transform ToTransform(const Math::Mat4& m) {
    const glm::mat4 g = ToGlm(m);
    lrb::math::Transform t;
    t.position = glm::vec3(g[3]);
    glm::vec3 axes[3] = {glm::vec3(g[0]), glm::vec3(g[1]), glm::vec3(g[2])};
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(axes[i]);
        t.scale[i] = len > 1e-8f ? len : 1.0f;
        axes[i] /= t.scale[i];
    }
    if (glm::dot(glm::cross(axes[0], axes[1]), axes[2]) < 0.0f) {  // mirrored basis
        t.scale.x = -t.scale.x;
        axes[0] = -axes[0];
    }
    t.rotation = glm::normalize(glm::quat_cast(glm::mat3(axes[0], axes[1], axes[2])));
    return t;
}

// The source joints as an LRB working skeleton; ids[i] is joint i's bone id.
struct Built {
    lsk::WorkingSkeleton skeleton;
    std::vector<lsk::BoneId> ids;
    std::unordered_map<lsk::BoneId, int> indexOf;
};

void Build(std::span<const RigJointInput> joints, Built& out) {
    out.ids.reserve(joints.size());
    for (const RigJointInput& j : joints) {
        const bool parentOk = j.parentIndex >= 0 && j.parentIndex < static_cast<int>(out.ids.size());
        const lsk::BoneId parent = parentOk ? out.ids[static_cast<size_t>(j.parentIndex)] : lsk::kInvalidBoneId;
        const lsk::BoneId id = out.skeleton.CreateBone(parent, j.name, ToTransform(j.localBind));
        out.indexOf[id] = static_cast<int>(out.ids.size());
        out.ids.push_back(id);
    }
}

// Template config carrying `slots`' assignments (by slot key).
lbm::BoneMappingConfig ToConfig(RigTemplate type, std::span<const BoneMappingSlot> slots,
                                const Built& built) {
    lbm::BoneMappingConfig config;
    config.InitializeTemplate(ToLrb(type));
    for (const BoneMappingSlot& s : slots) {
        if (s.jointIndex < 0) continue;
        // Out-of-range indices become a dangling id the validator reports.
        const lsk::BoneId id = s.jointIndex < static_cast<int>(built.ids.size())
                                   ? built.ids[static_cast<size_t>(s.jointIndex)]
                                   : ~lsk::BoneId{0};
        config.AssignBone(s.key, id);
    }
    return config;
}

RigControlShape ToShape(lrb::rig::ControlShape shape) {
    switch (shape) {
        case lrb::rig::ControlShape::Circle: return RigControlShape::Circle;
        case lrb::rig::ControlShape::Box: return RigControlShape::Box;
        case lrb::rig::ControlShape::Sphere: return RigControlShape::Sphere;
        case lrb::rig::ControlShape::Diamond: return RigControlShape::Diamond;
        case lrb::rig::ControlShape::Arrow: return RigControlShape::Arrow;
        case lrb::rig::ControlShape::Locator: return RigControlShape::Locator;
    }
    return RigControlShape::Circle;
}

}  // namespace

const char* RigTemplateName(RigTemplate type) { return lbm::ToString(ToLrb(type)); }

const char* RigControlShapeName(RigControlShape shape) {
    switch (shape) {
        case RigControlShape::Circle: return "Circle";
        case RigControlShape::Box: return "Box";
        case RigControlShape::Sphere: return "Sphere";
        case RigControlShape::Diamond: return "Diamond";
        case RigControlShape::Arrow: return "Arrow";
        case RigControlShape::Locator: return "Locator";
    }
    return "Circle";
}

std::vector<BoneMappingSlot> MakeTemplateSlots(RigTemplate type) {
    lbm::BoneMappingConfig config;
    config.InitializeTemplate(ToLrb(type));
    std::vector<BoneMappingSlot> slots;
    slots.reserve(config.GetSlots().size());
    for (const lbm::SemanticSlot& s : config.GetSlots()) {
        BoneMappingSlot slot;
        slot.key = s.key;
        slot.displayName = s.displayName;
        slot.category = s.category;
        slot.parentKey = s.parentSlotKey;
        slot.required = s.required;
        slots.push_back(std::move(slot));
    }
    return slots;
}

int AutoMapBones(std::span<const RigJointInput> joints, RigTemplate type,
                 std::vector<BoneMappingSlot>& slots, bool overwrite) {
    Built built;
    Build(joints, built);
    lbm::BoneMappingConfig config = ToConfig(type, slots, built);
    const std::size_t mapped = lbm::AutoBoneMapper::AutoMap(built.skeleton, config, overwrite, nullptr);
    for (BoneMappingSlot& slot : slots) {
        const lbm::SemanticSlot* s = config.FindSlot(slot.key);
        if (!s) continue;
        const auto it = built.indexOf.find(s->assignedBoneId);
        slot.jointIndex = it != built.indexOf.end() ? it->second : -1;
    }
    return static_cast<int>(mapped);
}

BoneMappingValidation ValidateBoneMapping(std::span<const RigJointInput> joints, RigTemplate type,
                                          std::span<const BoneMappingSlot> slots) {
    Built built;
    Build(joints, built);
    const lbm::BoneMappingConfig config = ToConfig(type, slots, built);
    const lbm::MappingValidationResult r = lbm::BoneMappingValidator::Validate(built.skeleton, config, nullptr);
    BoneMappingValidation out;
    out.valid = r.valid;
    out.issues.reserve(r.diagnostics.size());
    for (const auto& d : r.diagnostics) {
        BoneMappingIssue issue;
        using S = lrb::diagnostics::Severity;
        issue.severity = d.severity >= S::Error     ? BoneMappingIssue::Severity::Error
                         : d.severity == S::Warning ? BoneMappingIssue::Severity::Warning
                                                    : BoneMappingIssue::Severity::Info;
        issue.code = d.errorId;
        issue.message = d.description;
        issue.resolution = d.suggestedResolution;
        out.issues.push_back(std::move(issue));
    }
    return out;
}

RigBuild BuildControlRig(std::span<const RigJointInput> joints, RigTemplate type,
                         std::span<const BoneMappingSlot> slots) {
    Built built;
    Build(joints, built);
    const lbm::BoneMappingConfig config = ToConfig(type, slots, built);

    // Smaller controls than LRB's default: its sizing suits a standalone tool;
    // in-viewport they read best at roughly limb thickness, not torso width.
    lrb::rig::RigGenerationSettings settings;
    settings.globalControlScale = 0.22f;
    const lrb::rig::RigGenerationResult gen =
        lrb::rig::RigGenerator::Generate(built.skeleton, config, settings, nullptr);
    RigBuild out;
    out.success = gen.success;
    if (!gen.success) return out;

    out.name = gen.rig.GetName();
    const std::vector<lrb::rig::RigControl>& controls = gen.rig.GetControls();
    // Control id -> its index in `controls`, so parent ids become indices.
    std::unordered_map<lrb::rig::ControlId, int> indexOfControl;
    for (size_t i = 0; i < controls.size(); ++i) indexOfControl[controls[i].id] = static_cast<int>(i);

    out.controls.reserve(controls.size());
    for (const lrb::rig::RigControl& c : controls) {
        RigControl rc;
        rc.name = c.name;
        rc.slotKey = c.slotKey;
        rc.category = c.category;
        if (const auto it = built.indexOf.find(c.drivenBoneId); it != built.indexOf.end())
            rc.drivenJoint = it->second;
        if (c.parentId != lrb::rig::kInvalidControlId) {
            if (const auto it = indexOfControl.find(c.parentId); it != indexOfControl.end())
                rc.parent = it->second;
        }
        rc.shape = ToShape(c.shape);
        rc.color = ToLuma(c.color);
        rc.size = c.size;
        rc.restPosition = ToLuma(c.restTransform.position);
        out.controls.push_back(std::move(rc));
    }
    // Orient each control's ring along its bone: the direction to its parent
    // control. Rings then encircle the limb like FK controls (root stays up).
    for (RigControl& rc : out.controls) {
        if (rc.parent < 0 || rc.parent >= static_cast<int>(out.controls.size())) continue;
        const Math::Vec3 d = rc.restPosition - out.controls[static_cast<size_t>(rc.parent)].restPosition;
        const f32 len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (len > 1e-5f) rc.restDirection = {d.x / len, d.y / len, d.z / len};
    }
    return out;
}

}  // namespace Luma::Rig

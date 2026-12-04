// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Rig/RigGenerator.hpp"
#include "LumaRig/BoneMapping/BoneMappingValidator.hpp"

#include <algorithm>
#include <limits>
#include <unordered_map>

namespace lrb::rig
{
namespace
{

float ComputeSkeletonHeightScale(const skeleton::WorkingSkeleton& skeleton)
{
    if (skeleton.IsEmpty())
    {
        return 1.0f;
    }
    math::Vec3 bMin(std::numeric_limits<float>::max());
    math::Vec3 bMax(std::numeric_limits<float>::lowest());
    for (const auto& bone : skeleton.GetBones())
    {
        const math::Vec3 p(bone.globalBindMatrix[3]);
        bMin = glm::min(bMin, p);
        bMax = glm::max(bMax, p);
    }
    const float span = glm::length(bMax - bMin);
    return std::max(span * 0.12f, 0.12f);
}

math::Transform TransformFromMatrix(const math::Mat4& m)
{
    math::Transform t;
    t.position = math::Vec3(m[3]);
    math::Vec3 col0(m[0]);
    math::Vec3 col1(m[1]);
    math::Vec3 col2(m[2]);
    const float sx = glm::length(col0);
    const float sy = glm::length(col1);
    const float sz = glm::length(col2);
    t.scale = math::Vec3(1.0f); // Keep control rest scale unit so control size drives visual radius
    if (sx > 1e-5f && sy > 1e-5f && sz > 1e-5f)
    {
        math::Mat3 rotMat(col0 / sx, col1 / sy, col2 / sz);
        t.rotation = glm::normalize(glm::quat_cast(rotMat));
    }
    return t;
}

ControlShape ChooseShapeForSlot(const std::string& slotKey)
{
    if (slotKey == "root") return ControlShape::Arrow;
    if (slotKey == "head" || slotKey == "neck" || slotKey == "turret") return ControlShape::Sphere;
    if (slotKey.find("hand") != std::string::npos ||
        slotKey.find("foot") != std::string::npos ||
        slotKey.find("paw") != std::string::npos ||
        slotKey.find("chassis") != std::string::npos)
    {
        return ControlShape::Box;
    }
    return ControlShape::Circle;
}

math::Vec3 ChooseColorForSlot(const std::string& slotKey)
{
    if (slotKey.find("left") != std::string::npos)  return math::Vec3(0.22f, 0.68f, 0.98f); // Left = Cyan-Blue
    if (slotKey.find("right") != std::string::npos) return math::Vec3(0.96f, 0.34f, 0.24f); // Right = Red-Orange
    if (slotKey == "root")                          return math::Vec3(0.98f, 0.78f, 0.18f); // Root = Gold
    return math::Vec3(0.96f, 0.55f, 0.14f);                                                 // Center = Luma Orange
}

float ChooseSizeMultiplier(const std::string& slotKey)
{
    if (slotKey == "root") return 2.2f;
    if (slotKey == "pelvis" || slotKey == "chest" || slotKey == "chassis") return 1.5f;
    if (slotKey == "spine") return 1.3f;
    // Finger segments are tiny bones (~2-3cm): very small controls so a whole
    // hand of them doesn't become a tangle that swamps the hand.
    if (slotKey.find("thumb") != std::string::npos || slotKey.find("index") != std::string::npos ||
        slotKey.find("middle") != std::string::npos || slotKey.find("ring") != std::string::npos ||
        slotKey.find("pinky") != std::string::npos)
        return 0.05f;
    if (slotKey.find("twist") != std::string::npos) return 0.3f;  // deform helpers
    if (slotKey.find("hand") != std::string::npos || slotKey.find("foot") != std::string::npos) return 0.75f;
    if (slotKey.find("toe") != std::string::npos) return 0.45f;
    return 0.9f;
}

} // namespace

RigGenerationResult RigGenerator::Generate(
    const skeleton::WorkingSkeleton& skeleton,
    const bonemapping::BoneMappingConfig& mapping,
    const RigGenerationSettings& settings,
    diagnostics::Logger* logger)
{
    RigGenerationResult result;

    if (skeleton.IsEmpty())
    {
        if (logger)
        {
            logger->Error("Rig", "Cannot generate rig: WorkingSkeleton is empty.", "LRB_RIG_EMPTY_SKEL");
        }
        return result;
    }

    if (!skeleton.Validate(logger))
    {
        return result;
    }

    const auto mapValidation = bonemapping::BoneMappingValidator::Validate(skeleton, mapping, logger);
    if (!mapValidation.valid)
    {
        if (logger)
        {
            logger->Error(
                "Rig",
                "Cannot generate rig: BoneMapping validation failed.",
                "LRB_RIG_INVALID_MAPPING",
                "Resolve unassigned required bones in the Bone Mapping panel.");
        }
        return result;
    }

    const float baseSize = (settings.autoSizeFromSkeletonBounds ? ComputeSkeletonHeightScale(skeleton) : 0.25f)
                         * std::max(settings.globalControlScale, 0.05f);

    result.rig.SetTemplateType(mapping.GetTemplateType());
    result.rig.SetName(std::string(bonemapping::ToString(mapping.GetTemplateType())) + "_ControlRig");

    std::unordered_map<std::string, ControlId> slotToControlId;

    // 1. Root control
    ControlId rootControlId = kInvalidControlId;
    if (settings.generateRootControl)
    {
        RigControl rootCtrl;
        rootCtrl.name = "CTRL_Root";
        rootCtrl.slotKey = "root";
        rootCtrl.category = "Root";
        rootCtrl.shape = ControlShape::Arrow;
        rootCtrl.color = ChooseColorForSlot("root");
        rootCtrl.size = baseSize * 2.2f;

        if (const auto* rootSlot = mapping.FindSlot("root");
            rootSlot && rootSlot->assignedBoneId != skeleton::kInvalidBoneId)
        {
            if (const auto* bone = skeleton.FindBone(rootSlot->assignedBoneId))
            {
                rootCtrl.drivenBoneId = bone->id;
                rootCtrl.restTransform = TransformFromMatrix(bone->globalBindMatrix);
            }
        }
        rootControlId = result.rig.AddControl(std::move(rootCtrl));
        slotToControlId["root"] = rootControlId;
    }

    // 2. Controls for every mapped semantic slot
    for (const auto& slot : mapping.GetSlots())
    {
        if (slot.key == "root" && settings.generateRootControl)
        {
            continue;
        }
        if (slot.assignedBoneId == skeleton::kInvalidBoneId)
        {
            continue;
        }
        const auto* bone = skeleton.FindBone(slot.assignedBoneId);
        if (!bone)
        {
            continue;
        }

        RigControl ctrl;
        ctrl.name = "CTRL_" + slot.key;
        ctrl.slotKey = slot.key;
        ctrl.category = slot.category;
        ctrl.drivenBoneId = bone->id;
        ctrl.shape = ChooseShapeForSlot(slot.key);
        ctrl.color = ChooseColorForSlot(slot.key);
        ctrl.size = baseSize * ChooseSizeMultiplier(slot.key);
        ctrl.restTransform = TransformFromMatrix(bone->globalBindMatrix);

        if (!slot.parentSlotKey.empty())
        {
            if (auto it = slotToControlId.find(slot.parentSlotKey); it != slotToControlId.end())
            {
                ctrl.parentId = it->second;
            }
        }
        if (ctrl.parentId == kInvalidControlId)
        {
            ctrl.parentId = rootControlId;
        }

        const ControlId id = result.rig.AddControl(std::move(ctrl));
        slotToControlId[slot.key] = id;
    }

    // 3. Pole-vector controls for limb chains
    if (settings.generatePoleVectors)
    {
        auto tryAddPole = [&](const char* ctrlName, const char* midSlotKey, const math::Vec3& offsetDir, const math::Vec3& color) {
            const auto* midSlot = mapping.FindSlot(midSlotKey);
            if (!midSlot || midSlot->assignedBoneId == skeleton::kInvalidBoneId)
            {
                return;
            }
            const auto* midBone = skeleton.FindBone(midSlot->assignedBoneId);
            if (!midBone)
            {
                return;
            }
            RigControl pole;
            pole.parentId = rootControlId;
            pole.name = ctrlName;
            pole.category = "Pole Vectors";
            pole.shape = ControlShape::Diamond;
            pole.color = color;
            pole.size = baseSize * 0.55f;
            pole.restTransform.position = math::Vec3(midBone->globalBindMatrix[3]) + offsetDir * (baseSize * 2.5f);
            result.rig.AddControl(std::move(pole));
        };

        tryAddPole("CTRL_L_Arm_Pole", "left_lower_arm",  math::Vec3(0.0f, 0.0f, -1.0f), math::Vec3(0.22f, 0.85f, 0.98f));
        tryAddPole("CTRL_R_Arm_Pole", "right_lower_arm", math::Vec3(0.0f, 0.0f, -1.0f), math::Vec3(0.98f, 0.45f, 0.24f));
        tryAddPole("CTRL_L_Leg_Pole", "left_lower_leg",  math::Vec3(0.0f, 0.0f,  1.0f), math::Vec3(0.22f, 0.85f, 0.98f));
        tryAddPole("CTRL_R_Leg_Pole", "right_lower_leg", math::Vec3(0.0f, 0.0f,  1.0f), math::Vec3(0.98f, 0.45f, 0.24f));
    }

    if (logger)
    {
        logger->Info(
            "Rig",
            "Generated ControlRig '" + result.rig.GetName() + "' with " +
                std::to_string(result.rig.GetControlCount()) + " control(s).");
    }

    result.success = true;
    return result;
}

} // namespace lrb::rig

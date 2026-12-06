// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/BoneMapping/BoneMappingValidator.hpp"

#include <unordered_map>

namespace lrb::bonemapping
{
namespace
{

void PushDiag(
    MappingValidationResult& result,
    diagnostics::Logger* logger,
    diagnostics::Severity severity,
    std::string_view errorId,
    std::string description,
    std::string assetOrBoneId = {},
    std::string suggestedResolution = {})
{
    diagnostics::DiagnosticMessage msg;
    msg.severity = severity;
    msg.subsystem = "BoneMapping";
    msg.errorId = std::string(errorId);
    msg.description = std::move(description);
    msg.assetOrBoneId = std::move(assetOrBoneId);
    msg.suggestedResolution = std::move(suggestedResolution);
    if (logger)
    {
        logger->Log(msg);
    }
    result.diagnostics.push_back(std::move(msg));
}

} // namespace

MappingValidationResult BoneMappingValidator::Validate(
    const skeleton::WorkingSkeleton& skeleton,
    const BoneMappingConfig& config,
    diagnostics::Logger* logger)
{
    MappingValidationResult result;
    std::unordered_map<skeleton::BoneId, std::string> boneToSlot;

    for (const auto& slot : config.GetSlots())
    {
        if (slot.assignedBoneId == skeleton::kInvalidBoneId)
        {
            if (slot.required)
            {
                result.valid = false;
                PushDiag(
                    result, logger, diagnostics::Severity::Error,
                    "LRB_MAP_MISSING_REQUIRED",
                    "Required semantic slot '" + slot.displayName + "' is unassigned.",
                    slot.key,
                    "Assign a bone in the Bone Mapping panel or run Auto-Map.");
            }
            continue;
        }

        const auto* bone = skeleton.FindBone(slot.assignedBoneId);
        if (!bone)
        {
            result.valid = false;
            PushDiag(
                result, logger, diagnostics::Severity::Error,
                "LRB_MAP_INVALID_BONE_REF",
                "Slot '" + slot.displayName + "' references a deleted or missing bone ID.",
                slot.key,
                "Reassign or clear this slot.");
            continue;
        }

        if (auto it = boneToSlot.find(slot.assignedBoneId); it != boneToSlot.end())
        {
            result.valid = false;
            PushDiag(
                result, logger, diagnostics::Severity::Error,
                "LRB_MAP_DUPLICATE_BONE",
                "Bone '" + bone->name + "' is mapped to multiple slots ('" + it->second + "' and '" + slot.displayName + "').",
                bone->name,
                "Each bone should be assigned to at most one semantic slot.");
        }
        else
        {
            boneToSlot[slot.assignedBoneId] = slot.displayName;
        }

        // Hierarchy consistency warning
        if (!slot.parentSlotKey.empty())
        {
            if (const auto* parentSlot = config.FindSlot(slot.parentSlotKey);
                parentSlot && parentSlot->assignedBoneId != skeleton::kInvalidBoneId)
            {
                if (!skeleton.IsDescendantOf(slot.assignedBoneId, parentSlot->assignedBoneId))
                {
                    PushDiag(
                        result, logger, diagnostics::Severity::Warning,
                        "LRB_MAP_HIERARCHY_MISMATCH",
                        "Slot '" + slot.displayName + "' (" + bone->name + ") is not a descendant of '" + parentSlot->displayName + "'.",
                        bone->name);
                }
            }
        }
    }

    if (result.valid && logger)
    {
        logger->Info(
            "BoneMapping",
            "Bone mapping validation passed (" +
                std::to_string(config.GetMappedRequiredCount()) + "/" +
                std::to_string(config.GetRequiredCount()) + " required slots mapped).");
    }

    return result;
}

} // namespace lrb::bonemapping

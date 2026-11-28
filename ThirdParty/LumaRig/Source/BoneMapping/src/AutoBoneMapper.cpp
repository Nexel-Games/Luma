// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/BoneMapping/AutoBoneMapper.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace lrb::bonemapping
{
namespace
{

enum class SideHint
{
    None,
    Left,
    Right
};

std::string ToLowerCompact(std::string_view input)
{
    std::string out;
    out.reserve(input.size());
    for (char ch : input)
    {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u))
        {
            out.push_back(static_cast<char>(std::tolower(u)));
        }
    }
    return out;
}

std::string StripKnownPrefixes(std::string compact)
{
    static constexpr const char* kPrefixes[] = {
        "mixamorig", "bip01", "bip001", "valvebiped", "def", "org", "jnt", "skl"
    };
    for (const char* prefix : kPrefixes)
    {
        const std::string_view p(prefix);
        if (compact.rfind(p, 0) == 0 && compact.size() > p.size() + 1)
        {
            compact.erase(0, p.size());
            break;
        }
    }
    return compact;
}

SideHint DetectSideHint(std::string_view rawName, const math::Vec3& worldPos)
{
    std::string lower;
    lower.reserve(rawName.size());
    for (char ch : rawName)
    {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }

    if (lower.find("left") != std::string::npos ||
        lower.ends_with("_l") || lower.ends_with(".l") || lower.ends_with("-l") ||
        lower.find("_l_") != std::string::npos || lower.starts_with("l_"))
    {
        return SideHint::Left;
    }
    if (lower.find("right") != std::string::npos ||
        lower.ends_with("_r") || lower.ends_with(".r") || lower.ends_with("-r") ||
        lower.find("_r_") != std::string::npos || lower.starts_with("r_"))
    {
        return SideHint::Right;
    }

    if (worldPos.x > 0.02f) return SideHint::Left;
    if (worldPos.x < -0.02f) return SideHint::Right;
    return SideHint::None;
}

struct SlotPattern
{
    SideHint side = SideHint::None;
    std::vector<const char*> tokens;
};

SlotPattern GetPatternsForSlot(const std::string& slotKey)
{
    static const std::unordered_map<std::string, SlotPattern> kPatterns = {
        {"root",             {SideHint::None,  {"rootnode", "root", "armature"}}},
        {"pelvis",           {SideHint::None,  {"hips", "pelvis", "hip"}}},
        {"spine",            {SideHint::None,  {"spine", "spine01", "spine1"}}},
        {"chest",            {SideHint::None,  {"spine2", "spine02", "chest", "upperchest"}}},
        {"neck",             {SideHint::None,  {"neck", "neck01", "neck1"}}},
        {"head",             {SideHint::None,  {"head"}}},
        {"left_clavicle",    {SideHint::Left,  {"clavicle", "shoulder", "collar"}}},
        {"left_upper_arm",   {SideHint::Left,  {"upperarm", "arm", "shoulder"}}},
        {"left_lower_arm",   {SideHint::Left,  {"forearm", "lowerarm", "elbow"}}},
        {"left_hand",        {SideHint::Left,  {"hand", "wrist"}}},
        {"right_clavicle",   {SideHint::Right, {"clavicle", "shoulder", "collar"}}},
        {"right_upper_arm",  {SideHint::Right, {"upperarm", "arm", "shoulder"}}},
        {"right_lower_arm",  {SideHint::Right, {"forearm", "lowerarm", "elbow"}}},
        {"right_hand",       {SideHint::Right, {"hand", "wrist"}}},
        {"left_upper_leg",   {SideHint::Left,  {"upleg", "upperleg", "thigh"}}},
        {"left_lower_leg",   {SideHint::Left,  {"leg", "lowerleg", "calf", "shin", "knee"}}},
        {"left_foot",        {SideHint::Left,  {"foot", "ankle"}}},
        {"left_toe",         {SideHint::Left,  {"toebase", "toe", "ball"}}},
        {"right_upper_leg",  {SideHint::Right, {"upleg", "upperleg", "thigh"}}},
        {"right_lower_leg",  {SideHint::Right, {"leg", "lowerleg", "calf", "shin", "knee"}}},
        {"right_foot",       {SideHint::Right, {"foot", "ankle"}}},
        {"right_toe",        {SideHint::Right, {"toebase", "toe", "ball"}}},
        {"tail_base",        {SideHint::None,  {"tail1", "tail01", "tail"}}},
        {"tail_tip",         {SideHint::None,  {"tailtip", "tail2", "tail02"}}},
        {"chassis",          {SideHint::None,  {"chassis", "body", "torso"}}},
        {"turret",           {SideHint::None,  {"turret", "head"}}},
        {"barrel",           {SideHint::None,  {"barrel", "gun", "cannon"}}},
    };

    if (auto it = kPatterns.find(slotKey); it != kPatterns.end())
    {
        return it->second;
    }

    // Generic fallback based on slotKey itself
    SideHint hint = SideHint::None;
    if (slotKey.find("left") != std::string::npos) hint = SideHint::Left;
    else if (slotKey.find("right") != std::string::npos) hint = SideHint::Right;
    return SlotPattern{hint, {}};
}

} // namespace

std::size_t AutoBoneMapper::AutoMap(
    const skeleton::WorkingSkeleton& skeleton,
    BoneMappingConfig& config,
    bool overwriteExisting,
    diagnostics::Logger* logger)
{
    if (skeleton.IsEmpty())
    {
        return 0;
    }

    std::unordered_set<skeleton::BoneId> usedBones;
    if (!overwriteExisting)
    {
        for (const auto& slot : config.GetSlots())
        {
            if (slot.assignedBoneId != skeleton::kInvalidBoneId)
            {
                usedBones.insert(slot.assignedBoneId);
            }
        }
    }
    else
    {
        config.ClearAllAssignments();
    }

    std::size_t mappedCount = 0;

    for (auto& slot : config.GetSlotsMutable())
    {
        if (!overwriteExisting && slot.assignedBoneId != skeleton::kInvalidBoneId)
        {
            continue;
        }

        const SlotPattern pattern = GetPatternsForSlot(slot.key);
        const std::string compactSlotKey = ToLowerCompact(slot.key);

        skeleton::BoneId bestBoneId = skeleton::kInvalidBoneId;
        int bestScore = 0;

        for (const auto& bone : skeleton.GetBones())
        {
            if (usedBones.contains(bone.id))
            {
                continue;
            }

            const std::string cleanName = StripKnownPrefixes(ToLowerCompact(bone.name));
            const SideHint boneSide = DetectSideHint(bone.name, math::Vec3(bone.globalPoseMatrix[3]));

            if (pattern.side != SideHint::None && boneSide != SideHint::None && boneSide != pattern.side)
            {
                continue; // Strict side mismatch
            }

            int score = 0;
            if (cleanName == compactSlotKey)
            {
                score += 100;
            }
            for (std::size_t pIdx = 0; pIdx < pattern.tokens.size(); ++pIdx)
            {
                const std::string_view tok(pattern.tokens[pIdx]);
                if (cleanName == tok ||
                    cleanName == ("left" + std::string(tok)) ||
                    cleanName == ("right" + std::string(tok)) ||
                    cleanName == (std::string(tok) + "l") ||
                    cleanName == (std::string(tok) + "r"))
                {
                    score += 80 - static_cast<int>(pIdx * 5);
                    break;
                }
                if (cleanName.find(tok) != std::string::npos)
                {
                    score += 45 - static_cast<int>(pIdx * 4);
                    break;
                }
            }

            if (score <= 0)
            {
                continue;
            }

            if (pattern.side != SideHint::None && boneSide == pattern.side)
            {
                score += 20;
            }

            // Hierarchy bonus if parent slot is already mapped and this bone is its descendant
            if (!slot.parentSlotKey.empty())
            {
                if (const auto* parentSlot = config.FindSlot(slot.parentSlotKey);
                    parentSlot && parentSlot->assignedBoneId != skeleton::kInvalidBoneId)
                {
                    if (skeleton.IsDescendantOf(bone.id, parentSlot->assignedBoneId))
                    {
                        score += 25;
                    }
                }
            }

            if (score > bestScore)
            {
                bestScore = score;
                bestBoneId = bone.id;
            }
        }

        if (bestBoneId != skeleton::kInvalidBoneId)
        {
            slot.assignedBoneId = bestBoneId;
            usedBones.insert(bestBoneId);
            ++mappedCount;
        }
    }

    if (logger)
    {
        logger->Info(
            "BoneMapping",
            "Auto-mapped " + std::to_string(mappedCount) + " semantic slot(s) using '" +
                ToString(config.GetTemplateType()) + "' template.");
    }

    return mappedCount;
}

} // namespace lrb::bonemapping

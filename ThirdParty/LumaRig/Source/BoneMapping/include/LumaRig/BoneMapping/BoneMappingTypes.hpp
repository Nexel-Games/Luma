// Copyright (c) 2026 Brickstar Games. All rights reserved.
#pragma once

#include "LumaRig/Skeleton/WorkingSkeleton.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace lrb::bonemapping
{

enum class RigTemplateType
{
    Humanoid = 0,
    Quadruped,
    Bird,
    Mechanical,
    Custom
};

[[nodiscard]] const char* ToString(RigTemplateType type) noexcept;

struct SemanticSlot
{
    std::string key;
    std::string displayName;
    std::string category;
    bool required = false;
    std::string parentSlotKey;
    skeleton::BoneId assignedBoneId = skeleton::kInvalidBoneId;
};

/// Configurable semantic bone-mapping document supporting humanoid, creature, mechanical, and custom skeletons.
class BoneMappingConfig
{
public:
    BoneMappingConfig() { InitializeTemplate(RigTemplateType::Humanoid); }

    void InitializeTemplate(RigTemplateType type);

    [[nodiscard]] RigTemplateType GetTemplateType() const noexcept { return m_templateType; }
    [[nodiscard]] const std::vector<SemanticSlot>& GetSlots() const noexcept { return m_slots; }
    [[nodiscard]] std::vector<SemanticSlot>& GetSlotsMutable() noexcept { return m_slots; }

    [[nodiscard]] const SemanticSlot* FindSlot(const std::string& key) const noexcept;
    [[nodiscard]] SemanticSlot* FindSlotMutable(const std::string& key) noexcept;

    bool AssignBone(const std::string& slotKey, skeleton::BoneId boneId);
    bool ClearAssignment(const std::string& slotKey);
    void ClearAllAssignments();

    bool AddCustomSlot(
        const std::string& key,
        const std::string& displayName,
        const std::string& category = "Custom",
        bool required = false,
        const std::string& parentSlotKey = {});
    bool RemoveCustomSlot(const std::string& key);

    [[nodiscard]] std::size_t GetMappedCount() const noexcept;
    [[nodiscard]] std::size_t GetRequiredCount() const noexcept;
    [[nodiscard]] std::size_t GetMappedRequiredCount() const noexcept;

private:
    RigTemplateType m_templateType = RigTemplateType::Humanoid;
    std::vector<SemanticSlot> m_slots;
};

} // namespace lrb::bonemapping

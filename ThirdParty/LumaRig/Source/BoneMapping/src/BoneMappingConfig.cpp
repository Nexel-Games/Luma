// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/BoneMapping/BoneMappingTypes.hpp"

#include <algorithm>

namespace lrb::bonemapping
{

const char* ToString(RigTemplateType type) noexcept
{
    switch (type)
    {
    case RigTemplateType::Humanoid:   return "Humanoid";
    case RigTemplateType::Quadruped:  return "Quadruped";
    case RigTemplateType::Bird:       return "Bird";
    case RigTemplateType::Mechanical: return "Mechanical";
    case RigTemplateType::Custom:     return "Custom";
    }
    return "Unknown";
}

void BoneMappingConfig::InitializeTemplate(RigTemplateType type)
{
    m_templateType = type;
    m_slots.clear();

    auto add = [&](const char* key, const char* display, const char* cat, bool req, const char* parent = "") {
        m_slots.push_back(SemanticSlot{key, display, cat, req, parent, skeleton::kInvalidBoneId});
    };

    // The five fingers of one hand: three segments each (proximal, middle,
    // distal), parented down the chain, the proximal segment parented to the
    // hand. All optional: characters without finger bones stay valid, and when
    // both the clip's and the character's hands have them, fingers retarget
    // like any other bone. `side` is "left"/"right", `cat` the display group.
    auto addFingers = [&](const std::string& side, const char* cat) {
        const std::string hand = side + "_hand";
        struct Digit { const char* key; const char* display; };
        const Digit digits[] = {{"thumb", "Thumb"}, {"index", "Index"}, {"middle", "Middle"},
                                {"ring", "Ring"}, {"pinky", "Pinky"}};
        for (const Digit& d : digits)
        {
            std::string prev = hand;
            for (int seg = 1; seg <= 3; ++seg)
            {
                const std::string key = side + "_" + d.key + "_" + std::to_string(seg);
                const std::string display = std::string(d.display) + " " + std::to_string(seg);
                m_slots.push_back(SemanticSlot{key, display, cat, false, prev, skeleton::kInvalidBoneId});
                prev = key;
            }
        }
    };

    switch (type)
    {
    case RigTemplateType::Humanoid:
        add("root",            "Root",              "Core",      false, "");
        add("pelvis",          "Pelvis / Hips",     "Core",      true,  "");
        add("spine",           "Spine",             "Torso",     true,  "pelvis");
        add("chest",           "Chest / Spine2",    "Torso",     false, "spine");
        add("neck",            "Neck",              "Head",      false, "chest");
        add("head",            "Head",              "Head",      true,  "neck");
        add("left_clavicle",   "Left Clavicle",     "Left Arm",  false, "chest");
        add("left_upper_arm",  "Left Upper Arm",    "Left Arm",  true,  "left_clavicle");
        add("left_upper_arm_twist", "Left Upper Arm Twist", "Left Arm", false, "left_upper_arm");
        add("left_lower_arm",  "Left Lower Arm",    "Left Arm",  true,  "left_upper_arm");
        add("left_lower_arm_twist", "Left Forearm Twist", "Left Arm", false, "left_lower_arm");
        add("left_hand",       "Left Hand",         "Left Arm",  true,  "left_lower_arm");
        add("right_clavicle",  "Right Clavicle",    "Right Arm", false, "chest");
        add("right_upper_arm", "Right Upper Arm",   "Right Arm", true,  "right_clavicle");
        add("right_upper_arm_twist", "Right Upper Arm Twist", "Right Arm", false, "right_upper_arm");
        add("right_lower_arm", "Right Lower Arm",   "Right Arm", true,  "right_upper_arm");
        add("right_lower_arm_twist", "Right Forearm Twist", "Right Arm", false, "right_lower_arm");
        add("right_hand",      "Right Hand",        "Right Arm", true,  "right_lower_arm");
        addFingers("left",  "Left Hand");
        addFingers("right", "Right Hand");
        add("left_upper_leg",  "Left Upper Leg",    "Left Leg",  true,  "pelvis");
        add("left_upper_leg_twist", "Left Thigh Twist", "Left Leg", false, "left_upper_leg");
        add("left_lower_leg",  "Left Lower Leg",    "Left Leg",  true,  "left_upper_leg");
        add("left_lower_leg_twist", "Left Calf Twist", "Left Leg", false, "left_lower_leg");
        add("left_foot",       "Left Foot",         "Left Leg",  true,  "left_lower_leg");
        add("left_toe",        "Left Toe",          "Left Leg",  false, "left_foot");
        add("right_upper_leg", "Right Upper Leg",   "Right Leg", true,  "pelvis");
        add("right_upper_leg_twist", "Right Thigh Twist", "Right Leg", false, "right_upper_leg");
        add("right_lower_leg", "Right Lower Leg",   "Right Leg", true,  "right_upper_leg");
        add("right_lower_leg_twist", "Right Calf Twist", "Right Leg", false, "right_lower_leg");
        add("right_foot",      "Right Foot",        "Right Leg", true,  "right_lower_leg");
        add("right_toe",       "Right Toe",         "Right Leg", false, "right_foot");
        break;

    case RigTemplateType::Quadruped:
        add("root",             "Root",              "Core",       false, "");
        add("pelvis",           "Pelvis / Hips",     "Core",       true,  "");
        add("spine",            "Spine",             "Torso",      true,  "pelvis");
        add("chest",            "Chest",             "Torso",      true,  "spine");
        add("neck",             "Neck",              "Head",       false, "chest");
        add("head",             "Head",              "Head",       true,  "neck");
        add("tail_base",        "Tail Base",         "Tail",       false, "pelvis");
        add("tail_tip",         "Tail Tip",          "Tail",       false, "tail_base");
        add("front_left_upper", "Front Left Upper",  "Front Left", true,  "chest");
        add("front_left_lower", "Front Left Lower",  "Front Left", true,  "front_left_upper");
        add("front_left_paw",   "Front Left Paw",    "Front Left", true,  "front_left_lower");
        add("front_right_upper","Front Right Upper", "Front Right",true,  "chest");
        add("front_right_lower","Front Right Lower", "Front Right",true,  "front_right_upper");
        add("front_right_paw",  "Front Right Paw",   "Front Right",true,  "front_right_lower");
        add("hind_left_upper",  "Hind Left Upper",   "Hind Left",  true,  "pelvis");
        add("hind_left_lower",  "Hind Left Lower",   "Hind Left",  true,  "hind_left_upper");
        add("hind_left_paw",    "Hind Left Paw",     "Hind Left",  true,  "hind_left_lower");
        add("hind_right_upper", "Hind Right Upper",  "Hind Right", true,  "pelvis");
        add("hind_right_lower", "Hind Right Lower",  "Hind Right", true,  "hind_right_upper");
        add("hind_right_paw",   "Hind Right Paw",    "Hind Right", true,  "hind_right_lower");
        break;

    case RigTemplateType::Bird:
        add("root",             "Root",             "Core",       false, "");
        add("pelvis",           "Pelvis",           "Core",       true,  "");
        add("spine",            "Spine",            "Torso",      true,  "pelvis");
        add("neck",             "Neck",             "Head",       false, "spine");
        add("head",             "Head",             "Head",       true,  "neck");
        add("left_wing_upper",  "Left Wing Upper",  "Left Wing",  true,  "spine");
        add("left_wing_mid",    "Left Wing Mid",    "Left Wing",  true,  "left_wing_upper");
        add("left_wing_tip",    "Left Wing Tip",    "Left Wing",  false, "left_wing_mid");
        add("right_wing_upper", "Right Wing Upper", "Right Wing", true,  "spine");
        add("right_wing_mid",   "Right Wing Mid",   "Right Wing", true,  "right_wing_upper");
        add("right_wing_tip",   "Right Wing Tip",   "Right Wing", false, "right_wing_mid");
        add("left_upper_leg",   "Left Thigh",       "Left Leg",   true,  "pelvis");
        add("left_lower_leg",   "Left Shin",        "Left Leg",   true,  "left_upper_leg");
        add("left_foot",        "Left Foot",        "Left Leg",   true,  "left_lower_leg");
        add("right_upper_leg",  "Right Thigh",      "Right Leg",  true,  "pelvis");
        add("right_lower_leg",  "Right Shin",       "Right Leg",  true,  "right_upper_leg");
        add("right_foot",       "Right Foot",       "Right Leg",  true,  "right_lower_leg");
        add("tail",             "Tail",             "Tail",       false, "pelvis");
        break;

    case RigTemplateType::Mechanical:
        add("root",         "Root / Base", "Core",   true,  "");
        add("chassis",      "Chassis",     "Core",   true,  "root");
        add("turret",       "Turret",      "Upper",  false, "chassis");
        add("barrel",       "Barrel",      "Upper",  false, "turret");
        add("left_arm",     "Left Arm",    "Arms",   false, "chassis");
        add("left_forearm", "Left Forearm","Arms",   false, "left_arm");
        add("right_arm",    "Right Arm",   "Arms",   false, "chassis");
        add("right_forearm","Right Forearm","Arms",  false, "right_arm");
        add("left_leg",     "Left Leg",    "Legs",   false, "chassis");
        add("right_leg",    "Right Leg",   "Legs",   false, "chassis");
        break;

    case RigTemplateType::Custom:
        add("root", "Root", "Core", true, "");
        break;
    }
}

const SemanticSlot* BoneMappingConfig::FindSlot(const std::string& key) const noexcept
{
    for (const auto& s : m_slots)
    {
        if (s.key == key) return &s;
    }
    return nullptr;
}

SemanticSlot* BoneMappingConfig::FindSlotMutable(const std::string& key) noexcept
{
    for (auto& s : m_slots)
    {
        if (s.key == key) return &s;
    }
    return nullptr;
}

bool BoneMappingConfig::AssignBone(const std::string& slotKey, skeleton::BoneId boneId)
{
    SemanticSlot* slot = FindSlotMutable(slotKey);
    if (!slot) return false;
    slot->assignedBoneId = boneId;
    return true;
}

bool BoneMappingConfig::ClearAssignment(const std::string& slotKey)
{
    return AssignBone(slotKey, skeleton::kInvalidBoneId);
}

void BoneMappingConfig::ClearAllAssignments()
{
    for (auto& s : m_slots)
    {
        s.assignedBoneId = skeleton::kInvalidBoneId;
    }
}

bool BoneMappingConfig::AddCustomSlot(
    const std::string& key,
    const std::string& displayName,
    const std::string& category,
    bool required,
    const std::string& parentSlotKey)
{
    if (key.empty() || FindSlot(key) != nullptr)
    {
        return false;
    }
    m_slots.push_back(SemanticSlot{
        key,
        displayName.empty() ? key : displayName,
        category.empty() ? "Custom" : category,
        required,
        parentSlotKey,
        skeleton::kInvalidBoneId
    });
    return true;
}

bool BoneMappingConfig::RemoveCustomSlot(const std::string& key)
{
    const auto before = m_slots.size();
    std::erase_if(m_slots, [&key](const SemanticSlot& s) { return s.key == key; });
    return m_slots.size() < before;
}

std::size_t BoneMappingConfig::GetMappedCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const SemanticSlot& s) {
        return s.assignedBoneId != skeleton::kInvalidBoneId;
    }));
}

std::size_t BoneMappingConfig::GetRequiredCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const SemanticSlot& s) {
        return s.required;
    }));
}

std::size_t BoneMappingConfig::GetMappedRequiredCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(m_slots.begin(), m_slots.end(), [](const SemanticSlot& s) {
        return s.required && s.assignedBoneId != skeleton::kInvalidBoneId;
    }));
}

} // namespace lrb::bonemapping

// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Luma/Math/Math.h"
#include "Luma/Rig/BoneMapping.h"

using namespace Luma;
using namespace Luma::Rig;

namespace {

RigJointInput J(const char* name, int parent, f32 x, f32 y, f32 z) {
    RigJointInput j;
    j.name = name;
    j.parentIndex = parent;
    j.localBind = Math::Translate({x, y, z});
    return j;
}

// A Mixamo character as imported: a RootNode above "mixamorig:"-prefixed
// bones, left side on +X.
std::vector<RigJointInput> MixamoCharacter() {
    return {
        J("RootNode", -1, 0, 0, 0),                     // 0
        J("mixamorig:Hips", 0, 0, 1.0f, 0),             // 1
        J("mixamorig:Spine", 1, 0, 0.1f, 0),            // 2
        J("mixamorig:Spine1", 2, 0, 0.1f, 0),           // 3
        J("mixamorig:Spine2", 3, 0, 0.1f, 0),           // 4
        J("mixamorig:Neck", 4, 0, 0.15f, 0),            // 5
        J("mixamorig:Head", 5, 0, 0.1f, 0),             // 6
        J("mixamorig:LeftShoulder", 4, 0.05f, 0.1f, 0), // 7
        J("mixamorig:LeftArm", 7, 0.1f, 0, 0),          // 8
        J("mixamorig:LeftForeArm", 8, 0.25f, 0, 0),     // 9
        J("mixamorig:LeftHand", 9, 0.25f, 0, 0),        // 10
        J("mixamorig:RightShoulder", 4, -0.05f, 0.1f, 0),
        J("mixamorig:RightArm", 11, -0.1f, 0, 0),       // 12
        J("mixamorig:RightForeArm", 12, -0.25f, 0, 0),  // 13
        J("mixamorig:RightHand", 13, -0.25f, 0, 0),     // 14
        J("mixamorig:LeftUpLeg", 1, 0.1f, -0.05f, 0),   // 15
        J("mixamorig:LeftLeg", 15, 0, -0.45f, 0),       // 16
        J("mixamorig:LeftFoot", 16, 0, -0.45f, 0),      // 17
        J("mixamorig:LeftToeBase", 17, 0, -0.05f, 0.1f),// 18
        J("mixamorig:RightUpLeg", 1, -0.1f, -0.05f, 0), // 19
        J("mixamorig:RightLeg", 19, 0, -0.45f, 0),      // 20
        J("mixamorig:RightFoot", 20, 0, -0.45f, 0),     // 21
        J("mixamorig:RightToeBase", 21, 0, -0.05f, 0.1f),
    };
}

int Mapped(const std::vector<BoneMappingSlot>& slots, const std::string& key) {
    for (const BoneMappingSlot& s : slots)
        if (s.key == key) return s.jointIndex;
    return -2;  // no such slot
}

}  // namespace

TEST_CASE("Rig templates expose their semantic slots unassigned", "[rig][bonemapping]") {
    const std::vector<BoneMappingSlot> slots = MakeTemplateSlots(RigTemplate::Humanoid);
    REQUIRE(slots.size() == 22);
    REQUIRE(std::all_of(slots.begin(), slots.end(), [](const BoneMappingSlot& s) { return s.jointIndex == -1; }));
    REQUIRE(Mapped(slots, "pelvis") == -1);
    for (RigTemplate t : kRigTemplates) REQUIRE_FALSE(MakeTemplateSlots(t).empty());
    REQUIRE(std::string(RigTemplateName(RigTemplate::Quadruped)) == "Quadruped");
}

TEST_CASE("Auto-map assigns a Mixamo character to the humanoid template", "[rig][bonemapping]") {
    const std::vector<RigJointInput> joints = MixamoCharacter();
    std::vector<BoneMappingSlot> slots = MakeTemplateSlots(RigTemplate::Humanoid);
    const int mapped = AutoMapBones(joints, RigTemplate::Humanoid, slots);
    REQUIRE(mapped == 22);
    CHECK(Mapped(slots, "root") == 0);
    CHECK(Mapped(slots, "pelvis") == 1);
    CHECK(Mapped(slots, "spine") == 2);
    CHECK(Mapped(slots, "chest") == 4);
    CHECK(Mapped(slots, "head") == 6);
    CHECK(Mapped(slots, "left_clavicle") == 7);
    CHECK(Mapped(slots, "left_upper_arm") == 8);
    CHECK(Mapped(slots, "left_lower_arm") == 9);
    CHECK(Mapped(slots, "left_hand") == 10);
    CHECK(Mapped(slots, "right_hand") == 14);
    CHECK(Mapped(slots, "left_upper_leg") == 15);
    CHECK(Mapped(slots, "left_lower_leg") == 16);
    CHECK(Mapped(slots, "right_foot") == 21);

    const BoneMappingValidation v = ValidateBoneMapping(joints, RigTemplate::Humanoid, slots);
    REQUIRE(v.valid);
    REQUIRE(std::none_of(v.issues.begin(), v.issues.end(), [](const BoneMappingIssue& i) {
        return i.severity == BoneMappingIssue::Severity::Error;
    }));
}

TEST_CASE("Auto-map without overwrite keeps manual assignments", "[rig][bonemapping]") {
    const std::vector<RigJointInput> joints = MixamoCharacter();
    std::vector<BoneMappingSlot> slots = MakeTemplateSlots(RigTemplate::Humanoid);
    for (BoneMappingSlot& s : slots)
        if (s.key == "head") s.jointIndex = 5;  // user picked the neck on purpose
    AutoMapBones(joints, RigTemplate::Humanoid, slots, /*overwrite=*/false);
    CHECK(Mapped(slots, "head") == 5);
    CHECK(Mapped(slots, "neck") != 5);  // an assigned joint is not reused
    CHECK(Mapped(slots, "pelvis") == 1);
}

TEST_CASE("Mapping validation reports missing, duplicate and out-of-range slots", "[rig][bonemapping]") {
    const std::vector<RigJointInput> joints = MixamoCharacter();
    std::vector<BoneMappingSlot> slots = MakeTemplateSlots(RigTemplate::Humanoid);

    BoneMappingValidation empty = ValidateBoneMapping(joints, RigTemplate::Humanoid, slots);
    REQUIRE_FALSE(empty.valid);
    REQUIRE(std::any_of(empty.issues.begin(), empty.issues.end(),
                        [](const BoneMappingIssue& i) { return i.code == "LRB_MAP_MISSING_REQUIRED"; }));

    AutoMapBones(joints, RigTemplate::Humanoid, slots);
    for (BoneMappingSlot& s : slots) {
        if (s.key == "right_hand") s.jointIndex = 10;  // same joint as left_hand
        if (s.key == "left_foot") s.jointIndex = 999;  // no such joint
    }
    const BoneMappingValidation v = ValidateBoneMapping(joints, RigTemplate::Humanoid, slots);
    REQUIRE_FALSE(v.valid);
    auto has = [&](const char* code) {
        return std::any_of(v.issues.begin(), v.issues.end(),
                           [code](const BoneMappingIssue& i) { return i.code == code; });
    };
    CHECK(has("LRB_MAP_DUPLICATE_BONE"));
    CHECK(has("LRB_MAP_INVALID_BONE_REF"));
}

TEST_CASE("Building the control rig from a mapped character", "[rig][rigbuild]") {
    const std::vector<RigJointInput> joints = MixamoCharacter();
    std::vector<BoneMappingSlot> slots = MakeTemplateSlots(RigTemplate::Humanoid);

    SECTION("an invalid (unmapped) mapping yields no rig") {
        const RigBuild rig = BuildControlRig(joints, RigTemplate::Humanoid, slots);
        REQUIRE_FALSE(rig.success);
        REQUIRE(rig.controls.empty());
    }

    AutoMapBones(joints, RigTemplate::Humanoid, slots);
    const RigBuild rig = BuildControlRig(joints, RigTemplate::Humanoid, slots);
    REQUIRE(rig.success);
    // One control per mapped slot plus four limb pole vectors.
    REQUIRE(rig.controls.size() == slots.size() + 4);
    REQUIRE(rig.name == "Humanoid_ControlRig");

    auto find = [&](const std::string& key) -> const RigControl* {
        for (const RigControl& c : rig.controls)
            if (c.slotKey == key) return &c;
        return nullptr;
    };
    const RigControl* root = find("root");
    const RigControl* hand = find("left_hand");
    REQUIRE(root != nullptr);
    REQUIRE(hand != nullptr);
    // The root drives RootNode and parents the rest.
    CHECK(root->drivenJoint == 0);
    CHECK(root->parent == -1);
    CHECK(hand->parent >= 0);
    // A control sits at its driven bone's world bind position.
    REQUIRE(hand->drivenJoint == 10);
    CHECK(hand->restPosition.x > 0.5f);  // left hand is out along +X in the T-pose

    SECTION("pole vectors are generated for the limbs") {
        int poles = 0;
        for (const RigControl& c : rig.controls)
            if (c.category == "Pole Vectors") ++poles;
        CHECK(poles == 4);
    }
}

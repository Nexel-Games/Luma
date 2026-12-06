// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Luma/Math/Math.h"
#include "Luma/Rig/Migration.h"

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

std::vector<RigJointInput> MixamoCharacter() {
    return {
        J("RootNode", -1, 0, 0, 0),
        J("mixamorig:Hips", 0, 0, 1.0f, 0),
        J("mixamorig:Spine", 1, 0, 0.1f, 0),
        J("mixamorig:Spine1", 2, 0, 0.1f, 0),
        J("mixamorig:Spine2", 3, 0, 0.1f, 0),
        J("mixamorig:Neck", 4, 0, 0.15f, 0),
        J("mixamorig:Head", 5, 0, 0.1f, 0),
        J("mixamorig:LeftShoulder", 4, 0.05f, 0.1f, 0),
        J("mixamorig:LeftArm", 7, 0.1f, 0, 0),
        J("mixamorig:LeftForeArm", 8, 0.25f, 0, 0),
        J("mixamorig:LeftHand", 9, 0.25f, 0, 0),
        J("mixamorig:RightShoulder", 4, -0.05f, 0.1f, 0),
        J("mixamorig:RightArm", 11, -0.1f, 0, 0),
        J("mixamorig:RightForeArm", 12, -0.25f, 0, 0),
        J("mixamorig:RightHand", 13, -0.25f, 0, 0),
        J("mixamorig:LeftUpLeg", 1, 0.1f, -0.05f, 0),
        J("mixamorig:LeftLeg", 15, 0, -0.45f, 0),
        J("mixamorig:LeftFoot", 16, 0, -0.45f, 0),
        J("mixamorig:RightUpLeg", 1, -0.1f, -0.05f, 0),
        J("mixamorig:RightLeg", 18, 0, -0.45f, 0),
        J("mixamorig:RightFoot", 19, 0, -0.45f, 0),
    };
}

int Mapped(const std::vector<BoneMappingSlot>& slots, const std::string& key) {
    for (const BoneMappingSlot& s : slots)
        if (s.key == key) return s.jointIndex;
    return -2;
}

}  // namespace

TEST_CASE("Migrating a character skeleton maps, validates and rigs it", "[rig][migration]") {
    const RigMigration m = MigrateSkeleton(MixamoCharacter());
    REQUIRE(m.templateType == RigTemplate::Humanoid);
    REQUIRE(m.requiredSlots == 15);
    REQUIRE(m.requiredMapped == 15);
    REQUIRE(m.RequiredCoverage() == 1.0f);
    REQUIRE(m.validation.valid);
    REQUIRE(m.rig.success);
    CHECK(m.rig.controls.size() > 15);
    CHECK(Mapped(m.slots, "pelvis") == 1);
}

TEST_CASE("A non-character skeleton is not rigged", "[rig][migration]") {
    const std::vector<RigJointInput> prop = {J("Base", -1, 0, 0, 0), J("Lid", 0, 0, 0.3f, 0)};
    const RigMigration m = MigrateSkeleton(prop);
    CHECK(m.RequiredCoverage() < 0.6f);
    CHECK_FALSE(m.rig.success);
}

TEST_CASE("A rig document round-trips through disk", "[rig][migration]") {
    const RigMigration original = MigrateSkeleton(MixamoCharacter());
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "luma_rig_roundtrip_test.lrig";
    std::error_code ec;
    std::filesystem::remove(path, ec);

    REQUIRE(WriteRigDocument(path, original));
    REQUIRE(std::filesystem::exists(path));

    const std::optional<RigMigration> loaded = ReadRigDocument(path);
    REQUIRE(loaded.has_value());
    CHECK(loaded->templateType == original.templateType);
    CHECK(loaded->requiredMapped == original.requiredMapped);
    CHECK(loaded->rig.success == original.rig.success);
    REQUIRE(loaded->rig.controls.size() == original.rig.controls.size());
    CHECK(loaded->rig.name == original.rig.name);
    // Slot assignments survive.
    CHECK(Mapped(loaded->slots, "left_hand") == Mapped(original.slots, "left_hand"));
    CHECK(Mapped(loaded->slots, "right_foot") == Mapped(original.slots, "right_foot"));
    // A control's details survive.
    const RigControl& a = original.rig.controls.front();
    const RigControl& b = loaded->rig.controls.front();
    CHECK(a.name == b.name);
    CHECK(a.slotKey == b.slotKey);
    CHECK(a.drivenJoint == b.drivenJoint);
    CHECK(a.shape == b.shape);
    CHECK(std::abs(a.restPosition.x - b.restPosition.x) < 1e-4f);
    CHECK(std::abs(a.size - b.size) < 1e-5f);

    CHECK_FALSE(ReadRigDocument(std::filesystem::temp_directory_path() / "luma_no_such.lrig").has_value());

    std::filesystem::remove(path, ec);
}

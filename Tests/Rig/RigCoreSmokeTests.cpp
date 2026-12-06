// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Luma/Rig/RigCore.h"

using namespace Luma::Rig;

namespace {
// A standard (Mixamo-style) humanoid hierarchy: (name, parent index; -1 = root).
std::vector<std::pair<std::string, int>> MixamoHumanoid() {
    return {
        {"Hips", -1},          // 0
        {"Spine", 0},          // 1
        {"Spine1", 1},         // 2
        {"Spine2", 2},         // 3
        {"Neck", 3},           // 4
        {"Head", 4},           // 5
        {"LeftShoulder", 3},   // 6
        {"LeftArm", 6},        // 7
        {"LeftForeArm", 7},    // 8
        {"LeftHand", 8},       // 9
        {"RightShoulder", 3},  // 10
        {"RightArm", 10},      // 11
        {"RightForeArm", 11},  // 12
        {"RightHand", 12},     // 13
        {"LeftUpLeg", 0},      // 14
        {"LeftLeg", 14},       // 15
        {"LeftFoot", 15},      // 16
        {"RightUpLeg", 0},     // 17
        {"RightLeg", 17},      // 18
        {"RightFoot", 18},     // 19
    };
}
}  // namespace

TEST_CASE("LRB cores run linked in-engine: humanoid auto-map", "[rig][rigcore]") {
    BoneMapResult r = AutoMapHumanoidSmoke(MixamoHumanoid());
    REQUIRE(r.ok);
    // A full humanoid skeleton should map a solid core set (hips, spine, head,
    // both arms, both legs). Floor is conservative — this is a linkage smoke
    // proof, not a measure of mapper quality (LRB has its own mapping tests).
    REQUIRE(r.mappedCount >= 6);
}

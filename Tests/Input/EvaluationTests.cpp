#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Conflicts/ConflictDetector.h"
#include "Luma/Input/ControlSchemes/ControlScheme.h"

using namespace Luma;
using namespace Luma::Input;

TEST_CASE("Control scheme satisfaction and selection", "[input][scheme]") {
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    REQUIRE(asset.schemes.size() == 2);

    ControlScheme* kbm = asset.FindScheme("Keyboard and Mouse");
    ControlScheme* pad = asset.FindScheme("Gamepad");
    REQUIRE(kbm);
    REQUIRE(pad);

    CHECK(kbm->IsSatisfiedBy({DeviceType::Keyboard, DeviceType::Mouse}));
    CHECK_FALSE(kbm->IsSatisfiedBy({DeviceType::Keyboard}));  // missing mouse
    CHECK(pad->IsSatisfiedBy({DeviceType::Gamepad}));

    // Selection prefers the satisfied scheme.
    const ControlScheme* sel =
        SelectControlScheme(asset.schemes, {DeviceType::Gamepad});
    REQUIRE(sel != nullptr);
    CHECK(sel->name == "Gamepad");

    CHECK(SelectControlScheme(asset.schemes, {DeviceType::Touchscreen}) == nullptr);
}

TEST_CASE("No conflict across separate maps", "[input][conflict]") {
    // Combined has Player (Jump=Space) and Vehicle (Handbrake=Space): different
    // maps, so not a conflict (spec §32).
    InputActionAsset asset = BuildTemplate(InputTemplate::Combined, "A");
    auto conflicts = DetectConflicts(asset);
    for (const auto& c : conflicts)
        CHECK(c.mapName != "");  // any reported conflict is within one map
    // Space is shared only across different maps -> no cross-map conflict.
    bool crossMap = false;
    for (const auto& c : conflicts)
        if (c.controlPath == "<Keyboard>/space") crossMap = true;
    CHECK_FALSE(crossMap);
}

TEST_CASE("Conflict detected within a map", "[input][conflict]") {
    InputActionAsset asset;
    const Guid mapId = asset.AddMap("Player").id;
    asset.AddAction(mapId, "Jump", ActionType::Button, InputValueType::Bool);
    asset.AddAction(mapId, "Interact", ActionType::Button, InputValueType::Bool);
    // Re-fetch after both AddActions (the second may have reallocated the vector).
    InputAction* jump = asset.FindAction("Player", "Jump");
    InputAction* interact = asset.FindAction("Player", "Interact");
    REQUIRE(jump);
    REQUIRE(interact);

    InputBinding a;
    a.id = Guid::Generate();
    a.kind = BindingKind::Direct;
    a.pathString = "<Keyboard>/space";
    jump->bindings.push_back(a);

    InputBinding b;
    b.id = Guid::Generate();
    b.kind = BindingKind::Direct;
    b.pathString = "<Keyboard>/space";
    interact->bindings.push_back(b);

    auto conflicts = DetectConflictsInMap(asset, asset.maps[0]);
    REQUIRE(conflicts.size() == 1);
    CHECK(conflicts[0].controlPath == "<Keyboard>/space");
    CHECK(conflicts[0].actionAName != conflicts[0].actionBName);
}

TEST_CASE("Different binding groups do not conflict", "[input][conflict]") {
    InputActionAsset asset;
    const Guid mapId = asset.AddMap("Player").id;
    asset.AddAction(mapId, "A1", ActionType::Button, InputValueType::Bool);
    asset.AddAction(mapId, "A2", ActionType::Button, InputValueType::Bool);
    InputAction* a1 = asset.FindAction("Player", "A1");
    InputAction* a2 = asset.FindAction("Player", "A2");

    InputBinding b1;
    b1.id = Guid::Generate();
    b1.pathString = "<Gamepad>/buttonSouth";
    b1.groups = "Gamepad";
    a1->bindings.push_back(b1);

    InputBinding b2;
    b2.id = Guid::Generate();
    b2.pathString = "<Gamepad>/buttonSouth";
    b2.groups = "SecondaryGamepad";  // different group
    a2->bindings.push_back(b2);

    CHECK(DetectConflictsInMap(asset, asset.maps[0]).empty());
}

#include <catch2/catch_test_macros.hpp>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"

using namespace Luma;
using namespace Luma::Input;

namespace {
usize CountBindings(const InputAction& a) { return a.bindings.size(); }
}  // namespace

TEST_CASE("Asset round-trips through JSON preserving structure",
          "[input][asset][serialization]") {
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "GameplayInput");
    const std::string json = SaveToJson(asset);

    LoadResult loaded = LoadFromJson(json);
    REQUIRE(loaded.ok);
    CHECK(loaded.warnings.empty());

    const InputActionAsset& b = loaded.asset;
    CHECK(b.name == "GameplayInput");
    REQUIRE(b.maps.size() == asset.maps.size());
    CHECK(b.maps[0].name == "Player");

    const InputAction* move = b.FindAction("Player", "Move");
    REQUIRE(move != nullptr);
    CHECK(move->type == ActionType::Value);
    CHECK(move->valueType == InputValueType::Vector2);
    // WASD composite (1 composite + 4 parts) + gamepad stick = 6 bindings.
    CHECK(CountBindings(*move) == 6);
    CHECK(move->bindings[0].kind == BindingKind::Composite);
    CHECK(move->bindings[1].kind == BindingKind::CompositePart);
    CHECK(move->bindings[1].parentId == move->bindings[0].id);
}

TEST_CASE("Stable identifiers survive save/load", "[input][asset][serialization]") {
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    const Guid mapId = asset.maps[0].id;
    const Guid jumpId = asset.FindAction("Player", "Jump")->id;
    const Guid bindId = asset.FindAction("Player", "Jump")->bindings[0].id;

    LoadResult loaded = LoadFromJson(SaveToJson(asset));
    REQUIRE(loaded.ok);
    CHECK(loaded.asset.maps[0].id == mapId);
    CHECK(loaded.asset.FindAction("Player", "Jump")->id == jumpId);
    CHECK(loaded.asset.FindAction("Player", "Jump")->bindings[0].id == bindId);
    CHECK(loaded.asset.defaultActionMap == mapId);
}

TEST_CASE("Renaming an action preserves its identity", "[input][asset]") {
    InputActionAsset asset = BuildTemplate(InputTemplate::BasicPlayer, "A");
    InputAction* jump = asset.FindAction("Player", "Jump");
    const Guid id = jump->id;
    jump->name = "JumpHigher";  // rename

    LoadResult loaded = LoadFromJson(SaveToJson(asset));
    REQUIRE(loaded.ok);
    // The id is unchanged, so a reference-by-id still resolves (spec §10).
    const InputAction* renamed = loaded.asset.maps[0].FindAction(id);
    REQUIRE(renamed != nullptr);
    CHECK(renamed->name == "JumpHigher");
}

TEST_CASE("Combined template has multiple independent maps", "[input][asset]") {
    InputActionAsset asset = BuildTemplate(InputTemplate::Combined, "All");
    REQUIRE(asset.maps.size() == 4);
    CHECK(asset.FindMap("Player") != nullptr);
    CHECK(asset.FindMap("Vehicle") != nullptr);
    CHECK(asset.FindMap("UI") != nullptr);
    CHECK(asset.FindMap("Global") != nullptr);
    CHECK(asset.ActionCount() > 15);

    LoadResult loaded = LoadFromJson(SaveToJson(asset));
    REQUIRE(loaded.ok);
    CHECK(loaded.asset.maps.size() == 4);
}

TEST_CASE("Loader repairs missing ids and reports warnings", "[input][asset]") {
    const char* json = R"({
      "formatVersion": 1,
      "name": "Partial",
      "actionMaps": [
        { "name": "Player", "actions": [
          { "name": "Jump", "actionType": "Button", "valueType": "Bool",
            "bindings": [ { "kind": "Direct", "path": "<Keyboard>/space" } ] }
        ] }
      ]
    })";
    LoadResult r = LoadFromJson(json);
    REQUIRE(r.ok);
    CHECK_FALSE(r.warnings.empty());  // generated map/action/binding ids
    const InputAction* jump = r.asset.FindAction("Player", "Jump");
    REQUIRE(jump != nullptr);
    CHECK(jump->id.IsValid());
    CHECK(jump->bindings[0].id.IsValid());
    // defaultActionMap was absent -> normalized to the first map.
    CHECK(r.asset.defaultActionMap == r.asset.maps[0].id);
}

TEST_CASE("Loader flags an invalid control path but keeps it", "[input][asset]") {
    const char* json = R"({
      "formatVersion": 1, "name": "Bad",
      "actionMaps": [ { "id": "11111111-1111-4111-8111-111111111111", "name": "M",
        "actions": [ { "id": "22222222-2222-4222-8222-222222222222", "name": "A",
          "actionType": "Button", "valueType": "Bool",
          "bindings": [ { "id": "33333333-3333-4333-8333-333333333333",
                          "kind": "Direct", "path": "Keyboard/space" } ] } ] } ]
    })";
    LoadResult r = LoadFromJson(json);
    REQUIRE(r.ok);
    bool flagged = false;
    for (const auto& w : r.warnings)
        if (w.find("invalid control path") != std::string::npos) flagged = true;
    CHECK(flagged);
    // Raw path retained for re-save / repair (no data loss).
    CHECK(r.asset.maps[0].actions[0].bindings[0].pathString == "Keyboard/space");
}

TEST_CASE("Loader detects duplicate ids", "[input][asset]") {
    const char* json = R"({
      "formatVersion": 1, "name": "Dup",
      "actionMaps": [
        { "id": "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa", "name": "A", "actions": [] },
        { "id": "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa", "name": "B", "actions": [] }
      ]
    })";
    LoadResult r = LoadFromJson(json);
    REQUIRE(r.ok);
    CHECK(r.asset.maps.size() == 2);
    CHECK(r.asset.maps[0].id != r.asset.maps[1].id);  // de-duplicated
    bool dup = false;
    for (const auto& w : r.warnings)
        if (w.find("duplicate") != std::string::npos) dup = true;
    CHECK(dup);
}

TEST_CASE("Corrupted asset fails to load", "[input][asset]") {
    CHECK_FALSE(LoadFromJson("not json at all").ok);
    CHECK_FALSE(LoadFromJson("[1,2,3]").ok);  // root not an object
}

TEST_CASE("Newer formatVersion loads best-effort with a warning", "[input][asset]") {
    const char* json = R"({ "formatVersion": 999, "name": "Future", "actionMaps": [] })";
    LoadResult r = LoadFromJson(json);
    REQUIRE(r.ok);
    bool warned = false;
    for (const auto& w : r.warnings)
        if (w.find("newer") != std::string::npos) warned = true;
    CHECK(warned);
}

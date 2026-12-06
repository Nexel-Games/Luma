#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "Luma/Asset/AssetTypeRegistry.h"
#include "Luma/Input/Engine/InputAssetType.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"
#include "Luma/Scene/ComponentRegistry.h"
#include "Luma/Scene/Scene.h"

using namespace Luma;
using namespace Luma::Input;

TEST_CASE("Input asset type registers and is found by extension",
          "[input][asset][registry]") {
    AssetTypeRegistry registry;
    auto token = RegisterInputAssetType(registry);
    (void)token;

    auto byExt = registry.FindByExtension("linput");
    REQUIRE(byExt != nullptr);
    CHECK(byExt->id == kInputAssetTypeId);
    CHECK(byExt->displayName == "Input Actions");
    CHECK(byExt->nativeExtension == kInputAssetExtension);

    auto byId = registry.Find(kInputAssetTypeId);
    REQUIRE(byId != nullptr);
    CHECK(byId->extensions.size() == 1);
}

TEST_CASE("Open hook fires for a .linput path", "[input][asset][registry]") {
    AssetTypeRegistry registry;
    std::filesystem::path opened;
    // Hold the RAII registration token for the life of the test (a temporary
    // would unregister immediately).
    auto token = RegisterInputAssetType(
        registry, [&](const std::filesystem::path& p) { opened = p; });
    (void)token;

    auto desc = registry.FindByExtension("linput");
    REQUIRE(desc != nullptr);
    REQUIRE(static_cast<bool>(desc->open));
    AssetOpenContext ctx;
    desc->open("Content/GameplayInput.linput", ctx);
    CHECK(opened.filename() == "GameplayInput.linput");
}

TEST_CASE("CreateInputAssetFile writes a loadable template asset",
          "[input][asset][registry]") {
    namespace fs = std::filesystem;
    const fs::path path =
        fs::temp_directory_path() / "luma_input_test_GameplayInput.linput";
    std::error_code ec;
    fs::remove(path, ec);

    std::string error;
    REQUIRE(CreateInputAssetFile(path, InputTemplate::BasicPlayer, &error));
    REQUIRE(fs::exists(path));

    LoadResult loaded = LoadFromFile(path);
    REQUIRE(loaded.ok);
    CHECK(loaded.asset.FindMap("Player") != nullptr);
    CHECK(loaded.asset.name == "luma_input_test_GameplayInput");

    fs::remove(path, ec);
}

TEST_CASE("Input component registers and round-trips", "[input][component]") {
    ComponentRegistry registry;
    auto token = RegisterInputComponent(registry);
    (void)token;

    const ComponentDesc* desc = registry.Find("Input");
    REQUIRE(desc != nullptr);
    CHECK(desc->displayName == "Input");
    CHECK(desc->category == "Input");

    Scene scene;
    Entity e = scene.CreateEntity("Player");
    desc->add(scene, e);
    REQUIRE(desc->has(scene, e));

    auto& comp = scene.Registry().get<InputComponent>(e);
    comp.inputAsset = "/Game/GameplayInput";
    comp.defaultActionMap = "Player";
    comp.playerIndex = 2;
    comp.globalMaps = {"Global"};

    SerialValue out;
    desc->write(scene, e, out);

    Entity e2 = scene.CreateEntity("Player2");
    desc->read(scene, e2, out);
    const auto& c2 = scene.Registry().get<InputComponent>(e2);
    CHECK(c2.inputAsset == "/Game/GameplayInput");
    CHECK(c2.defaultActionMap == "Player");
    CHECK(c2.playerIndex == 2);
    REQUIRE(c2.globalMaps.size() == 1);
    CHECK(c2.globalMaps[0] == "Global");
}

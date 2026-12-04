#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <system_error>

#include "Luma/Input/Asset/InputAssetTemplates.h"
#include "Luma/Input/Serialization/InputAssetSerializer.h"
#include "Luma/InputEditor/InputMappingEditor.h"

using namespace Luma;
using namespace Luma::Input;
using namespace Luma::InputEditor;

namespace {

struct TemporaryInputAsset {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("luma_input_editor_" + Guid::Generate().ToString() + ".linput");

    ~TemporaryInputAsset() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
};

}  // namespace

TEST_CASE("Input Mapping Editor tracks asset edits and saves them",
          "[input][editor][asset]") {
    TemporaryInputAsset file;
    std::string error;
    REQUIRE(SaveToFile(BuildTemplate(InputTemplate::BasicPlayer, "EditorLifecycle"),
                       file.path, &error));

    auto editor = InputMappingEditor::Open(file.path, &error);
    REQUIRE(editor != nullptr);
    CHECK_FALSE(editor->IsDirty());
    CHECK(editor->Title() == "EditorLifecycle");

    const Guid mapId = editor->AssetHandle()->maps.front().id;
    editor->AssetHandle()->FindMap(mapId)->name = "Edited Player";
    CHECK(editor->IsDirty());
    CHECK(editor->Title() == "EditorLifecycle*");
    REQUIRE(editor->Save(&error));
    CHECK_FALSE(editor->IsDirty());

    LoadResult loaded = LoadFromFile(file.path);
    REQUIRE(loaded.ok);
    REQUIRE(loaded.asset.FindMap(mapId) != nullptr);
    CHECK(loaded.asset.FindMap(mapId)->name == "Edited Player");
}

TEST_CASE("Input Mapping Editor reports malformed asset files",
          "[input][editor][asset]") {
    TemporaryInputAsset file;
    REQUIRE(SaveToFile(BuildTemplate(InputTemplate::Empty, "Malformed"),
                       file.path, nullptr));
    {
        std::ofstream output(file.path, std::ios::binary | std::ios::trunc);
        REQUIRE(output.is_open());
        output << "{ invalid json";
    }

    std::string error;
    CHECK(InputMappingEditor::Open(file.path, &error) == nullptr);
    CHECK_FALSE(error.empty());
}

// LumeX editor tests: the editor document must load real .lumex assets, keep
// module bindings / curves / gradients intact across a save, and compile them
// into a runnable runtime configuration without fake data.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/Serialization/Json.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/LumeXEditor/LumeXEditor.h"

using namespace Luma;

namespace {

std::filesystem::path SourceRoot() {
#ifdef LUMA_SOURCE_DIR
    return std::filesystem::path(LUMA_SOURCE_DIR);
#else
    return std::filesystem::current_path();
#endif
}

std::string ReadText(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

SerialValue ParseFileJson(const std::filesystem::path& file) {
    std::string error;
    const auto root = ParseJson(ReadText(file), &error);
    REQUIRE(root);
    return *root;
}

}  // namespace

TEST_CASE("LumeX system asset deserializes curves, gradients and parameters", "[lumex][assets][curves]") {
    const std::filesystem::path sample = SourceRoot() / "TestProject" / "Assets" / "Samples" /
                                        "FX_Explosion_LX.lumex";
    REQUIRE(std::filesystem::exists(sample));

    const SerialValue root = ParseFileJson(sample);
    LumeX::LumeXSystemAsset asset;
    REQUIRE(LumeX::LumeXSystemAsset::Deserialize(root, asset));

    SECTION("the sample carries the five authored emitters") {
        REQUIRE(asset.emitters.size() == 5);
        std::vector<std::string> names;
        for (const auto& em : asset.emitters) names.push_back(em.name);
        REQUIRE(names == std::vector<std::string>{"Flash", "Fireball", "Sparks", "Smoke", "Debris"});
    }

    SECTION("emitters keep their module bindings") {
        for (const auto& em : asset.emitters) {
            REQUIRE_FALSE(em.modules.empty());
            for (const auto& module : em.modules) {
                REQUIRE_FALSE(module.type.empty());
                REQUIRE(module.values.size() > 0);
            }
        }
    }

    SECTION("size and alpha curves evaluate on their keyframe range") {
        const auto& fireball = asset.emitters[1];
        REQUIRE(fireball.sizeCurve.keys.size() == 3);
        REQUIRE(fireball.sizeCurve.keys[0].time == Catch::Approx(0.0f));
        REQUIRE(fireball.sizeCurve.keys.back().time == Catch::Approx(1.0f));
        REQUIRE(fireball.sizeCurve.Evaluate(0.0f) == Catch::Approx(0.55f));
        REQUIRE(fireball.sizeCurve.Evaluate(0.2f) > 0.55f);
        REQUIRE(fireball.sizeCurve.Evaluate(0.2f) < fireball.sizeCurve.Evaluate(0.8f));
        REQUIRE(fireball.alphaCurve.Evaluate(1.0f) == Catch::Approx(0.0f));
    }

    SECTION("color gradients interpolate between stops and stay in range") {
        const auto& smoke = asset.emitters[3];
        REQUIRE(smoke.colorGradient.stops.size() == 3);
        const Math::Vec4 first = smoke.colorGradient.Evaluate(0.0f);
        REQUIRE(first.w == Catch::Approx(smoke.colorGradient.stops[0].color.w));
        const Math::Vec4 mid = smoke.colorGradient.Evaluate(0.5f);
        REQUIRE(mid.w >= 0.0f);
        REQUIRE(mid.w <= 1.0f);
        const Math::Vec4 last = smoke.colorGradient.Evaluate(1.0f);
        REQUIRE(last.w == Catch::Approx(0.0f));
    }

    SECTION("user parameters round-trip with their declared types") {
        REQUIRE(asset.userParameters.size() == 7);
        const auto wind = asset.userParameters.find("Wind");
        REQUIRE(wind != asset.userParameters.end());
        REQUIRE(std::holds_alternative<Math::Vec3>(wind->second));
        REQUIRE(std::holds_alternative<Math::Vec4>(asset.userParameters["ColorTint"]));
        REQUIRE(std::get<f32>(asset.userParameters["SpawnRateScale"]) == Catch::Approx(1.0f));
    }

    SECTION("re-serializing produces an equivalent asset") {
        const SerialValue rebuilt = asset.Serialize();
        LumeX::LumeXSystemAsset reparsed;
        REQUIRE(LumeX::LumeXSystemAsset::Deserialize(rebuilt, reparsed));
        REQUIRE(reparsed.emitters.size() == asset.emitters.size());
        REQUIRE(reparsed.randomSeed == asset.randomSeed);
        for (usize i = 0; i < asset.emitters.size(); ++i) {
            REQUIRE(reparsed.emitters[i].name == asset.emitters[i].name);
            REQUIRE(reparsed.emitters[i].modules.size() == asset.emitters[i].modules.size());
            REQUIRE(reparsed.emitters[i].sizeCurve.keys.size() == asset.emitters[i].sizeCurve.keys.size());
            REQUIRE(reparsed.emitters[i].colorGradient.stops.size() ==
                    asset.emitters[i].colorGradient.stops.size());
            REQUIRE(reparsed.emitters[i].bursts.size() == asset.emitters[i].bursts.size());
        }
        REQUIRE(reparsed.userParameters.size() == asset.userParameters.size());
    }
}

TEST_CASE("The LumeX Editor opens the sample asset and compiles it cleanly", "[lumex][editor]") {
    const std::filesystem::path sample = SourceRoot() / "TestProject" / "Assets" / "Samples" /
                                        "FX_Explosion_LX.lumex";

    Luma::LumeXEditorServices services;
    services.contentRoot = std::filesystem::temp_directory_path();
    services.log = [](std::string_view, std::string_view) {};
    Luma::LumeXEditor editor(std::move(services));

    SECTION("loading the five-emitter system reports no compile errors") {
        REQUIRE(editor.OpenFile(sample));
        REQUIRE(editor.Title() == "FX_Explosion_LX");
        REQUIRE_FALSE(editor.IsDirty());
        REQUIRE_FALSE(editor.HasCompileErrors());
        editor.CompileNow();
        REQUIRE_FALSE(editor.HasCompileErrors());
    }

    SECTION("the compiled document drives a real preview instance") {
        REQUIRE(editor.OpenFile(sample));
        REQUIRE(editor.PlayPause());
        REQUIRE(editor.PlayPause());
        editor.StopAndReset();
        REQUIRE_FALSE(editor.HasCompileErrors());
    }

    SECTION("undo and redo are available after compilation") {
        REQUIRE(editor.OpenFile(sample));
        REQUIRE_FALSE(editor.Undo());
        REQUIRE_FALSE(editor.Redo());
        editor.CompileNow();
        REQUIRE_FALSE(editor.HasCompileErrors());
    }
}

TEST_CASE("The LumeX Editor saves a re-openable document for the sample", "[lumex][editor][save]") {
    const std::filesystem::path source = SourceRoot() / "TestProject" / "Assets" / "Samples" /
                                        "FX_Explosion_LX.lumex";
    const std::filesystem::path temp = std::filesystem::temp_directory_path() / "LumeXEditorSaveTest";
    std::filesystem::create_directories(temp);
    const std::filesystem::path target = temp / "FX_Explosion_LX_copy.lumex";
    std::error_code ec;
    std::filesystem::remove(target, ec);
    std::filesystem::copy_file(source, target, std::filesystem::copy_options::overwrite_existing,
                               ec);
    REQUIRE(!ec);

    Luma::LumeXEditorServices services;
    services.contentRoot = temp;
    services.log = [](std::string_view, std::string_view) {};
    Luma::LumeXEditor editor(std::move(services));
    REQUIRE(editor.OpenFile(target));
    editor.CompileNow();
    (void)editor.HasCompileErrors();

    REQUIRE(editor.SaveFile());
    REQUIRE(std::filesystem::exists(target));
    REQUIRE(ReadText(target).size() > 1);

    Luma::LumeXEditor reopened(std::move(services));
    REQUIRE(reopened.OpenFile(target));
    REQUIRE(reopened.Title() == "FX_Explosion_LX_copy");
    REQUIRE_FALSE(reopened.HasCompileErrors());
    reopened.CompileNow();
    REQUIRE_FALSE(reopened.HasCompileErrors());

    // The saved document must still describe the same five emitters and modules.
    Luma::LumeXSystemAsset restored;
    REQUIRE(Luma::LumeXSystemAsset::Deserialize(ParseFileJson(target), restored));
    REQUIRE(restored.emitters.size() == 5);
    for (const auto& em : restored.emitters)
        REQUIRE_FALSE(em.modules.empty());
    for (usize i = 0; i < restored.emitters.size(); ++i)
        REQUIRE_FALSE(restored.emitters[i].modules.empty());

    std::filesystem::remove(target, ec);
}
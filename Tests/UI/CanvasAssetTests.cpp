#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>

#include "Luma/Asset/AssetType.h"
#include "Luma/Scene/EntityTemplates.h"
#include "Luma/Scene/SceneSerializer.h"
#include "Luma/Serialization/Json.h"
#include "Luma/UI/CanvasAsset.h"

using namespace Luma;
using namespace Luma::UI;

namespace {
struct TempCanvasFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("luma_canvas_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()) + ".lcanvas");
    ~TempCanvasFile() {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(path.string() + ".tmp", error);
    }
};
}

TEST_CASE("Canvas Asset round-trips hierarchy, layout and bindings", "[ui][canvas][asset]") {
    CanvasAsset source = CanvasAsset::CreateDefault("Player HUD");
    CanvasElementDefinition health;
    health.id = {source.assetId.high, 10};
    health.parent = source.rootId;
    health.siblingIndex = 2;
    health.type = "ProgressBar";
    health.name = "HealthBar";
    health.rectTransform.anchorMin = {0.1f, 0.9f};
    health.rectTransform.anchorMax = {0.4f, 0.95f};
    health.layout.type = LayoutType::Horizontal;
    health.layout.padding = {1, 2, 3, 4};
    health.layout.spacing = 6;
    health.layout.preferredSize = {320, 24};
    health.layout.aspectRatio = 4.0f;
    health.visual.type = VisualType::ProgressBar;
    health.visual.color = {255, 32, 16, 200};
    health.visual.secondaryColor = {8, 8, 8, 255};
    health.visual.opacity = 0.75f;
    health.visual.progress = 0.5f;
    health.visual.fillDirection = FillDirection::RightToLeft;
    health.visual.shape = ShapeType::Ellipse;
    health.text.content = "75%";
    health.text.fontAsset = "/Game/Fonts/Inter.ttf";
    health.text.fontSize = 18;
    health.text.color = {240, 240, 240, 255};
    health.text.horizontalAlignment = HorizontalTextAlignment::Center;
    health.text.verticalAlignment = VerticalTextAlignment::Center;
    health.text.wrap = TextWrapMode::NoWrap;
    health.preservedFields["futureProperty"] = "preserved";
    source.elements.push_back(health);
    source.bindings.push_back({{source.assetId.high, 20}, health.id, "Health", "ProgressBar"});

    std::string json = CanvasSerializer::SaveToString(source);
    CanvasAsset loaded;
    std::string error;
    REQUIRE(CanvasSerializer::LoadFromString(loaded, json, &error));
    REQUIRE(loaded.Validate().IsValid());
    CHECK(loaded.name == "Player HUD");
    REQUIRE(loaded.elements.size() == 2);
    CHECK(loaded.FindElement(health.id)->name == "HealthBar");
    CHECK(loaded.FindElement(health.id)->rectTransform.anchorMax.x == 0.4f);
    CHECK(loaded.FindElement(health.id)->layout.type == LayoutType::Horizontal);
    CHECK(loaded.FindElement(health.id)->layout.padding.bottom == 4.0f);
    CHECK(loaded.FindElement(health.id)->layout.preferredSize.x == 320.0f);
    CHECK(loaded.FindElement(health.id)->layout.aspectRatio == 4.0f);
    CHECK(loaded.FindElement(health.id)->visual.type == VisualType::ProgressBar);
    CHECK(loaded.FindElement(health.id)->visual.color == Color{255, 32, 16, 200});
    CHECK(loaded.FindElement(health.id)->visual.opacity == 0.75f);
    CHECK(loaded.FindElement(health.id)->visual.progress == 0.5f);
    CHECK(loaded.FindElement(health.id)->visual.fillDirection == FillDirection::RightToLeft);
    CHECK(loaded.FindElement(health.id)->visual.shape == ShapeType::Ellipse);
    CHECK(loaded.FindElement(health.id)->text.content == "75%");
    CHECK(loaded.FindElement(health.id)->text.fontAsset == "/Game/Fonts/Inter.ttf");
    CHECK(loaded.FindElement(health.id)->text.fontSize == 18.0f);
    CHECK(loaded.FindElement(health.id)->text.horizontalAlignment == HorizontalTextAlignment::Center);
    CHECK(loaded.FindElement(health.id)->text.verticalAlignment == VerticalTextAlignment::Center);
    CHECK(loaded.FindElement(health.id)->text.wrap == TextWrapMode::NoWrap);
    CHECK(loaded.FindElement(health.id)->preservedFields.Find("futureProperty")->AsString() ==
          "preserved");
    REQUIRE(loaded.bindings.size() == 1);
    CHECK(loaded.bindings[0].alias == "Health");
}

TEST_CASE("Canvas Asset validation rejects duplicate IDs, cycles and bad bindings",
          "[ui][canvas][asset]") {
    CanvasAsset asset = CanvasAsset::CreateDefault();
    CanvasElementDefinition a;
    a.id = {asset.assetId.high, 10};
    a.parent = {asset.assetId.high, 11};
    a.type = "Panel";
    CanvasElementDefinition b = a;
    b.id = a.parent;
    b.parent = a.id;
    asset.elements.push_back(a);
    asset.elements.push_back(b);
    asset.elements.push_back(a);  // duplicate
    asset.bindings.push_back({{1, 1}, {9, 9}, "Missing", "Text"});

    const auto validation = asset.Validate();
    REQUIRE_FALSE(validation.IsValid());
    bool sawCycle = false, sawDuplicate = false, sawBinding = false;
    for (const auto& issue : validation.issues) {
        sawCycle |= issue.code == "UI-HIERARCHY-002";
        sawDuplicate |= issue.code == "UI-HIERARCHY-001" &&
                        issue.message.find("Duplicate") != std::string::npos;
        sawBinding |= issue.code == "UI-BINDING-001";
    }
    CHECK(sawCycle);
    CHECK(sawDuplicate);
    CHECK(sawBinding);
}

TEST_CASE("Canvas Asset file writes replace valid content atomically", "[ui][canvas][asset]") {
    TempCanvasFile file;
    CanvasAsset first = CanvasAsset::CreateDefault("First");
    CanvasAsset second = CanvasAsset::CreateDefault("Second");
    std::string error;
    REQUIRE(CanvasSerializer::SaveToFile(first, file.path, &error));
    REQUIRE(CanvasSerializer::SaveToFile(second, file.path, &error));
    CanvasAsset loaded;
    REQUIRE(CanvasSerializer::LoadFromFile(loaded, file.path, &error));
    CHECK(loaded.name == "Second");
    CHECK_FALSE(std::filesystem::exists(file.path.string() + ".tmp"));
}

TEST_CASE("Invalid Canvas load preserves the destination document", "[ui][canvas][asset]") {
    CanvasAsset document = CanvasAsset::CreateDefault("Unsaved Work");
    const ElementId originalId = document.assetId;
    std::string error;
    REQUIRE_FALSE(CanvasSerializer::LoadFromString(document, R"({"schemaVersion":99})", &error));
    CHECK(document.name == "Unsaved Work");
    CHECK(document.assetId == originalId);
}

TEST_CASE("Canvas is a native indexed asset type", "[ui][canvas][asset]") {
    CHECK(AssetTypeFromExtension("lcanvas") == AssetType::Canvas);
    CHECK(AssetTypeFromExtension(".LCANVAS") == AssetType::Canvas);
    CHECK(AssetTypeName(AssetType::Canvas) == std::string("Canvas"));
}

TEST_CASE("Canvas Component scene serialization preserves authoring configuration",
          "[ui][canvas][scene]") {
    Scene source;
    const EntityTemplate* canvasTemplate = EntityTemplates().Find("Canvas");
    REQUIRE(canvasTemplate != nullptr);
    Entity entity = Instantiate(source, *canvasTemplate, {1});
    auto& component = source.Registry().get<CanvasComponent>(entity);
    component.asset = "/Game/UI/PlayerHUD.lcanvas";
    component.renderMode = CanvasRenderMode::WorldSpace;
    component.scaleMode = CanvasScaleMode::ConstantPhysicalSize;
    component.lifetime = CanvasLifetime::Owner;
    component.inputPolicy = CanvasInputPolicy::BlockGameplay;
    component.targetCamera = "PlayerCamera";
    component.sortOrder = 12;
    component.instantiateOnStart = false;
    component.visibleOnStart = false;
    component.updateWhilePaused = true;
    component.pixelsPerUnit = 75.0f;

    const std::string json = SceneSerializer::SaveToString(source);
    Scene loaded;
    std::string error;
    REQUIRE(SceneSerializer::LoadFromString(loaded, json, &error));
    auto view = loaded.Registry().view<const CanvasComponent>();
    REQUIRE(view.size() == 1);
    const auto& restored = loaded.Registry().get<const CanvasComponent>(*view.begin());
    CHECK(restored.asset == component.asset);
    CHECK(restored.renderMode == CanvasRenderMode::WorldSpace);
    CHECK(restored.scaleMode == CanvasScaleMode::ConstantPhysicalSize);
    CHECK(restored.lifetime == CanvasLifetime::Owner);
    CHECK(restored.inputPolicy == CanvasInputPolicy::BlockGameplay);
    CHECK(restored.targetCamera == "PlayerCamera");
    CHECK(restored.sortOrder == 12);
    CHECK_FALSE(restored.instantiateOnStart);
    CHECK_FALSE(restored.visibleOnStart);
    CHECK(restored.updateWhilePaused);
    CHECK(restored.pixelsPerUnit == 75.0f);
}

TEST_CASE("Text effect fields round-trip through serialization", "[ui][canvas][text]") {
    CanvasAsset source = CanvasAsset::CreateDefault("Effects");
    CanvasElementDefinition el;
    el.id = {source.assetId.high, 10};
    el.parent = source.rootId;
    el.type = "Text";
    el.text.content = "HP";
    el.text.outlineEnabled = true;
    el.text.outlineColor = {10, 20, 30, 255};
    el.text.outlineWidth = 2.0f;
    el.text.shadowEnabled = true;
    el.text.shadowColor = {1, 2, 3, 200};
    el.text.shadowOffset = {2.0f, 3.0f};
    el.text.shadowSoftness = 1.5f;
    el.text.backgroundEnabled = true;
    el.text.backgroundColor = {4, 5, 6, 180};
    el.text.backgroundPadding = {1.0f, 2.0f, 3.0f, 4.0f};
    source.elements.push_back(el);

    std::string json = CanvasSerializer::SaveToString(source);
    CanvasAsset loaded;
    std::string error;
    REQUIRE(CanvasSerializer::LoadFromString(loaded, json, &error));
    const CanvasElementDefinition& got = loaded.elements.back();
    CHECK(got.text.outlineEnabled);
    CHECK(got.text.outlineColor == Color{10, 20, 30, 255});
    CHECK(got.text.outlineWidth == Catch::Approx(2.0f));
    CHECK(got.text.shadowEnabled);
    CHECK(got.text.shadowColor == Color{1, 2, 3, 200});
    CHECK(got.text.shadowOffset.x == Catch::Approx(2.0f));
    CHECK(got.text.shadowOffset.y == Catch::Approx(3.0f));
    CHECK(got.text.shadowSoftness == Catch::Approx(1.5f));
    CHECK(got.text.backgroundEnabled);
    CHECK(got.text.backgroundColor == Color{4, 5, 6, 180});
    CHECK(got.text.backgroundPadding.left == Catch::Approx(1.0f));
    CHECK(got.text.backgroundPadding.top == Catch::Approx(2.0f));
    CHECK(got.text.backgroundPadding.right == Catch::Approx(3.0f));
    CHECK(got.text.backgroundPadding.bottom == Catch::Approx(4.0f));
}

TEST_CASE("Text without effect keys loads with effects off", "[ui][canvas][text]") {
    CanvasAsset source = CanvasAsset::CreateDefault("Legacy");
    std::string json = CanvasSerializer::SaveToString(source);
    CanvasAsset loaded;
    std::string error;
    REQUIRE(CanvasSerializer::LoadFromString(loaded, json, &error));
    for (const auto& e : loaded.elements) {
        CHECK_FALSE(e.text.outlineEnabled);
        CHECK_FALSE(e.text.shadowEnabled);
        CHECK_FALSE(e.text.backgroundEnabled);
    }
}

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

#include "Luma/CanvasEditor/CanvasDocument.h"
#include "Luma/UI/CanvasInstance.h"
#include "Luma/UI/LayoutEngine.h"

using namespace Luma;

TEST_CASE("Canvas editor creates elements at type-appropriate authoring sizes", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    const auto root = document.Asset().rootId;
    const auto image = document.AddElement("Image", root);
    const auto panel = document.AddElement("Panel", root);
    const auto text = document.AddElement("Text", root);
    REQUIRE(image.IsValid());
    REQUIRE(panel.IsValid());
    REQUIRE(text.IsValid());
    const auto imageSize = document.Asset().FindElement(image)->layout.preferredSize;
    const auto panelSize = document.Asset().FindElement(panel)->layout.preferredSize;
    const auto& label = document.Asset().FindElement(text)->text;
    CHECK(imageSize.x == imageSize.y);
    CHECK(imageSize.x >= 256);
    CHECK(panelSize.x > panelSize.y);
    CHECK(panelSize.x > imageSize.x);
    CHECK(label.fontSize >= 40);
    CHECK_FALSE(label.content.empty());
}

TEST_CASE("Canvas anchor presets preserve the element rectangle", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    const auto panel = document.AddElement("Panel", {}, "Panel", {80, 120});
    auto bounds = [&] {
        auto instance = UI::CanvasInstance::Create(std::make_shared<UI::CanvasAsset>(document.Asset()));
        REQUIRE(instance);
        UI::LayoutEngine layout;
        const auto size = document.Asset().referenceResolution;
        layout.Update(instance->Elements(), {size, size});
        return instance->Elements().Resolve(instance->Elements().FindById(panel))->computedRect;
    };
    const auto before = bounds();
    REQUIRE(document.SetAnchors(panel, {0, .5f}, {1, .5f}, Math::Vec2{.5f, .5f}));
    CHECK(bounds() == before);
    REQUIRE(document.SetAnchors(panel, {1, 1}, {1, 1}));
    CHECK(bounds() == before);
    REQUIRE(document.Undo());
    CHECK(document.Asset().FindElement(panel)->rectTransform.anchorMin.x == 0);
}

TEST_CASE("Canvas keyframes serialize and sample isolated live instances", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    const auto panel = document.AddElement("Panel", {}, "Animated", {10, 20});
    document.EditAsset([&](auto& asset) {
        asset.animationTracks.push_back({panel, {{0, {}, 0, 1}, {2, {80, 40}, 90, .5f}}});
    });
    auto restored = std::make_shared<UI::CanvasAsset>();
    REQUIRE(UI::CanvasSerializer::LoadFromString(*restored, UI::CanvasSerializer::SaveToString(document.Asset())));
    auto first = UI::CanvasInstance::Create(restored);
    auto second = UI::CanvasInstance::Create(restored);
    REQUIRE(first);
    REQUIRE(second);
    first->SampleAnimation(1);
    const auto* live = first->Elements().Resolve(first->Elements().FindById(panel));
    REQUIRE(live);
    CHECK(live->rectTransform.offsetMin.x == 50);
    CHECK(live->rectTransform.offsetMin.y == 40);
    CHECK(live->rectTransform.rotationDegrees == 45);
    CHECK(live->visual.opacity == .75f);
    CHECK(second->Elements().Resolve(second->Elements().FindById(panel))->rectTransform.offsetMin.x == 10);
    CHECK(restored->FindElement(panel)->rectTransform.offsetMin.x == 10);
    first->ResetAnimation();
    CHECK(live->rectTransform.offsetMin.x == 10);
    REQUIRE(document.RemoveElement(panel));
    CHECK(document.Asset().animationTracks.empty());
}

TEST_CASE("Canvas clipboard duplicates subtrees as one undoable edit", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    const auto root = document.Asset().rootId;
    const auto panel = document.AddElement("Panel", root, "HUD", {40, 50});
    const auto label = document.AddElement("Text", panel, "Label");
    REQUIRE(label.IsValid());
    const auto copy = document.Paste(document.Copy(panel), root);
    REQUIRE(copy.IsValid());
    REQUIRE(copy != panel);
    CHECK(document.Asset().FindElement(copy)->rectTransform.offsetMin.x == 40);
    REQUIRE(document.Asset().elements.size() == 5);
    CHECK(document.Asset().elements.back().id != label);
    CHECK(document.Asset().elements.back().parent == copy);
    CHECK(document.Validate().IsValid());
    REQUIRE(document.Undo());
    CHECK(document.Asset().elements.size() == 3);
    REQUIRE(document.Redo());
    CHECK(document.Asset().elements.size() == 5);
}

TEST_CASE("Canvas document edits are undoable and preserve hierarchy", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create("HUD");
    const auto panel = document.AddElement("Container", {}, "Panel");
    const auto label = document.AddElement("Text", panel, "Label");
    REQUIRE(panel.IsValid());
    REQUIRE(label.IsValid());
    REQUIRE(document.Asset().FindElement(label)->parent == panel);
    REQUIRE(document.RemoveElement(panel));
    CHECK(document.Asset().FindElement(panel) == nullptr);
    CHECK(document.Asset().FindElement(label) == nullptr);
    REQUIRE(document.Undo());
    CHECK(document.Asset().FindElement(panel) != nullptr);
    CHECK(document.Asset().FindElement(label) != nullptr);
    REQUIRE(document.Redo());
    CHECK(document.Asset().FindElement(panel) == nullptr);
}

TEST_CASE("Canvas document prevents hierarchy cycles", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    const auto parent = document.AddElement("Container");
    const auto child = document.AddElement("Container", parent);
    CHECK_FALSE(document.Reparent(parent, child));
    CHECK(document.Validate().IsValid());
}

TEST_CASE("Canvas document save and reopen clears dirty state", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create("PauseMenu");
    document.AddElement("Text", {}, "Heading");
    const auto path = std::filesystem::temp_directory_path() / "luma-canvas-editor-test.lcanvas";
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::string error;
    REQUIRE(document.SaveAs(path, &error));
    CHECK_FALSE(document.IsDirty());
    auto reopened = CanvasEditor::CanvasDocument::Open(path, &error);
    REQUIRE(reopened.has_value());
    CHECK(reopened->Asset().name == "PauseMenu");
    CHECK(reopened->Asset().elements.size() == 2);
    CHECK_FALSE(reopened->IsDirty());
    std::filesystem::remove(path, ec);
}

TEST_CASE("Canvas document does not adopt a failed save path", "[ui][canvas-editor]") {
    auto document = CanvasEditor::CanvasDocument::Create();
    std::string error;
    CHECK_FALSE(document.SaveAs(std::filesystem::temp_directory_path() / "invalid.txt", &error));
    CHECK(document.Path().empty());
    CHECK(document.IsDirty());
}

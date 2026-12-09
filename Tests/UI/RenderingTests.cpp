#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Luma/UI/CanvasRenderer.h"
#include "Luma/UI/LayoutEngine.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::UI;

namespace {
class RenderFontProvider final : public FontProvider {
public:
    GlyphMetrics ResolveGlyph(std::string_view, u32, f32 size) const override {
        return {88, {0, 0, 0.25f, 0.25f}, size * 0.5f, size, 0, 0,
                size * 0.5f, true};
    }
    f32 LineHeight(std::string_view, f32 size) const override { return size; }
};

class CapturingRenderer final : public Renderer {
public:
    void OnResize(u32, u32) override {}
    void SetClearColor(const ClearColor&) override {}
    bool BeginFrame() override { return true; }
    void EndFrame() override {}
    void DrawUI(const UIDrawData& data) override {
        called = true;
        vertexCount = data.vertexCount;
        commandCount = data.commandCount;
    }
    TextureHandle CreateTexture(u32, u32, const void*) override { return 1; }
    void DestroyTexture(TextureHandle) override {}
    void CaptureFrame(const std::string&) override {}
    void WaitIdle() override {}

    bool called = false;
    u32 vertexCount = 0;
    u32 commandCount = 0;
};

std::unique_ptr<CanvasInstance> MakeVisualCanvas() {
    CanvasAsset asset = CanvasAsset::CreateDefault("Render Test");
    CanvasElementDefinition first;
    first.id = {asset.assetId.high, 10};
    first.parent = asset.rootId;
    first.siblingIndex = 0;
    first.type = "Image";
    first.name = "First";
    first.rectTransform.anchorMin = {0, 0};
    first.rectTransform.anchorMax = {0, 0};
    first.rectTransform.pivot = {0, 0};
    first.layout.preferredSize = {100, 50};
    first.visual.type = VisualType::Image;
    first.visual.textureAsset = "/Game/UI/Test.png";
    first.visual.color = {255, 128, 64, 200};
    first.visual.opacity = 0.5f;
    asset.elements.push_back(first);

    CanvasElementDefinition second = first;
    second.id = {asset.assetId.high, 11};
    second.siblingIndex = 1;
    second.name = "Second";
    second.rectTransform.offsetMin = {120, 0};
    asset.elements.push_back(second);

    std::string error;
    auto instance = CanvasInstance::Create(
        std::make_shared<const CanvasAsset>(std::move(asset)), &error);
    REQUIRE(instance != nullptr);
    LayoutEngine layout;
    layout.Update(instance->Elements(), {{400, 200}, {400, 200}, {},
                                         CanvasScalePolicy::ConstantPixelSize});
    return instance;
}

std::unique_ptr<CanvasInstance> MakeTextCanvas(const char* content) {
    CanvasAsset asset = CanvasAsset::CreateDefault("Text Test");
    CanvasElementDefinition label;
    label.id = {asset.assetId.high, 10};
    label.parent = asset.rootId;
    label.siblingIndex = 0;
    label.type = "Text";
    label.name = "Label";
    label.rectTransform.anchorMin = {0, 0};
    label.rectTransform.anchorMax = {0, 0};
    label.rectTransform.pivot = {0, 0};
    label.layout.preferredSize = {100, 50};
    label.visual.type = VisualType::None;
    label.text.content = content;
    label.text.fontSize = 20;
    label.text.color = {255, 255, 255, 255};
    asset.elements.push_back(label);

    std::string error;
    auto instance = CanvasInstance::Create(
        std::make_shared<const CanvasAsset>(std::move(asset)), &error);
    REQUIRE(instance != nullptr);
    LayoutEngine layout;
    layout.Update(instance->Elements(), {{400, 200}, {400, 200}, {},
                                         CanvasScalePolicy::ConstantPixelSize});
    return instance;
}

Element* ResolveLabel(CanvasInstance& instance) {
    Registry& registry = instance.Elements();
    return registry.Resolve(registry.FindByPath("Label").handle);
}
}

TEST_CASE("Canvas renderer emits ordered RHI geometry and batches compatible images",
          "[ui][render]") {
    auto instance = MakeVisualCanvas();
    CanvasRenderer renderer;
    const UIDrawData& data = renderer.Build(*instance, 400, 200,
        [](std::string_view asset) { return asset == "/Game/UI/Test.png" ? 42 : 0; });
    REQUIRE(data.vertexCount == 8);
    REQUIRE(data.indexCount == 12);
    REQUIRE(data.commandCount == 1);
    CHECK(data.commands[0].texture == 42);
    CHECK(data.commands[0].indexCount == 12);
    CHECK(data.vertices[0].x == 0.0f);
    CHECK(data.vertices[4].x == 120.0f);  // sibling order is draw order
    CHECK((data.vertices[0].color >> 24) == 100); // 200 alpha * 0.5 opacity
    CHECK(renderer.Metrics().visibleElements == 3); // root + two images
    CHECK(renderer.Metrics().quads == 2);
    CHECK(renderer.Metrics().batches == 1);
    CHECK(renderer.Metrics().missingResources == 0);
}

TEST_CASE("Nested clips intersect and create separate batches", "[ui][render][clip]") {
    auto instance = MakeVisualCanvas();
    Registry& registry = instance->Elements();
    ElementHandle first = registry.FindByPath("First").handle;
    registry.Resolve(first)->visual.clipChildren = true;
    auto child = registry.CreateElement("Panel", first, "ClippedChild");
    REQUIRE(child);
    Element* element = registry.Resolve(child.handle);
    element->computedRect = {80, 20, 100, 50};
    element->visual.type = VisualType::Rectangle;
    element->visual.color = {255, 255, 255, 255};

    CanvasRenderer renderer;
    const UIDrawData& data = renderer.Build(*instance, 400, 200,
        [](std::string_view) { return TextureHandle{7}; });
    REQUIRE(data.commandCount == 3);
    CHECK(data.commands[1].texture == 0);
    CHECK(data.commands[1].clipX == 0.0f);
    CHECK(data.commands[1].clipY == 0.0f);
    CHECK(data.commands[1].clipW == 100.0f);
    CHECK(data.commands[1].clipH == 50.0f);
}

TEST_CASE("Visibility and inherited opacity suppress or fade complete subtrees",
          "[ui][render]") {
    auto instance = MakeVisualCanvas();
    Element* root = instance->Elements().Resolve(instance->Elements().Root());
    root->visual.opacity = 0.5f;
    CanvasRenderer renderer;
    const UIDrawData& faded = renderer.Build(*instance, 400, 200,
        [](std::string_view) { return TextureHandle{3}; });
    REQUIRE(faded.vertexCount == 8);
    CHECK((faded.vertices[0].color >> 24) == 50); // 200 * child .5 * root .5

    root = instance->Elements().Resolve(instance->Elements().Root());
    root->visible = false;
    const UIDrawData& hidden = renderer.Build(*instance, 400, 200,
        [](std::string_view) { return TextureHandle{3}; });
    CHECK(hidden.vertexCount == 0);
    CHECK(hidden.commandCount == 0);
}

TEST_CASE("Progress bars generate background and directional fill geometry", "[ui][render]") {
    auto instance = MakeVisualCanvas();
    Registry& registry = instance->Elements();
    Element* bar = registry.Resolve(registry.FindByPath("First").handle);
    bar->visual.type = VisualType::ProgressBar;
    bar->visual.progress = 0.25f;
    bar->visual.fillDirection = FillDirection::RightToLeft;
    CanvasRenderer renderer;
    const UIDrawData& data = renderer.Build(*instance, 400, 200);
    REQUIRE(data.vertexCount >= 8);
    // Background is vertices 0..3; fill is 4..7 and occupies the right quarter.
    CHECK(data.vertices[4].x == Approx(75.0f));
    CHECK(data.vertices[5].x == Approx(100.0f));
    CHECK(renderer.Metrics().quads == 3); // progress background/fill + second image
}

TEST_CASE("Missing image resources are diagnosed and fall back to white texture",
          "[ui][render]") {
    auto instance = MakeVisualCanvas();
    CanvasRenderer renderer;
    const UIDrawData& data = renderer.Build(*instance, 400, 200);
    REQUIRE(data.commandCount == 1);
    CHECK(data.commands[0].texture == 0);
    CHECK(renderer.Metrics().missingResources == 2);
}

TEST_CASE("Rotated Canvas quads preserve pivot and index topology", "[ui][render]") {
    CanvasDrawList list;
    list.Begin(200, 200);
    list.AddQuad(0, {50, 50, 100, 20}, {0, 0, 1, 1}, {255, 255, 255, 255},
                 1.0f, 90.0f, {0.5f, 0.5f});
    const UIDrawData& data = list.Build();
    REQUIRE(data.vertexCount == 4);
    REQUIRE(data.indexCount == 6);
    CHECK(data.vertices[0].x == Approx(110.0f));
    CHECK(data.vertices[0].y == Approx(10.0f));
    CHECK(data.indices[0] == 0);
    CHECK(data.indices[5] == 0);
}

TEST_CASE("Canvas renderer submits native draw data through the engine Renderer contract",
          "[ui][render][integration]") {
    auto instance = MakeVisualCanvas();
    CanvasRenderer canvasRenderer;
    canvasRenderer.Build(*instance, 400, 200,
        [](std::string_view) { return TextureHandle{9}; });
    CapturingRenderer engineRenderer;
    REQUIRE(engineRenderer.BeginFrame());
    canvasRenderer.Submit(engineRenderer);
    engineRenderer.EndFrame();
    CHECK(engineRenderer.called);
    CHECK(engineRenderer.vertexCount == 8);
    CHECK(engineRenderer.commandCount == 1);
}

TEST_CASE("Canvas renderer emits glyph and ellipse geometry", "[ui][render][typography]") {
    auto instance = MakeVisualCanvas();
    Registry& registry = instance->Elements();
    Element* first = registry.Resolve(registry.FindByPath("First").handle);
    first->visual = {};
    first->visual.type = VisualType::Shape;
    first->visual.shape = ShapeType::Ellipse;
    first->visual.color = {10, 20, 30, 255};
    first->text.content = "HP";
    first->text.fontSize = 20;
    first->text.color = {255, 255, 255, 255};
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    const UIDrawData& data = renderer.Build(*instance, 400, 200,
        [](std::string_view) { return TextureHandle{7}; }, &fonts);
    CHECK(renderer.Metrics().glyphs == 2);
    CHECK(renderer.Metrics().missingGlyphs == 0);
    CHECK(data.vertexCount == 26 + 8 + 4); // ellipse + two glyphs + second image
    bool sawFontBatch = false;
    for (u32 i = 0; i < data.commandCount; ++i)
        sawFontBatch |= data.commands[i].texture == 88;
    CHECK(sawFontBatch);
}

TEST_CASE("Text outline adds a ring of glyph quads", "[ui][text][effects]") {
    auto instance = MakeTextCanvas("HP");
    Element* el = ResolveLabel(*instance);
    el->text.outlineEnabled = true;
    el->text.outlineColor = {0, 0, 0, 255};
    el->text.outlineWidth = 2.0f;
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*instance, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().glyphs == 2);            // layout glyphs unchanged
    CHECK(renderer.Metrics().quads == 2 /*fill*/ + 16 /*8*2 outline*/);
}

TEST_CASE("Text shadow and background add bounded quads", "[ui][text][effects]") {
    auto instance = MakeTextCanvas("HP");
    Element* el = ResolveLabel(*instance);
    el->text.shadowEnabled = true;                    // hard shadow: +G
    el->text.backgroundEnabled = true;                // +1
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*instance, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().quads == 1 /*bg*/ + 2 /*shadow*/ + 2 /*fill*/);
}

TEST_CASE("Soft shadow adds a bounded ring of extra copies", "[ui][text][effects]") {
    auto instance = MakeTextCanvas("HP");
    Element* el = ResolveLabel(*instance);
    el->text.shadowEnabled = true;
    el->text.shadowSoftness = 1.0f;  // base copy + fixed 4-offset ring
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*instance, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().quads == 2 /*fill*/ + 2 /*base shadow*/ + 8 /*4 ring * 2 glyphs*/);
}

TEST_CASE("outlineWidth is clamped and empty text emits no effect quads", "[ui][text][effects]") {
    auto empty = MakeTextCanvas("");
    Element* el = ResolveLabel(*empty);
    el->text.outlineEnabled = true;
    el->text.outlineWidth = 999.0f;
    el->text.shadowEnabled = true;
    el->text.backgroundEnabled = true;
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*empty, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().quads == 0);             // nothing to draw for empty text
}

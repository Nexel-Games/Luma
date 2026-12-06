#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <memory>

#include "Luma/UI/CanvasInstance.h"
#include "Luma/UI/CanvasScreenSpace.h"

using namespace Luma;
using namespace Luma::UI;
using Catch::Matchers::WithinRel;

namespace {

// A canvas with one fixed-size box, so its on-screen size is purely a function
// of the scale policy (box size = preferredSize * scale for equal anchors).
std::shared_ptr<const CanvasAsset> MakeBoxAsset() {
    CanvasAsset asset = CanvasAsset::CreateDefault("ScreenHud");
    CanvasElementDefinition box;
    box.id = {asset.assetId.high, 10};
    box.parent = asset.rootId;
    box.type = "Container";
    box.name = "Box";
    box.layout.preferredSize = {200.0f, 100.0f};  // reference-resolution pixels
    box.visual.type = VisualType::Rectangle;
    box.visual.color = {200, 40, 40, 255};
    asset.elements.push_back(box);
    return std::make_shared<const CanvasAsset>(std::move(asset));
}

f32 BoxWidth(CanvasInstance& instance) {
    const ElementHandle handle = instance.Elements().FindByPath("Box").handle;
    REQUIRE(handle);
    return instance.Elements().Resolve(handle)->computedRect.width;
}

}  // namespace

TEST_CASE("Screen-space canvas fills the viewport and emits geometry",
          "[ui][canvas][screenspace]") {
    auto instance = CanvasInstance::Create(MakeBoxAsset());
    REQUIRE(instance);

    LayoutEngine layout;
    CanvasRenderer renderer;
    ScreenSpaceCanvasParams params;
    params.viewportSize = {1280.0f, 720.0f};
    params.referenceResolution = {1920.0f, 1080.0f};
    params.scalePolicy = CanvasScalePolicy::ScaleWithScreenSize;

    const UIDrawData& surface = BuildScreenSpaceCanvas(layout, renderer, *instance, params);

    // Draw data is sized to the viewport, so the Vulkan UI pass maps it to the
    // whole game-view region.
    CHECK(surface.displayWidth == 1280.0f);
    CHECK(surface.displayHeight == 720.0f);
    // The opaque rectangle produced one quad (6 indices).
    CHECK(renderer.Metrics().quads >= 1);
    CHECK(surface.indexCount >= 6);
}

TEST_CASE("Screen-space scale policy drives on-screen size",
          "[ui][canvas][screenspace]") {
    ScreenSpaceCanvasParams params;
    params.viewportSize = {1280.0f, 720.0f};      // 2/3 of the reference on both axes
    params.referenceResolution = {1920.0f, 1080.0f};

    f32 scaledWidth = 0.0f;
    {
        auto instance = CanvasInstance::Create(MakeBoxAsset());
        REQUIRE(instance);
        LayoutEngine layout;
        CanvasRenderer renderer;
        params.scalePolicy = CanvasScalePolicy::ScaleWithScreenSize;
        BuildScreenSpaceCanvas(layout, renderer, *instance, params);
        scaledWidth = BoxWidth(*instance);
    }

    f32 pixelWidth = 0.0f;
    {
        auto instance = CanvasInstance::Create(MakeBoxAsset());
        REQUIRE(instance);
        LayoutEngine layout;
        CanvasRenderer renderer;
        params.scalePolicy = CanvasScalePolicy::ConstantPixelSize;
        BuildScreenSpaceCanvas(layout, renderer, *instance, params);
        pixelWidth = BoxWidth(*instance);
    }

    // ScaleWithScreenSize shrinks the box by the min viewport/reference ratio
    // (2/3); ConstantPixelSize keeps authored pixels.
    CHECK_THAT(scaledWidth, WithinRel(200.0f * (1280.0f / 1920.0f), 0.001f));
    CHECK_THAT(pixelWidth, WithinRel(200.0f, 0.001f));
    CHECK(pixelWidth > scaledWidth);
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/UI/LayoutEngine.h"

using Catch::Approx;
using namespace Luma::UI;

namespace {
ElementHandle Add(Registry& registry, ElementHandle parent, std::string name,
                  float width = 100.0f, float height = 30.0f) {
    auto created = registry.CreateElement("Panel", parent, name);
    REQUIRE(created);
    Element* element = registry.Resolve(created.handle);
    element->layout.preferredSize = {width, height};
    return created.handle;
}
}

TEST_CASE("Reference scaling is stable across target aspect ratios", "[ui][layout]") {
    struct Scenario { float width, height, expectedScale; };
    const Scenario scenarios[] = {
        {1920, 1080, 1.0f}, {2560, 1080, 1.0f}, {1440, 1080, 0.75f}, {1080, 1920, 0.5625f}};
    for (const auto& scenario : scenarios) {
        Registry registry;
        ElementHandle child = Add(registry, registry.Root(), "Centered", 100, 50);
        Element* element = registry.Resolve(child);
        element->rectTransform.anchorMin = {0.5f, 0.5f};
        element->rectTransform.anchorMax = {0.5f, 0.5f};
        REQUIRE(registry.InvalidateLayout(child) == RegistryError::None);
        LayoutEngine layout;
        auto result = layout.Update(registry, {{scenario.width, scenario.height}, {1920, 1080}});
        CHECK(result.scale == Approx(scenario.expectedScale));
        const Rect rect = registry.Resolve(child)->computedRect;
        CHECK(rect.width == Approx(100.0f * scenario.expectedScale));
        CHECK(rect.height == Approx(50.0f * scenario.expectedScale));
        CHECK(rect.x + rect.width * 0.5f == Approx(scenario.width * 0.5f));
        CHECK(rect.y + rect.height * 0.5f == Approx(scenario.height * 0.5f));
    }
}

TEST_CASE("Safe area constrains the root Canvas", "[ui][layout]") {
    Registry registry;
    LayoutEngine layout;
    LayoutContext context{{1000, 600}, {1000, 600}, {20, 30, 40, 50}};
    auto result = layout.Update(registry, context);
    CHECK(result.rootRect.x == 20.0f);
    CHECK(result.rootRect.y == 30.0f);
    CHECK(result.rootRect.width == 940.0f);
    CHECK(result.rootRect.height == 520.0f);
    CHECK(registry.Resolve(registry.Root())->computedRect.width == 940.0f);
}

TEST_CASE("Horizontal and vertical containers distribute fixed and flexible children",
          "[ui][layout][containers]") {
    Registry registry;
    Element* root = registry.Resolve(registry.Root());
    root->layout.type = LayoutType::Horizontal;
    root->layout.padding = {10, 10, 10, 10};
    root->layout.spacing = 10;
    ElementHandle fixed = Add(registry, registry.Root(), "Fixed", 100, 20);
    ElementHandle flexible = Add(registry, registry.Root(), "Flexible", 10, 20);
    registry.Resolve(flexible)->layout.flex = 1.0f;
    REQUIRE(registry.InvalidateLayout(registry.Root()) == RegistryError::None);
    LayoutEngine layout;
    layout.Update(registry, {{400, 100}, {400, 100}, {}, CanvasScalePolicy::ConstantPixelSize});
    CHECK(registry.Resolve(fixed)->computedRect == Rect{10, 10, 100, 80});
    CHECK(registry.Resolve(flexible)->computedRect == Rect{120, 10, 270, 80});

    root = registry.Resolve(registry.Root());
    root->layout.type = LayoutType::Vertical;
    registry.Resolve(fixed)->layout.preferredSize = {20, 20};
    registry.Resolve(flexible)->layout.flex = 1.0f;
    REQUIRE(registry.InvalidateLayout(registry.Root()) == RegistryError::None);
    layout.Update(registry, {{100, 200}, {100, 200}, {}, CanvasScalePolicy::ConstantPixelSize});
    const Rect verticalFixed = registry.Resolve(fixed)->computedRect;
    const Rect verticalFlexible = registry.Resolve(flexible)->computedRect;
    CHECK(verticalFixed.x == Approx(10));
    CHECK(verticalFixed.y == Approx(10));
    CHECK(verticalFixed.width == Approx(80));
    CHECK(verticalFixed.height == Approx(20));
    CHECK(verticalFlexible.x == Approx(10));
    CHECK(verticalFlexible.y == Approx(40));
    CHECK(verticalFlexible.width == Approx(80));
    CHECK(verticalFlexible.height == Approx(150));
}

TEST_CASE("Grid and wrap containers arrange children deterministically", "[ui][layout][containers]") {
    Registry registry;
    Element* root = registry.Resolve(registry.Root());
    root->layout.type = LayoutType::Grid;
    root->layout.gridColumns = 2;
    root->layout.spacing = 10;
    ElementHandle a = Add(registry, registry.Root(), "A", 60, 20);
    ElementHandle b = Add(registry, registry.Root(), "B", 60, 20);
    ElementHandle c = Add(registry, registry.Root(), "C", 60, 20);
    REQUIRE(registry.InvalidateLayout(registry.Root()) == RegistryError::None);
    LayoutEngine layout;
    layout.Update(registry, {{210, 110}, {210, 110}, {}, CanvasScalePolicy::ConstantPixelSize});
    CHECK(registry.Resolve(a)->computedRect == Rect{0, 0, 100, 50});
    CHECK(registry.Resolve(b)->computedRect == Rect{110, 0, 100, 50});
    CHECK(registry.Resolve(c)->computedRect == Rect{0, 60, 100, 50});

    root = registry.Resolve(registry.Root());
    root->layout.type = LayoutType::Wrap;
    REQUIRE(registry.InvalidateLayout(registry.Root()) == RegistryError::None);
    layout.Update(registry, {{130, 100}, {130, 100}, {}, CanvasScalePolicy::ConstantPixelSize});
    const Rect wrapA = registry.Resolve(a)->computedRect;
    const Rect wrapB = registry.Resolve(b)->computedRect;
    const Rect wrapC = registry.Resolve(c)->computedRect;
    CHECK(wrapA.x == Approx(0));
    CHECK(wrapA.y == Approx(0));
    CHECK(wrapA.width == Approx(60));
    CHECK(wrapA.height == Approx(20));
    CHECK(wrapB.x == Approx(70));
    CHECK(wrapB.y == Approx(0));
    CHECK(wrapB.width == Approx(60));
    CHECK(wrapB.height == Approx(20));
    CHECK(wrapC.x == Approx(0));
    CHECK(wrapC.y == Approx(30));
    CHECK(wrapC.width == Approx(60));
    CHECK(wrapC.height == Approx(20));
}

TEST_CASE("Size and aspect constraints preserve pivot", "[ui][layout]") {
    Registry registry;
    ElementHandle child = Add(registry, registry.Root(), "Preview", 400, 300);
    Element* element = registry.Resolve(child);
    element->rectTransform.anchorMin = {0.5f, 0.5f};
    element->rectTransform.anchorMax = {0.5f, 0.5f};
    element->layout.maximumSize = {200, 200};
    element->layout.aspectRatio = 16.0f / 9.0f;
    REQUIRE(registry.InvalidateLayout(child) == RegistryError::None);
    LayoutEngine layout;
    layout.Update(registry, {{800, 600}, {800, 600}, {}, CanvasScalePolicy::ConstantPixelSize});
    const Rect rect = registry.Resolve(child)->computedRect;
    CHECK(rect.width == Approx(200.0f));
    CHECK(rect.height == Approx(112.5f));
    CHECK(rect.x + rect.width * 0.5f == Approx(400.0f));
    CHECK(rect.y + rect.height * 0.5f == Approx(300.0f));
}

TEST_CASE("Unchanged layout is reused until invalidated or resized", "[ui][layout][invalidation]") {
    Registry registry;
    ElementHandle child = Add(registry, registry.Root(), "Item");
    LayoutEngine layout;
    LayoutContext context{{800, 600}, {800, 600}};
    CHECK(layout.Update(registry, context).recomputed);
    const auto reused = layout.Update(registry, context);
    CHECK_FALSE(reused.recomputed);
    CHECK(reused.arrangedElements == 0);

    registry.Resolve(child)->layout.preferredSize.x = 200;
    REQUIRE(registry.InvalidateLayout(child) == RegistryError::None);
    CHECK(layout.Update(registry, context).recomputed);
    context.viewportSize.x = 900;
    CHECK(layout.Update(registry, context).recomputed);
}

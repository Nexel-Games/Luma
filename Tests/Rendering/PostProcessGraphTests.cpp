#include <catch2/catch_test_macros.hpp>

#include "Vulkan/PostProcess/PostProcessGraph.h"

using namespace Luma;

namespace {
// A no-op execute callback; the ordering/barrier logic under test never runs it.
auto noExec = [](VkCommandBuffer, PostFxResources&) {};
}  // namespace

TEST_CASE("Graph orders a producer before its consumer", "[rendering][postfx]") {
    PostProcessGraph g;
    g.RegisterResource({"x", VK_FORMAT_R16G16B16A16_SFLOAT, 8, 8});
    // Insert consumer first to prove ordering is by dependency, not insertion.
    g.AddPass("B", {"x"}, {"out"}, noExec);
    g.AddPass("A", {}, {"x"}, noExec);

    const auto order = g.ResolveOrder();
    REQUIRE_FALSE(g.HasError());
    REQUIRE(order.size() == 2);
    REQUIRE(order[0] == "A");
    REQUIRE(order[1] == "B");
}

TEST_CASE("Graph plans a read-after-write layout transition", "[rendering][postfx]") {
    PostProcessGraph g;
    g.RegisterResource({"x", VK_FORMAT_R16G16B16A16_SFLOAT, 8, 8});
    g.AddPass("A", {}, {"x"}, noExec);
    g.AddPass("B", {"x"}, {"out"}, noExec);

    const auto barriers = g.PlanBarriers();
    REQUIRE_FALSE(g.HasError());
    REQUIRE(barriers.size() == 1);
    REQUIRE(barriers[0].resource == "x");
    REQUIRE(barriers[0].from == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    REQUIRE(barriers[0].to == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    REQUIRE(barriers[0].passIndex == 1);  // consumer B is at resolved index 1
}

TEST_CASE("Graph rejects a cycle with a diagnostic", "[rendering][postfx]") {
    PostProcessGraph g;
    g.RegisterResource({"x", VK_FORMAT_R16G16B16A16_SFLOAT, 8, 8});
    g.RegisterResource({"y", VK_FORMAT_R16G16B16A16_SFLOAT, 8, 8});
    g.AddPass("A", {"y"}, {"x"}, noExec);
    g.AddPass("B", {"x"}, {"y"}, noExec);

    const auto order = g.ResolveOrder();
    REQUIRE(order.empty());
    REQUIRE(g.HasError());
}

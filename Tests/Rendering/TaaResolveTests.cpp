#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Vulkan/PostProcess/TaaResolve.h"

using namespace Luma;
using Catch::Approx;

TEST_CASE("History inside the neighborhood AABB is unchanged", "[rendering][postfx]") {
    Math::Vec3 history{0.4f, 0.5f, 0.6f};
    Math::Vec3 lo{0.0f, 0.0f, 0.0f};
    Math::Vec3 hi{1.0f, 1.0f, 1.0f};
    Math::Vec3 c = ClipHistoryToNeighborhood(history, lo, hi);
    REQUIRE(c.x == Approx(0.4f));
    REQUIRE(c.y == Approx(0.5f));
    REQUIRE(c.z == Approx(0.6f));
}

TEST_CASE("History outside the AABB is clipped onto the box", "[rendering][postfx]") {
    Math::Vec3 history{2.0f, -1.0f, 0.5f};
    Math::Vec3 lo{0.2f, 0.1f, 0.0f};
    Math::Vec3 hi{0.8f, 0.9f, 1.0f};
    Math::Vec3 c = ClipHistoryToNeighborhood(history, lo, hi);
    REQUIRE(c.x >= 0.2f);
    REQUIRE(c.x <= 0.8f);
    REQUIRE(c.y >= 0.1f);
    REQUIRE(c.y <= 0.9f);
    REQUIRE(c.z == Approx(0.5f));  // already inside on z
}

TEST_CASE("TAA with zero history weight returns the current color", "[rendering][postfx]") {
    Math::Vec3 current{0.3f, 0.7f, 0.2f};
    Math::Vec3 history{0.9f, 0.1f, 0.8f};
    Math::Vec3 lo{0.0f, 0.0f, 0.0f};
    Math::Vec3 hi{1.0f, 1.0f, 1.0f};
    Math::Vec3 r = ResolveTaaColor(current, history, lo, hi, 0.0f);
    REQUIRE(r.x == Approx(current.x));
    REQUIRE(r.y == Approx(current.y));
    REQUIRE(r.z == Approx(current.z));
}

TEST_CASE("TAA blends clipped history toward current by weight", "[rendering][postfx]") {
    Math::Vec3 current{0.0f, 0.0f, 0.0f};
    Math::Vec3 history{1.0f, 1.0f, 1.0f};
    Math::Vec3 lo{0.0f, 0.0f, 0.0f};
    Math::Vec3 hi{1.0f, 1.0f, 1.0f};  // history stays at 1 (inside box)
    Math::Vec3 r = ResolveTaaColor(current, history, lo, hi, 0.5f);
    REQUIRE(r.x == Approx(0.5f));  // mix(current, history, 0.5)
}

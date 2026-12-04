#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

#include "Vulkan/PostProcess/Velocity.h"

using namespace Luma;
using Catch::Approx;

namespace {
Math::Mat4 ViewProj(const Math::Vec3& eye) {
    // Camera looking down -Z from `eye`, standard perspective.
    Math::Mat4 proj = Math::Perspective(0.9f, 16.0f / 9.0f, 0.1f, 500.0f);
    Math::Mat4 view = Math::LookAt(eye, eye + Math::Vec3{0.0f, 0.0f, -1.0f},
                                   Math::Vec3{0.0f, 1.0f, 0.0f});
    return proj * view;
}
}  // namespace

TEST_CASE("Static point with a static camera has zero velocity", "[rendering][postfx]") {
    Math::Mat4 vp = ViewProj(Math::Vec3{0.0f, 0.0f, 0.0f});
    Math::Vec4 world{0.0f, 0.0f, -5.0f, 1.0f};
    Math::Vec2 v = ScreenVelocity(world, vp, vp);
    REQUIRE(v.x == Approx(0.0f).margin(1e-5));
    REQUIRE(v.y == Approx(0.0f).margin(1e-5));
}

TEST_CASE("Horizontal camera pan yields horizontal-only velocity", "[rendering][postfx]") {
    Math::Mat4 cur = ViewProj(Math::Vec3{0.0f, 0.0f, 0.0f});
    Math::Mat4 prev = ViewProj(Math::Vec3{1.0f, 0.0f, 0.0f});  // last frame camera was to the right
    Math::Vec4 world{0.0f, 0.0f, -5.0f, 1.0f};                 // point on the horizontal centerline

    Math::Vec2 v = ScreenVelocity(world, cur, prev);
    REQUIRE(std::fabs(v.x) > 1e-3f);                // responds to camera motion
    REQUIRE(v.y == Approx(0.0f).margin(1e-4));      // pure horizontal pan -> no vertical velocity
}

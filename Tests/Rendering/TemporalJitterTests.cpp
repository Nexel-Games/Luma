#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Vulkan/PostProcess/TemporalJitter.h"

using namespace Luma;
using Catch::Approx;

TEST_CASE("Halton base 2 and 3 match known values", "[rendering][postfx]") {
    REQUIRE(Halton(1, 2) == Approx(0.5f));
    REQUIRE(Halton(2, 2) == Approx(0.25f));
    REQUIRE(Halton(3, 2) == Approx(0.75f));
    REQUIRE(Halton(1, 3) == Approx(1.0f / 3.0f));
    REQUIRE(Halton(2, 3) == Approx(2.0f / 3.0f));
}

TEST_CASE("Jitter offset is sub-pixel and periodic with period 8", "[rendering][postfx]") {
    for (u64 i = 0; i < 16; ++i) {
        Math::Vec2 o = JitterOffsetPixels(i);
        REQUIRE(o.x >= -0.5f);
        REQUIRE(o.x <= 0.5f);
        REQUIRE(o.y >= -0.5f);
        REQUIRE(o.y <= 0.5f);
    }
    Math::Vec2 a = JitterOffsetPixels(3);
    Math::Vec2 b = JitterOffsetPixels(3 + 8);
    REQUIRE(a.x == Approx(b.x));
    REQUIRE(a.y == Approx(b.y));
}

TEST_CASE("ApplyJitter shifts projection by the NDC-equivalent, nothing else", "[rendering][postfx]") {
    const u32 W = 1920, H = 1080;
    Math::Mat4 proj = Math::Perspective(0.9f, static_cast<f32>(W) / H, 0.1f, 500.0f);
    Math::Mat4 jittered = ApplyJitter(proj, Math::Vec2{0.5f, 0.0f}, W, H);

    // Column-major: (row0,col2) lives at m[2*4+0] = m[8]; horizontal clip shift.
    REQUIRE(jittered.m[8] == Approx(proj.m[8] + 2.0f * 0.5f / static_cast<f32>(W)));
    // Vertical term (row1,col2) = m[9] unchanged for an x-only offset.
    REQUIRE(jittered.m[9] == Approx(proj.m[9]));
    // Scale terms untouched.
    REQUIRE(jittered.m[0] == Approx(proj.m[0]));
    REQUIRE(jittered.m[5] == Approx(proj.m[5]));
}

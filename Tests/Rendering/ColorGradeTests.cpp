#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Vulkan/PostProcess/ColorGrade.h"

using namespace Luma;
using Catch::Approx;

namespace {
GradeParams Neutral() {
    GradeParams p;
    p.enabled = true;
    p.saturation = 1.0f;
    p.contrast = 1.0f;
    p.gamma = 1.0f;
    p.tint = Math::Vec3{1.0f, 1.0f, 1.0f};
    p.temperature = 0.0f;
    p.tintStrength = 0.0f;
    return p;
}
f32 Luma709(const Math::Vec3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
}  // namespace

TEST_CASE("Neutral grading returns the input", "[rendering][postfx]") {
    Math::Vec3 in{0.3f, 0.6f, 0.2f};
    Math::Vec3 out = ApplyColorGrade(in, Neutral());
    REQUIRE(out.x == Approx(in.x).margin(1e-5));
    REQUIRE(out.y == Approx(in.y).margin(1e-5));
    REQUIRE(out.z == Approx(in.z).margin(1e-5));
}

TEST_CASE("Saturation 0 yields a grey of equal luminance", "[rendering][postfx]") {
    GradeParams p = Neutral();
    p.saturation = 0.0f;
    Math::Vec3 in{0.3f, 0.6f, 0.2f};
    Math::Vec3 out = ApplyColorGrade(in, p);
    REQUIRE(out.x == Approx(out.y).margin(1e-5));  // grey
    REQUIRE(out.y == Approx(out.z).margin(1e-5));
    REQUIRE(Luma709(out) == Approx(Luma709(in)).margin(1e-4));  // luminance preserved
}

TEST_CASE("Disabled grading bypasses even non-neutral params", "[rendering][postfx]") {
    GradeParams p = Neutral();
    p.enabled = false;
    p.saturation = 0.0f;
    p.contrast = 2.0f;
    p.gamma = 2.2f;
    Math::Vec3 in{0.3f, 0.6f, 0.2f};
    Math::Vec3 out = ApplyColorGrade(in, p);
    REQUIRE(out.x == Approx(in.x));
    REQUIRE(out.y == Approx(in.y));
    REQUIRE(out.z == Approx(in.z));
}

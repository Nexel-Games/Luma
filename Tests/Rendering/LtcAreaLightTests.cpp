#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

#include "Luma/Math/Math.h"
#include "Vulkan/Lighting/LtcAreaLight.h"

using namespace Luma;
using namespace Luma::Ltc;
using Catch::Approx;

namespace {
Math::Vec3 Up() { return {0, 1, 0}; }
}  // namespace

TEST_CASE("SphereDiffuse collapses to the punctual term at radius 0", "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up(), center(0, 4, 0);
    f32 d2 = 16.0f;  // distance^2
    Math::Vec3 L = Math::Normalize(center - P);
    f32 expected = std::max(Math::Dot(N, L), 0.0f) / d2;  // == 1/16 (straight overhead)
    CHECK(SphereDiffuse(N, P, center, 0.0f) == Approx(expected));
    // Off to the side, still the punctual cosine/d^2 at radius 0.
    Math::Vec3 c2(3, 4, 0);
    Math::Vec3 L2 = Math::Normalize(c2 - P);
    f32 exp2 = std::max(Math::Dot(N, L2), 0.0f) / Math::Dot(c2 - P, c2 - P);
    CHECK(SphereDiffuse(N, P, c2, 0.0f) == Approx(exp2));
}

TEST_CASE("Negative source radius is treated as zero (no NaN)", "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up(), center(0, 4, 0);
    f32 zero = SphereDiffuse(N, P, center, 0.0f);
    f32 neg = SphereDiffuse(N, P, center, -2.0f);
    CHECK(std::isfinite(neg));
    CHECK(neg == Approx(zero));
}

TEST_CASE("LineDiffuse reduces to the punctual term for a zero-length segment",
          "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up(), p(0, 4, 0);
    CHECK(LineDiffuse(N, P, p, p, 0.0f) == Approx(SphereDiffuse(N, P, p, 0.0f)));
    CHECK(std::isfinite(LineDiffuse(N, P, Math::Vec3(-2, 4, 0), Math::Vec3(2, 4, 0), 0.1f)));
}

TEST_CASE("RectDiffuseFormFactor is zero when the rect is entirely below the surface",
          "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up();
    // A quad a unit *below* the tangent plane (negative y): no light reaches a
    // surface facing up.
    Math::Vec3 quad[4] = {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}};
    CHECK(RectDiffuseFormFactor(N, P, quad) == Approx(0.0f).margin(1e-4));
}

TEST_CASE("RectDiffuseFormFactor approaches 1 for a plane filling the hemisphere",
          "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up();
    const f32 H = 5000.0f;  // huge quad at height 1 => fills the upper hemisphere
    Math::Vec3 quad[4] = {{-H, 1, -H}, {H, 1, -H}, {H, 1, H}, {-H, 1, H}};
    CHECK(RectDiffuseFormFactor(N, P, quad) == Approx(1.0f).margin(0.02f));
}

TEST_CASE("RectDiffuseFormFactor is in (0,1) overhead and falls off with distance",
          "[rendering][lighting]") {
    Math::Vec3 P(0, 0, 0), N = Up();
    Math::Vec3 near[4] = {{-0.5f, 1, -0.5f}, {0.5f, 1, -0.5f}, {0.5f, 1, 0.5f}, {-0.5f, 1, 0.5f}};
    Math::Vec3 far[4] = {{-0.5f, 4, -0.5f}, {0.5f, 4, -0.5f}, {0.5f, 4, 0.5f}, {-0.5f, 4, 0.5f}};
    f32 nff = RectDiffuseFormFactor(N, P, near);
    f32 fff = RectDiffuseFormFactor(N, P, far);
    CHECK(nff > 0.0f);
    CHECK(nff < 1.0f);
    CHECK(fff < nff);  // farther rect contributes less
    CHECK(fff > 0.0f);
}

// Copyright (c) 2026 Brickstar Games. All rights reserved.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "Luma/Math/Math.h"
#include "Luma/Math/Quat.h"
#include "Luma/Rig/RigMath.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::Rig;

TEST_CASE("RigMath vec3 round-trips", "[rig][rigmath]") {
    glm::vec3 g{1.5f, -2.0f, 3.25f};
    Math::Vec3 l = ToLuma(g);
    REQUIRE(l.x == Approx(1.5f));
    REQUIRE(l.y == Approx(-2.0f));
    REQUIRE(l.z == Approx(3.25f));

    glm::vec3 back = ToGlm(l);
    REQUIRE(back.x == Approx(g.x));
    REQUIRE(back.y == Approx(g.y));
    REQUIRE(back.z == Approx(g.z));
}

TEST_CASE("RigMath mat4 preserves column-major layout (no transpose)", "[rig][rigmath]") {
    // Translation lands in the 4th column (m[12..14]) for a column-major matrix.
    glm::mat4 g = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 20.0f, 30.0f));
    Math::Mat4 l = ToLuma(g);
    REQUIRE(l.m[0] == Approx(1.0f));
    REQUIRE(l.m[5] == Approx(1.0f));
    REQUIRE(l.m[10] == Approx(1.0f));
    REQUIRE(l.m[15] == Approx(1.0f));
    REQUIRE(l.m[12] == Approx(10.0f));
    REQUIRE(l.m[13] == Approx(20.0f));
    REQUIRE(l.m[14] == Approx(30.0f));

    // +90 deg about Z: column 0 (image of +X) is (0,1,0,0); a transpose bug would
    // instead put +1 at m[4]. This pins orientation, not just numeric round-trip.
    glm::mat4 rz = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0, 0, 1));
    Math::Mat4 lrz = ToLuma(rz);
    REQUIRE(lrz.m[0] == Approx(0.0f).margin(1e-5));
    REQUIRE(lrz.m[1] == Approx(1.0f).margin(1e-5));
    REQUIRE(lrz.m[4] == Approx(-1.0f).margin(1e-5));
    REQUIRE(lrz.m[5] == Approx(0.0f).margin(1e-5));

    // Round-trip back to glm.
    glm::mat4 back = ToGlm(l);
    REQUIRE(back[3][0] == Approx(10.0f));
    REQUIRE(back[3][1] == Approx(20.0f));
    REQUIRE(back[3][2] == Approx(30.0f));
}

TEST_CASE("RigMath quat converts and rotates per Luma convention", "[rig][rigmath]") {
    glm::quat g = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    Math::Quat l = ToLuma(g);
    // Component order (x,y,z,w): 90 deg about +Y -> (0, sin45, 0, cos45).
    REQUIRE(l.x == Approx(0.0f).margin(1e-5));
    REQUIRE(l.y == Approx(0.70710678f).margin(1e-5));
    REQUIRE(l.z == Approx(0.0f).margin(1e-5));
    REQUIRE(l.w == Approx(0.70710678f).margin(1e-5));

    // Luma convention: a positive angle about +Y sends +X toward -Z.
    Math::Vec3 r = l.Rotate(Math::Vec3{1.0f, 0.0f, 0.0f});
    REQUIRE(r.x == Approx(0.0f).margin(1e-5));
    REQUIRE(r.y == Approx(0.0f).margin(1e-5));
    REQUIRE(r.z == Approx(-1.0f).margin(1e-5));
}

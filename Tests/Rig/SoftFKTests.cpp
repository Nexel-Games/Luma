#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>

#include "Luma/Math/Math.h"
#include "Luma/Math/Quat.h"
#include "Luma/Math/Transform.h"
#include "Luma/Rig/SoftFK.h"

using namespace Luma;
using Catch::Matchers::WithinAbs;

namespace {

Math::Mat4 YawWorld(f32 degrees, const Math::Vec3& pos) {
    return Math::Translate(pos) * Math::Quat::FromAxisAngle({0, 1, 0}, Math::Radians(degrees)).ToMat4();
}

// Rotation angle (radians, 0..pi) between two world transforms' orientations.
f32 AngleBetween(const Math::Mat4& a, const Math::Mat4& b) {
    Math::Vec3 ta, sa, tb, sb;
    Math::Quat qa, qb;
    REQUIRE(Math::DecomposeTRS(a, ta, qa, sa));
    REQUIRE(Math::DecomposeTRS(b, tb, qb, sb));
    Math::Quat d = qb * Math::Quat{-qa.x, -qa.y, -qa.z, qa.w};
    return 2.0f * std::acos(std::min(std::abs(d.w), 1.0f));
}

}  // namespace

TEST_CASE("Soft FK distributes a rotation down the chain by decaying share", "[rig][softfk]") {
    // Driven joint at (0,2,0), parent at (0,1,0) (a neck over a chest, say).
    const Math::Vec3 drivenPos{0.0f, 2.0f, 0.0f};
    const Math::Vec3 parentPos{0.0f, 1.0f, 0.0f};
    std::array<Math::Mat4, 2> chain{YawWorld(0.0f, drivenPos), YawWorld(0.0f, parentPos)};
    std::array<Math::Mat4, 2> out{};

    // Turn the driven joint +40 deg about Y, strength 0.5.
    const Math::Mat4 desired = YawWorld(40.0f, drivenPos);
    Rig::SoftFKDistribute(chain, desired, 0.5f, out);

    // The driven joint ends at the requested orientation.
    CHECK_THAT(AngleBetween(chain[0], out[0]), WithinAbs(Math::Radians(40.0f), 1e-3f));
    // gFrac(1) = 0.5*(1 - 1/2) = 0.25, so the parent takes 25% of 40 = 10 deg.
    CHECK_THAT(AngleBetween(chain[1], out[1]), WithinAbs(Math::Radians(10.0f), 1e-3f));
}

TEST_CASE("Soft FK is symmetric and never snaps the long way", "[rig][softfk]") {
    // This reproduces the reported bug: one turn direction used to extract a
    // >180 deg angle with a flipped axis and snapped the body the long way.
    // The driven joint already faces +90 deg; we turn it to -170 deg. The raw
    // delta is -260 deg (its quaternion has w < 0); the shortest arc is +100.
    const Math::Vec3 drivenPos{0.0f, 2.0f, 0.0f};
    const Math::Vec3 parentPos{0.0f, 1.0f, 0.0f};
    std::array<Math::Mat4, 2> chain{YawWorld(90.0f, drivenPos), YawWorld(90.0f, parentPos)};
    std::array<Math::Mat4, 2> out{};

    const Math::Mat4 desired = YawWorld(-170.0f, drivenPos);
    Rig::SoftFKDistribute(chain, desired, 0.5f, out);

    // The parent must take the SHORT-arc share (25% of 100 = 25 deg), not the
    // long way (25% of 260 = 65 deg) that caused the snap.
    CHECK_THAT(AngleBetween(chain[1], out[1]), WithinAbs(Math::Radians(25.0f), 1e-2f));
    CHECK(AngleBetween(chain[1], out[1]) < Math::Radians(90.0f));  // definitely not the long way

    // And the opposite turn (+90 -> +170, raw delta +80) is the mirror: 20% ...
    // actually 25% of 80 = 20 deg. Confirms left/right are handled the same way.
    std::array<Math::Mat4, 2> chain2{YawWorld(90.0f, drivenPos), YawWorld(90.0f, parentPos)};
    std::array<Math::Mat4, 2> out2{};
    Rig::SoftFKDistribute(chain2, YawWorld(170.0f, drivenPos), 0.5f, out2);
    CHECK_THAT(AngleBetween(chain2[1], out2[1]), WithinAbs(Math::Radians(20.0f), 1e-2f));
}

TEST_CASE("Soft FK at strength 0 rotates only the driven joint", "[rig][softfk]") {
    const Math::Vec3 drivenPos{0.0f, 2.0f, 0.0f};
    const Math::Vec3 parentPos{0.0f, 1.0f, 0.0f};
    std::array<Math::Mat4, 2> chain{YawWorld(0.0f, drivenPos), YawWorld(0.0f, parentPos)};
    std::array<Math::Mat4, 2> out{};
    Rig::SoftFKDistribute(chain, YawWorld(40.0f, drivenPos), 0.0f, out);
    CHECK_THAT(AngleBetween(chain[0], out[0]), WithinAbs(Math::Radians(40.0f), 1e-3f));
    CHECK_THAT(AngleBetween(chain[1], out[1]), WithinAbs(0.0f, 1e-4f));  // parent untouched
}

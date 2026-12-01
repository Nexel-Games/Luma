#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <array>

namespace Luma::CRXSH::Collision {

struct ContactPoint {
    Math::Vec3 position{Math::Vec3::zero()}; // World space position
    Math::Vec3 normal{Math::Vec3::unitY()};  // Points from body A towards body B
    Real penetrationDepth{0.0f};            // Positive when penetrating
};

struct ContactManifold {
    BodyHandle bodyA;
    BodyHandle bodyB;
    std::array<ContactPoint, 4> points{};
    uint8_t pointCount{0};
    bool isSensor{false};

    constexpr void addPoint(const ContactPoint& pt) noexcept {
        if (pointCount < 4) {
            points[pointCount++] = pt;
        } else {
            // Keep deepest contact
            points[0] = pt;
        }
    }

    constexpr void clear() noexcept {
        pointCount = 0;
        isSensor = false;
    }

    [[nodiscard]] constexpr bool hasContact() const noexcept {
        return pointCount > 0;
    }
};

} // namespace Luma::CRXSH::Collision

#pragma once

#include <Luma/CRXSH/Common/Config.hpp>

namespace Luma::CRXSH::Collision {

struct CollisionFilter {
    uint32_t layer{1};
    uint32_t mask{0xFFFFFFFF};
    bool isSensor{false};

    [[nodiscard]] constexpr bool shouldCollide(const CollisionFilter& other) const noexcept {
        return (layer & other.mask) != 0 && (other.layer & mask) != 0;
    }

    constexpr bool operator==(const CollisionFilter& other) const noexcept = default;
};

} // namespace Luma::CRXSH::Collision

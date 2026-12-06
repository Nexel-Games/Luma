#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <functional>

namespace Luma::CRXSH {

template <typename Tag>
struct Handle {
    uint32_t index{0xFFFFFFFF};
    uint32_t generation{0};

    [[nodiscard]] constexpr bool isValid() const noexcept {
        return index != 0xFFFFFFFF;
    }

    constexpr void reset() noexcept {
        index = 0xFFFFFFFF;
        generation = 0;
    }

    constexpr bool operator==(const Handle& other) const noexcept = default;
    constexpr auto operator<=>(const Handle& other) const noexcept = default;
};

struct BodyTag {};
using BodyHandle = Handle<BodyTag>;
constexpr BodyHandle NullBodyHandle{};

struct SoftBodyTag {};
using SoftBodyHandle = Handle<SoftBodyTag>;
constexpr SoftBodyHandle NullSoftBodyHandle{};

struct ClothTag {};
using ClothHandle = Handle<ClothTag>;
constexpr ClothHandle NullClothHandle{};

} // namespace Luma::CRXSH

namespace std {
template <typename Tag>
struct hash<Luma::CRXSH::Handle<Tag>> {
    size_t operator()(const Luma::CRXSH::Handle<Tag>& handle) const noexcept {
        return (static_cast<size_t>(handle.index) << 32) | static_cast<size_t>(handle.generation);
    }
};
} // namespace std

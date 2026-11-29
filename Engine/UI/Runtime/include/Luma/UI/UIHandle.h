#pragma once

#include "Luma/Core/Types.h"

namespace Luma::UI {

struct ElementHandle {
    static constexpr u32 kInvalidSlot = ~0u;

    u64 instance = 0;
    u32 slot = kInvalidSlot;
    u32 generation = 0;

    bool IsValid() const {
        return instance != 0 && slot != kInvalidSlot && generation != 0;
    }
    explicit operator bool() const { return IsValid(); }
    bool operator==(const ElementHandle&) const = default;
};

}  // namespace Luma::UI

#pragma once

#include "Luma/Core/Types.h"

// Engine API version. Language bindings and serialized XGraph assets check this
// to confirm they target a compatible API contract. The API is additive within
// a major version; a breaking change to an existing function's identity or
// signature bumps the major.

namespace Luma::API {

struct ApiVersion {
    u32 major = 1;
    u32 minor = 0;
    u32 patch = 0;

    constexpr u64 Packed() const {
        return (static_cast<u64>(major) << 32) | (static_cast<u64>(minor) << 16) |
               static_cast<u64>(patch);
    }
    constexpr bool operator==(const ApiVersion& o) const { return Packed() == o.Packed(); }
    constexpr bool operator<(const ApiVersion& o) const { return Packed() < o.Packed(); }
};

constexpr ApiVersion kApiVersion{1, 0, 0};

// A consumer built against `required` is compatible with the running API when
// they share a major version and the running minor is at least the required
// one (additive compatibility).
constexpr bool IsCompatible(ApiVersion required, ApiVersion running = kApiVersion) {
    return required.major == running.major &&
           (running.minor > required.minor ||
            (running.minor == required.minor && running.patch >= required.patch) ||
            running.minor >= required.minor);
}

}  // namespace Luma::API

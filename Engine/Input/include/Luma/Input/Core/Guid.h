#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "Luma/Core/Types.h"

// 128-bit stable identifier for authored input elements (Action Maps, Actions,
// Bindings, Control Schemes). Required by the spec so that renaming an element
// never invalidates serialized references to it (spec §10, §16). Distinct from
// the engine's content-addressed AssetId: these ids are authoring identities
// generated once and then persisted verbatim.

namespace Luma::Input {

struct Guid {
    u8 bytes[16]{};

    constexpr Guid() noexcept = default;

    bool IsValid() const noexcept {
        for (u8 b : bytes)
            if (b != 0) return true;
        return false;
    }

    bool operator==(const Guid& o) const noexcept {
        for (usize i = 0; i < 16; ++i)
            if (bytes[i] != o.bytes[i]) return false;
        return true;
    }
    bool operator!=(const Guid& o) const noexcept { return !(*this == o); }
    bool operator<(const Guid& o) const noexcept;

    // Random (version-4) generation for newly authored elements.
    static Guid Generate();

    // Canonical 8-4-4-4-12 lowercase hex string ("00000000-0000-0000-0000-
    // 000000000000" for an invalid/zero guid).
    std::string ToString() const;
    // Parses the canonical form; returns an invalid (zero) guid on any
    // malformed input (spec §10: handle corrupted / invalid identifiers).
    static Guid FromString(std::string_view s);

    // Deterministic guid synthesized from a stable key — used by asset
    // templates and tests to produce reproducible ids without randomness.
    static Guid FromKey(std::string_view key);
};

usize HashOf(const Guid& g) noexcept;

}  // namespace Luma::Input

namespace std {
template <>
struct hash<Luma::Input::Guid> {
    size_t operator()(const Luma::Input::Guid& g) const noexcept {
        return Luma::Input::HashOf(g);
    }
};
}  // namespace std

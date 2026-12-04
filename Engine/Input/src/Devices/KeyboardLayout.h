#pragma once

#include <span>
#include <string_view>

#include "Luma/Input/Devices/KeyCodes.h"

// Single source of truth for the keyboard layout: the set of keys the Keyboard
// device exposes, their control-path tokens, display labels, and picker
// categories (spec §39). Both KeyboardDevice (to build controls) and KeyCodes
// (KeyControlToken / KeyDisplayName lookups) read this one table, so the layout
// is defined exactly once. Module-private header (src/).

namespace Luma::Input {

struct KeyLayoutEntry {
    Key key;
    std::string_view token;        // path token, e.g. "w", "space"
    std::string_view displayName;  // label, e.g. "W", "Space"
    std::string_view category;     // picker group, e.g. "Letters"
};

std::span<const KeyLayoutEntry> KeyboardLayoutTable() noexcept;

}  // namespace Luma::Input

#include "Luma/Input/Devices/KeyCodes.h"

#include <array>

#include "KeyboardLayout.h"

namespace Luma::Input {

std::string_view KeyControlToken(Key key) noexcept {
    for (const KeyLayoutEntry& e : KeyboardLayoutTable())
        if (e.key == key) return e.token;
    return {};
}

std::string_view KeyDisplayName(Key key) noexcept {
    for (const KeyLayoutEntry& e : KeyboardLayoutTable())
        if (e.key == key) return e.displayName;
    return {};
}

}  // namespace Luma::Input

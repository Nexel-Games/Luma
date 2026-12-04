#pragma once

#include <string>
#include <string_view>
#include <unordered_map>

#include "Luma/Input/Core/Guid.h"
#include "Luma/Serialization/SerialValue.h"

// User binding overrides stored separately from the authored asset (spec §33):
// users customize controls without modifying project source assets. Overrides
// are keyed by stable binding Guid so they survive renames; a binding that no
// longer exists is simply ignored on load (spec §33 validation).

namespace Luma::Input {

using BindingOverrideMap = std::unordered_map<Guid, std::string>;

inline constexpr u32 kBindingOverridesVersion = 1;

SerialValue SaveBindingOverrides(const BindingOverrideMap& overrides);
BindingOverrideMap LoadBindingOverrides(const SerialValue& value);

std::string SaveBindingOverridesJson(const BindingOverrideMap& overrides);
BindingOverrideMap LoadBindingOverridesJson(std::string_view json);

}  // namespace Luma::Input

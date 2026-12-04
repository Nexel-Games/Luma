#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Input/Asset/InputActionAsset.h"
#include "Luma/Serialization/SerialValue.h"

// Versioned native serialization for the Input Action Asset (spec §10). The
// authoring asset round-trips through SerialValue and JSON. Stable identifiers
// are preserved verbatim so renaming never invalidates references (spec §10).
// Loading is defensive: malformed structure, missing fields, invalid control
// paths, duplicate ids, and unknown enum strings are repaired where possible
// and reported as warnings rather than throwing; only unrecoverable corruption
// fails the load.

namespace Luma::Input {

struct LoadResult {
    bool ok = false;
    InputActionAsset asset;
    std::vector<std::string> warnings;  // non-fatal repairs (spec §10)
    std::string error;                  // set when ok == false
};

// Pure value conversions.
SerialValue ToSerial(const InputActionAsset& asset);
LoadResult FromSerial(const SerialValue& value);

// JSON text (pretty) <-> asset.
std::string SaveToJson(const InputActionAsset& asset);
LoadResult LoadFromJson(std::string_view json);

// File helpers. SaveToFile writes atomically-ish (temp + rename is handled by
// the caller's VFS elsewhere; here it writes directly). Returns false and sets
// `error` on I/O failure.
bool SaveToFile(const InputActionAsset& asset, const std::filesystem::path& path,
                std::string* error = nullptr);
LoadResult LoadFromFile(const std::filesystem::path& path);

// Enum <-> string helpers (shared with the editor).
const char* ToString(InputValueType type) noexcept;  // declared in InputValue.h
InputValueType InputValueTypeFromString(std::string_view s) noexcept;

}  // namespace Luma::Input

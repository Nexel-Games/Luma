#pragma once

#include <string>
#include <vector>

#include "Luma/Input/ActionMaps/ActionMap.h"
#include "Luma/Input/ControlSchemes/ControlScheme.h"
#include "Luma/Input/Core/Guid.h"

// The native Input Action Asset (spec §9) — the complete authored input
// configuration persisted as a `.linput` file. One asset holds any number of
// independent Action Maps plus the asset's Control Schemes. It contains no
// runtime/mutable player state (spec §9, §22).

namespace Luma::Input {

inline constexpr const char* kInputAssetExtension = ".linput";
inline constexpr const char* kInputAssetTypeId = "input-actions";
inline constexpr u32 kInputAssetFormatVersion = 1;

struct InputActionAsset {
    std::string name;
    Guid defaultActionMap;  // id of the map enabled by default (may be invalid)

    std::vector<ActionMap> maps;
    std::vector<ControlScheme> schemes;

    // --- Lookups -----------------------------------------------------------
    ActionMap* FindMap(std::string_view mapName) noexcept;
    const ActionMap* FindMap(std::string_view mapName) const noexcept;
    ActionMap* FindMap(const Guid& mapId) noexcept;
    const ActionMap* FindMap(const Guid& mapId) const noexcept;

    // "Map/Action" resolution used by the public API and runtime.
    InputAction* FindAction(std::string_view mapName, std::string_view actionName) noexcept;
    const InputAction* FindAction(std::string_view mapName, std::string_view actionName) const noexcept;

    ControlScheme* FindScheme(std::string_view schemeName) noexcept;

    usize ActionCount() const noexcept;

    // --- Authoring operations (stable-id preserving) -----------------------
    // Creates a new map with a fresh Guid and a unique name; returns it.
    ActionMap& AddMap(std::string mapName);
    // Creates an action in the given map; returns nullptr if the map is absent.
    InputAction* AddAction(const Guid& mapId, std::string actionName, ActionType type,
                           InputValueType valueType);

    // Removes empty/invalid data and ensures defaultActionMap references an
    // existing map (falls back to the first map). Returns applied fix messages.
    std::vector<std::string> Normalize();
};

}  // namespace Luma::Input

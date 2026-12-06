#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Serialization/SerialValue.h"

// Per-project tags and layers (Config/Layers.json, section
// "Project.TagsAndLayers"). Tags are free-form labels for objects; layers are a
// fixed set of 32 slots (one bit each) used for rendering and collision masks.
// The first few layer slots are reserved by the engine and always named.

namespace Luma::Settings {

inline constexpr std::string_view kLayersConfigFile = "Layers.json";
inline constexpr std::string_view kLayersPageId = "Project.TagsAndLayers";

inline constexpr usize kLayerCount = 32;
// Slots [0, kReservedLayers) are engine-defined and cannot be renamed/cleared.
inline constexpr usize kReservedLayers = 6;

struct LayerSettings {
    std::vector<std::string> tags;                      // user-defined, unique, non-empty
    std::array<std::string, kLayerCount> layers;        // index = bit; "" = unused slot

    LayerSettings();  // installs default tags and reserved layer names

    // Index of `tag`, or -1 when absent.
    int FindTag(std::string_view tag) const;
    bool IsReservedLayer(usize index) const { return index < kReservedLayers; }
};

void Sanitize(LayerSettings& s);  // drops empty/duplicate tags; restores reserved layer names
SerialValue SaveLayers(const LayerSettings& s);
LayerSettings LoadLayers(const SerialValue& section);  // Null/missing -> defaults

// The engine-reserved layer name for slot `index` (< kReservedLayers), else "".
std::string_view ReservedLayerName(usize index);

}  // namespace Luma::Settings

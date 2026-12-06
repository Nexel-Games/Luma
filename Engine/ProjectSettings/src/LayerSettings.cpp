#include "Luma/Settings/LayerSettings.h"

#include <algorithm>

#include "Luma/Settings/SerialHelpers.h"

namespace Luma::Settings {

using namespace detail;

namespace {
const char* const kReservedNames[kReservedLayers] = {
    "Default", "TransparentFX", "IgnoreRaycast", "Water", "UI", "WorldStatic",
};
const char* const kDefaultTags[] = {
    "Untagged", "Player", "MainCamera", "Respawn", "Finish", "EditorOnly",
};
}  // namespace

std::string_view ReservedLayerName(usize index) {
    return index < kReservedLayers ? std::string_view(kReservedNames[index]) : std::string_view{};
}

LayerSettings::LayerSettings() {
    for (const char* t : kDefaultTags) tags.emplace_back(t);
    for (usize i = 0; i < kReservedLayers; ++i) layers[i] = kReservedNames[i];
}

int LayerSettings::FindTag(std::string_view tag) const {
    for (usize i = 0; i < tags.size(); ++i) {
        if (tags[i] == tag) return static_cast<int>(i);
    }
    return -1;
}

void Sanitize(LayerSettings& s) {
    // Reserved layer slots always carry their engine name.
    for (usize i = 0; i < kReservedLayers; ++i) s.layers[i] = kReservedNames[i];
    // Tags: drop empties and duplicates, preserving first-seen order.
    std::vector<std::string> unique;
    for (std::string& tag : s.tags) {
        if (tag.empty()) continue;
        if (tag.size() > 128) tag.resize(128);
        if (std::find(unique.begin(), unique.end(), tag) == unique.end()) unique.push_back(tag);
    }
    s.tags = std::move(unique);
}

SerialValue SaveLayers(const LayerSettings& s) {
    SerialValue out = SerialValue::MakeObject();
    SerialValue tags = SerialValue::MakeArray();
    for (const std::string& t : s.tags) tags.PushBack(t);
    out["tags"] = std::move(tags);
    SerialValue layers = SerialValue::MakeArray();
    for (const std::string& l : s.layers) layers.PushBack(l);
    out["layers"] = std::move(layers);
    return out;
}

LayerSettings LoadLayers(const SerialValue& section) {
    LayerSettings s;
    if (const SerialValue* arr = section.IsObject() ? section.Find("tags") : nullptr;
        arr && arr->IsArray()) {
        s.tags.clear();
        for (const SerialValue& t : arr->Elements()) {
            std::string name = t.AsString();
            if (!name.empty()) s.tags.push_back(std::move(name));
        }
    }
    if (const SerialValue* arr = section.IsObject() ? section.Find("layers") : nullptr;
        arr && arr->IsArray()) {
        const auto& e = arr->Elements();
        for (usize i = 0; i < kLayerCount && i < e.size(); ++i) s.layers[i] = e[i].AsString();
    }
    Sanitize(s);
    return s;
}

}  // namespace Luma::Settings

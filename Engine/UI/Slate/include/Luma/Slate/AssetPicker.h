#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/RHI/Renderer.h"  // TextureHandle
#include "Luma/Slate/Icons.h"

// A reusable asset-reference control for the whole editor: a thumbnail preview, a
// searchable name dropdown (no raw file paths), and Browse / Clear actions — the
// same affordance Unreal gives every object property. Any inspector slot, asset
// window or tool that references an asset should use this instead of a text field
// or a bare combo of paths, so asset selection looks and behaves the same
// everywhere. The control owns no data: callers supply the current value, the
// candidate list (each with its own thumbnail or type icon) and the callbacks.

namespace Luma::Slate {

class Context;

// One selectable entry in an AssetPicker dropdown.
struct AssetPickerItem {
    std::string path;                          // virtual path; the stored value
    std::string name;                          // leaf name shown to the user
    std::function<TextureHandle()> thumbnail;  // optional, evaluated lazily
    Icon icon = Icon::None;                    // fallback when there is no thumbnail
    std::string tooltip;                       // optional; defaults to the path
};

struct AssetPickerDesc {
    std::string label;             // left-column label (e.g. "Animation Blueprint")
    std::string key;               // unique id seed, stable per field+entity
    std::string current;           // current value; empty means "none"
    std::string noneLabel = "None";// shown, dimmed, when current is empty
    Icon typeIcon = Icon::None;    // thumbnail fallback for the current value
    bool searchable = true;
    std::string searchHint = "Search assets";
    bool allowClear = true;        // offer a "None" entry that clears the value
    std::string acceptDropType;    // drag-drop type accepted on the thumbnail ("" = none)

    // Data + actions (all optional except items/onAssign for a functional picker):
    std::function<std::vector<AssetPickerItem>()> items;        // dropdown contents
    std::function<TextureHandle(const std::string&)> thumbnail; // thumb for a path
    std::function<void(const std::string&)> onAssign;           // assign ("" clears)
    std::function<void(const std::string&)> onBrowse;           // reveal in browser
    std::function<void(const std::string&)> onOpen;             // open (double-click)
    std::function<std::string()> selectedAsset;                 // current Content Browser pick
    bool divider = true;                                        // hairline under the row
};

// Draws the picker across [x, x+w] starting at y; label occupies labelWidth on the
// left. Returns the height consumed, so callers can advance their layout cursor.
f32 AssetPicker(Context& ui, f32 x, f32 y, f32 w, f32 labelWidth, const AssetPickerDesc& desc);

}  // namespace Luma::Slate

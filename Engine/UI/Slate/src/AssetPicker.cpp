#include "Luma/Slate/AssetPicker.h"

#include <algorithm>

#include "Luma/Slate/Context.h"
#include "Luma/Slate/DragDrop.h"
#include "Luma/Slate/Menu.h"
#include "Luma/Slate/Theme.h"

namespace Luma::Slate {

f32 AssetPicker(Context& ui, f32 x, f32 y, f32 w, f32 labelWidth, const AssetPickerDesc& d) {
    Theme& t = ui.theme();
    constexpr f32 kThumb = 48.0f;
    constexpr f32 kButton = 22.0f;
    constexpr f32 kGap = 2.0f;

    const bool isNone = d.current.empty();
    const usize slash = d.current.find_last_of('/');
    const std::string name =
        isNone ? d.noneLabel
               : (slash == std::string::npos ? d.current : d.current.substr(slash + 1));
    const std::string key = d.key;

    // Label column, vertically centred against the thumbnail.
    const Rect labelRect{x, y + (kThumb - 18.0f) * 0.5f + 3.0f, labelWidth - 4.0f, 18.0f};
    ui.LabelIn(labelRect, d.label, t.textDim);

    // Thumbnail (hover border; double-click opens the asset).
    const Rect thumb{x + labelWidth, y + 3.0f, kThumb, kThumb};
    const bool thumbHover = thumb.Contains(ui.mouse());
    ui.PanelRoundedBordered(thumb, t.surface2, thumbHover ? t.focusRing : t.outline, t.radius.sm,
                            thumbHover ? t.border.thick : t.border.hairline);
    TextureHandle tex = (!isNone && d.thumbnail) ? d.thumbnail(d.current) : TextureHandle{0};
    if (tex) {
        ui.Image(tex, thumb.Inset(2.0f, 2.0f), Color::RGB(255, 255, 255));
    } else if (d.typeIcon != Icon::None) {
        DrawIcon(ui, {thumb.x + (kThumb - 24.0f) * 0.5f, thumb.y + (kThumb - 24.0f) * 0.5f, 24.0f, 24.0f},
                 d.typeIcon, isNone ? t.textDisabled : t.textDim);
    }
    // Dropping a matching asset onto the thumbnail assigns it (Unreal-style).
    if (!d.acceptDropType.empty()) {
        if (const DragPayload* drop = ui.AcceptDrop(thumb, d.acceptDropType)) {
            if (d.onAssign) d.onAssign(drop->data);
        }
    }
    if (thumbHover && !isNone && ui.mouseDoubleClicked(0) && d.onOpen) d.onOpen(d.current);
    ui.Tooltip(Context::ID(key + ".thumb"), thumb,
               name + (d.onOpen && !isNone ? "\nDouble-click to open it." : ""));

    // Name dropdown: shows the leaf name (never a path) + chevron.
    const f32 cx = thumb.Right() + 6.0f;
    const Rect pick{cx, y + 3.0f, std::max(x + w - cx - 2.0f, 60.0f), kButton};
    const u64 pickId = Context::ID(key + ".pick");
    const bool pickHover = pick.Contains(ui.mouse());
    const bool pickOpen = ui.IsMenuOpen(pickId);
    ui.PanelRoundedBordered(pick, pickHover || pickOpen ? t.surface4 : t.surface3,
                            pickOpen ? t.focusRing : t.outline, t.radius.sm, t.border.hairline);
    ui.LabelIn({pick.x + 8.0f, pick.y, pick.w - 28.0f, pick.h}, name, isNone ? t.textDim : t.text);
    DrawIcon(ui, {pick.Right() - 20.0f, pick.y + 4.0f, 14.0f, 14.0f}, Icon::ChevronDown, t.textDim);
    if (pickHover && ui.mousePressed(0) && !pickOpen) {
        MenuBuilder b;
        b.BeginSection(d.label.empty() ? std::string("Assets") : d.label);
        if (d.allowClear) {
            auto onAssign = d.onAssign;
            b.AddEntry(d.noneLabel, MenuIcon{}, [onAssign] { if (onAssign) onAssign({}); },
                       {.tooltip = "Clear this reference."});
        }
        if (d.items) {
            for (const AssetPickerItem& it : d.items()) {
                auto onAssign = d.onAssign;
                const std::string p = it.path;
                MenuIcon icon = it.thumbnail ? MenuIcon::Thumbnail(it.thumbnail, it.icon)
                                             : MenuIcon(it.icon);
                b.AddEntry(it.name, icon, [onAssign, p] { if (onAssign) onAssign(p); },
                           {.tooltip = it.tooltip.empty() ? it.path : it.tooltip});
            }
        }
        b.EndSection();
        MenuOptions o;
        o.searchable = d.searchable;
        o.searchHint = d.searchHint;
        o.iconSize = 32.0f;
        o.maxHeight = ui.displayHeight() * 0.45f;
        ui.OpenMenuBelow(pickId, pick, b.Build(), o);
    }
    ui.Tooltip(pickId ^ 0x7177ull, pick, isNone ? d.noneLabel : d.current);

    // Action buttons: Use Selected | Browse to Asset | Clear.
    Rect btn{cx, pick.Bottom() + 4.0f, kButton, kButton};
    if (d.selectedAsset) {
        if (ui.IconTextButton(Context::ID(key + ".use"), btn, Icon::UseSelected, {},
                              Color::RGB(255, 255, 255)) &&
            d.onAssign) {
            const std::string sel = d.selectedAsset();
            if (!sel.empty()) d.onAssign(sel);
        }
        ui.Tooltip(Context::ID(key + ".use.tip"), btn,
                   "Use Selected Asset\nAssign the asset selected in the Content Browser.");
        btn.x += kButton + kGap;
    }
    if (d.onBrowse) {
        if (ui.IconTextButton(Context::ID(key + ".browse"), btn, Icon::Browse, {},
                              Color::RGB(255, 255, 255)) &&
            !isNone) {
            d.onBrowse(d.current);
        }
        ui.Tooltip(Context::ID(key + ".browse.tip"), btn, "Browse to Asset\nReveal it in the Content Browser.");
        btn.x += kButton + kGap;
    }
    if (d.allowClear) {
        if (ui.IconTextButton(Context::ID(key + ".clear"), btn, Icon::Reset, {},
                              Color::RGB(255, 255, 255)) &&
            d.onAssign) {
            d.onAssign({});
        }
        ui.Tooltip(Context::ID(key + ".clear.tip"), btn, "Clear\nReset this reference to None.");
    }

    const f32 consumed = kThumb + 6.0f + kButton + 8.0f;
    // Hairline divider under the row, matching the Details-panel property grid.
    if (d.divider) ui.PropertyRowGrid({x, y, w, consumed});
    return consumed;
}

}  // namespace Luma::Slate

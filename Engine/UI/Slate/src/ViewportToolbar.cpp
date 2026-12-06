#include "Luma/Slate/ViewportToolbar.h"

#include "Luma/Slate/Icons.h"

namespace Luma::Slate::ViewportToolbar {
namespace {
u64 g_pressed = 0;
}  // namespace

bool Clicked(Context& ui, u64 id, const Rect& r) {
    const bool hovered = r.Contains(ui.mouse());
    if (hovered && ui.mousePressed(0)) g_pressed = id;
    bool clicked = false;
    if (g_pressed == id && ui.mouseReleased(0)) {
        clicked = hovered;
        g_pressed = 0;
    }
    return clicked;
}

void DrawGlyph(Context& ui, const Rect& box, TextureHandle tex, Icon fallback, Color tint) {
    if (tex) {
        ui.Image(tex, box, tint);
    } else if (fallback != Icon::None) {
        DrawIcon(ui, box, fallback, tint);
    }
}

void PillChrome(Context& ui, const Rect& r, bool hot, bool open, u64 animId) {
    Theme& t = ui.theme();
    const f32 hoverT = ui.Animate(animId ^ 0x7001BA2ull, hot || open, t.motion.hover);
    const Color fill = Mix(t.surface0.WithAlpha(205), t.buttonHover.WithAlpha(235), hoverT);
    ui.drawList().AddRectShadow(r, t.radius.sm, 0.35f, 4.0f);
    ui.drawList().AddRectFilledRounded(r, open ? t.focusRing : t.menu.outline.WithAlpha(200),
                                       t.radius.sm);
    ui.drawList().AddRectFilledRounded(r.Inset(1.0f, 1.0f), fill, t.radius.sm - 1.0f);
}

bool DropPill(Context& ui, u64 id, const Rect& r, TextureHandle tex, Icon icon,
              std::string_view label, bool open, f32 iconW) {
    Theme& t = ui.theme();
    const bool clicked = Clicked(ui, id, r);
    PillChrome(ui, r, r.Contains(ui.mouse()), open, id);
    f32 x = r.x + 7.0f;
    if (tex || icon != Icon::None) {
        DrawGlyph(ui, {x, r.y + (r.h - kPillIcon) * 0.5f, iconW, kPillIcon}, tex, icon, t.text);
        x += iconW + 6.0f;
    }
    const Font& f = ui.uiFont();
    ui.drawList().AddText(f, {x, r.y + (r.h - f.LineHeight()) * 0.5f}, label, t.text);
    DrawIcon(ui, {r.Right() - 20.0f, r.y + (r.h - 14.0f) * 0.5f, 14.0f, 14.0f}, Icon::ChevronDown,
             t.textDim);
    return clicked;
}

f32 DropPillWidth(Context& ui, std::string_view label, f32 iconW) {
    return 7.0f + (iconW > 0.0f ? iconW + 6.0f : 0.0f) + ui.uiFont().Measure(label).x + 8.0f +
           20.0f;
}

bool IconToggle(Context& ui, u64 id, const Rect& r, TextureHandle tex, Icon fallback,
                bool active) {
    Theme& t = ui.theme();
    const bool clicked = Clicked(ui, id, r);
    const bool hot = r.Contains(ui.mouse());
    if (active) {
        ui.drawList().AddRectFilledRounded(r.Inset(2.0f, 2.0f), t.selectionBg, t.radius.sm);
    } else if (hot) {
        ui.drawList().AddRectFilledRounded(r.Inset(2.0f, 2.0f), t.buttonHover, t.radius.sm);
    }
    DrawGlyph(ui,
              {r.x + (r.w - kToolIcon) * 0.5f, r.y + (r.h - kToolIcon) * 0.5f, kToolIcon,
               kToolIcon},
              tex, fallback, active ? t.selectionText : (hot ? t.text : t.textDim));
    return clicked;
}

}  // namespace Luma::Slate::ViewportToolbar

#pragma once

#include <string_view>

#include "Luma/Core/Types.h"
#include "Luma/RHI/Renderer.h"  // TextureHandle
#include "Luma/Slate/Context.h"
#include "Luma/Slate/IconKind.h"

// Luma::Slate::ViewportToolbar - the translucent "pill" controls floating over
// 3D viewports (level viewport, Rig Builder, ...): drop-down pills, square icon
// toggles and the shared pill chrome, so every viewport toolbar looks and
// behaves the same.

namespace Luma::Slate::ViewportToolbar {

constexpr f32 kPillH = 28.0f;     // toolbar row height
constexpr f32 kInset = 8.0f;      // toolbar distance from the viewport edges
constexpr f32 kIconBtnW = 30.0f;  // square icon toggle width
constexpr f32 kToolIcon = 22.0f;  // square tool / snap toggle glyph
constexpr f32 kPillIcon = 18.0f;  // leading icon of a drop-down pill

// Press-then-release inside `r` (one pointer, one press across all toolbars).
bool Clicked(Context& ui, u64 id, const Rect& r);

// Texture `tex` tinted `tint`, else the procedural `fallback` glyph.
void DrawGlyph(Context& ui, const Rect& box, TextureHandle tex, Icon fallback, Color tint);

// Translucent pill background shared by every control.
void PillChrome(Context& ui, const Rect& r, bool hot, bool open, u64 animId);

// Pill with an optional leading icon, a label and a drop-down chevron.
// Returns true on click (the caller opens its menu below `r`).
bool DropPill(Context& ui, u64 id, const Rect& r, TextureHandle tex, Icon icon,
              std::string_view label, bool open, f32 iconW = kPillIcon);
f32 DropPillWidth(Context& ui, std::string_view label, f32 iconW);

// Square icon button; `active` = selected tool / enabled toggle (selection fill).
bool IconToggle(Context& ui, u64 id, const Rect& r, TextureHandle tex, Icon fallback,
                bool active);

}  // namespace Luma::Slate::ViewportToolbar

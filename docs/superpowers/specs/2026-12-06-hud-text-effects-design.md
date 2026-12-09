# HUD Text Effects — Design

**Date:** 2026-12-06
**Status:** Awaiting approval
**Scope:** Add text outline, text shadow, and text background to the UI Canvas, targeted at game HUDs. Renderer uses multi-pass quad replication on the existing bitmap atlas now; data model is designed so a future SDF text pipeline drops in without changing the asset format (Approach C).

## Intent & why

Canvas text today is a flat tinted glyph run with no way to stand out against a busy game scene. HUD labels (score, timer, ammo, pickups, objective text) need to stay legible over arbitrary backgrounds. The three requested effects — **outline**, **drop shadow**, and **background chip** — are the standard, high-impact tools for that, and all three can ship on the current glyph atlas without touching the RHI or shaders.

## Goals

- `TextComponent` gains outline, shadow, and background properties.
- All three render correctly in the game view, the standalone runtime, and the canvas editor preview.
- Properties serialize and round-trip in Canvas Assets, with backward compatibility (old assets load with effects off).
- Properties are editable in the canvas editor inspector, with working undo/redo.
- Effects respect the element's inherited opacity and existing text clipping.

## Non-goals

- SDF text rendering. The data model is designed to accommodate it later; this task does not implement it.
- True gaussian blur on shadow. Shadow softness is approximated with a small number of offset copies.
- Per-glyph / rich-text styling (different effects on spans within one string).
- Outline/shadow on non-text visuals (panels, images) — that is the separate borders/shadow feature from the earlier menu.

## Anti-goals (what would make this a failure)

- Breaking existing saved Canvas Assets, or changing their meaning.
- A frame-time cost that makes paragraph text unusable (effects multiply glyph quad count, so this must stay opt-in and default off).
- Effects that ignore opacity inheritance or leak outside the text clip rect, looking inconsistent with the rest of the canvas.

## Constraints

- Font atlas is a plain `stbtt_BakeFontBitmap` alpha-coverage bitmap baked per pixel size (`RuntimeFontProvider.cpp`), uploaded as white-with-alpha quads tinted at draw time. No SDF, no shader-side distance data.
- Glyphs are drawn one `AddQuad` each in `CanvasRenderer::DrawElement` (`CanvasRenderer.cpp:192`), inside a push/pop clip of the element rect.
- Serialization is manual JSON in `CanvasSerializer.cpp` (no reflection system for UI text). Reader must tolerate missing keys.
- Inspector edits go through `edit([&](auto& e){ ... })` helpers (`color`/`number`/`combo`) in `CanvasEditor.cpp`, which already route through undo/redo.

## Approaches considered

- **A — Multi-pass quad replication on the existing bitmap atlas.** No shader/RHI changes. Outline = redraw glyph ring in N offsets; shadow = redraw offset copies; background = filled rect behind the measured text block. Ships fast; outline clean to ~1–2 px, shadow blur approximated.
- **B — SDF text pipeline.** New bake (`stbtt_GetGlyphSDF`) + a text shader deriving fill/outline/glow from one distance sample. Best quality and scalability; much larger change across RHI, shaders, font bake, and `GlyphMetrics`.
- **C — Hybrid (chosen).** Render with A now, but define the `TextComponent` fields so they are renderer-independent. When SDF (B) lands later, only the renderer changes; the asset format, serializer, and inspector stay the same.

**Chosen: C**, because HUD labels look great with 1–2 px outlines and a hard/soft-ish shadow, this ships without shader work, and no saved canvas has to migrate when SDF arrives.

## Data model (the part decided here)

Extend `TextComponent` in `UITypes.h` with three independently-toggleable effect blocks. All default to disabled so existing content is unchanged.

```cpp
// Outline: a colored stroke around glyphs.
bool  outlineEnabled = false;
Color outlineColor{0, 0, 0, 255};
f32   outlineWidth = 0.0f;        // pixels; clamped to a small max (see below)

// Shadow: an offset, optionally softened, drop shadow behind glyphs.
bool  shadowEnabled = false;
Color shadowColor{0, 0, 0, 160};
Math::Vec2 shadowOffset{1.0f, 1.0f};  // pixels, +x right / +y down
f32   shadowSoftness = 0.0f;          // 0 = hard; >0 = approximated with extra offset copies

// Background: a filled chip behind the measured text block.
bool  backgroundEnabled = false;
Color backgroundColor{0, 0, 0, 128};
Insets backgroundPadding{};            // reuses existing Insets type
```

Rationale for these choices (builder: treat as decided):
- Reuse existing `Color`, `Math::Vec2`, and `Insets` types — no new primitives.
- Separate `*Enabled` bools rather than "width == 0 means off", so a user can keep a configured color/width while toggling the effect, and so defaults are unambiguous.
- `outlineWidth` is clamped in the renderer (proposed max 4 px) because the bitmap-atlas ring technique degrades past that; the clamp is a renderer detail, not stored.
- Background corner radius is **out of scope** here (depends on the rounded-rect renderer feature from the other menu). Background is a plain rect for now.

## Render behavior (the part decided here)

In `CanvasRenderer::DrawElement`, replace the single glyph loop with ordered passes, drawn back-to-front within the existing text clip, all using the element's inherited `opacity`:

1. **Background** (if enabled): one `AddQuad` covering the measured text block (`layout.width`/`layout.height` positioned per alignment) expanded by `backgroundPadding`, in `backgroundColor`. Drawn first so text sits on top.
2. **Shadow** (if enabled): the glyph loop redrawn once at `+shadowOffset` in `shadowColor`. If `shadowSoftness > 0`, a small fixed ring of additional offset copies (e.g. 4) at sub-pixel spacing scaled by softness, with reduced alpha, to fake blur. Count is fixed and documented, not unbounded.
3. **Outline** (if enabled and `outlineWidth > 0`): the glyph loop redrawn in a ring of 8 offsets at radius `outlineWidth` in `outlineColor`.
4. **Fill**: the existing glyph loop in `text.color` (unchanged).

Metrics (`CanvasRenderMetrics.quads`/`glyphs`) will reflect the extra quads; builder should keep counting them honestly.

## Serialization (the part decided here)

In `CanvasSerializer.cpp`, write each new field under the existing `text` object with new keys (`outlineEnabled`, `outlineColor`, `outlineWidth`, `shadowEnabled`, `shadowColor`, `shadowOffsetX`, `shadowOffsetY`, `shadowSoftness`, `backgroundEnabled`, `backgroundColor`, `backgroundPadding` as l/t/r/b). Reader uses the existing `Find(...)`-guarded pattern so absent keys leave defaults → old assets load with every effect off. Colors use the existing `WriteColor`/`ReadColor` helpers; insets follow whatever the serializer already does for `Insets` elsewhere (builder: match the padding pattern already used for `LayoutComponent.padding`).

## Inspector (the part decided here)

In `CanvasEditor.cpp`, under the existing text section (near line 1367), add a collapsible/grouped set of controls using the existing helpers:
- Outline: toggle + `color` + `number("Outline width", 0..4)`.
- Shadow: toggle + `color` + two `number`s for offset X/Y + `number("Softness", 0..N)`.
- Background: toggle + `color` + four `number`s (or a padding helper if one exists) for padding.

All edits go through the existing `edit([&](auto& e){ ... })` path for undo/redo. Match the surrounding control style.

## Left to the builder

- Exact inspector layout/grouping and labels, matching the panel's existing conventions.
- The precise offset ring pattern and the fixed softness-copy count (within the documented approach).
- Whether to factor the glyph-pass loop into a small helper to avoid duplicating the loop body four times (recommended).
- Test coverage: extend the UI tests (`Tests/UI/RenderingTests.cpp`, `CanvasAssetTests.cpp`) to assert (a) effects off by default, (b) serialize round-trip, (c) enabled effects add the expected extra quads, (d) old-asset JSON without the new keys loads with effects off.

## Verification plan

- Build the UI runtime + editor targets (discover actual commands from the repo build).
- Run the UI test suite; add/extend the cases above.
- Visually confirm in the canvas editor preview and the game view that outline, shadow, and background render and respect opacity + clipping.

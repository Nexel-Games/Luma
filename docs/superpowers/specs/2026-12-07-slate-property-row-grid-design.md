# Slate Property-Row Grid — Design

**Date:** 2026-12-07
**Status:** Awaiting approval
**Scope:** Make the Unreal-style Details/Inspector row look (near-black hairline under each property row + a vertical hairline splitting the name and value columns) a **default Slate primitive**, so every details/inspector-style panel draws it the same way. Bring the panels that currently roll their own rows — chiefly the canvas editor — into line, so the look is consistent across the engine.

## Intent & why

The main editor's Inspector/Details panel already matches Unreal's Details panel: each property row has a horizontal `propertyDivider` hairline under it and a vertical hairline at the name/value split. But that drawing lives in `Editor::InspectorRows::Grid` ([InspectorDrawers.cpp:49-53](../../../Editor/Framework/src/InspectorDrawers.cpp)), which is bound to `Scene`/`Entity`. Panels that edit other data — above all the **canvas editor**, which edits `CanvasElementDefinition` through its own `row()` helper — cannot reuse it, so they draw plain rows with no grid and the engine looks inconsistent. The fix is to move the *drawing* down into Slate (data-agnostic), route the existing conformers through it, and adopt it in the stragglers.

**Why Slate specifically:** the look must survive beyond first-party panels. A plugin that ships its own editor — a details panel, or a panel that lists/outlines objects — should inherit the horizontal+vertical divider grid and the header strips for free, with no bespoke drawing, just by using Slate. That is only possible if the primitive is a Slate default, not an Editor/Framework helper plugins don't depend on.

## Goals

- A reusable, data-agnostic Slate primitive that draws the property-row grid (horizontal + optional vertical hairline) using `theme().propertyDivider`.
- A matching Slate primitive for the panel-header hairline (`theme().separator`), as the World Outliner uses under its header.
- The canvas editor's inspector rows and panel headers use these primitives — the visible inconsistency is gone.
- The existing canonical drawer (`InspectorRows::Grid`) and other bespoke grid drawers delegate to the Slate primitive, so there is one implementation.
- No visual change to any panel that already conforms (main Inspector included) — pixel parity.

## Non-goals

- Zebra / alternating row striping. (Considered and declined below.)
- Redesigning row heights, spacing, or column widths in any panel. Each panel keeps its current metrics; only the hairlines are added/retargeted.
- Converting panels that do not draw property rows (viewport, graph editors, content browser, etc.).
- Changing `theme().propertyDivider` / `theme().separator` colors.

## Anti-goals (what would make this a failure)

- The main Inspector shifting by even a pixel after `InspectorRows::Grid` is re-pointed at the Slate primitive.
- A primitive so specific to one panel's layout that the next panel can't use it (the whole point is reuse).
- Grid lines bleeding outside a panel's clip, or drawn for off-screen rows in a way that looks wrong.

## Constraints

- `theme().propertyDivider` = "Details-panel row grid lines (near black)"; `theme().separator` = "hairline between sections". Both already exist ([Theme.h:140-141](../../../Engine/UI/Slate/include/Luma/Slate/Theme.h)).
- `Slate::Context` already offers `Panel(Rect, Color)` and `theme()`; the primitives are thin wrappers over `Panel`.
- `InspectorRows::Grid(top, h, divX)` draws `{panelLeft, top+h-1, panelRight-panelLeft, 1}` and, if `divX > panelLeft`, `{divX, top, 1, h-1}`. The Slate primitive must reproduce this exactly for parity.
- The canvas editor's `row()` ([CanvasEditor.cpp:1077](../../../Editor/CanvasEditor/src/CanvasEditor.cpp)) advances `y` by a 31px pitch with a 24px cell; its name column is `min(102, body.w*0.46)`.

## Approaches considered

- **A — Slate primitive, delegate + adopt (chosen).** Add `Context::PropertyRowGrid` and `Context::HeaderSeparator`. Re-point `InspectorRows::Grid` at the primitive (parity), adopt in the canvas editor (fix), and delegate the other bespoke grid drawers to it (DRY). One implementation, incremental call-site changes.
- **B — Shared helper in Editor/Framework, not Slate.** Keep it above Slate. Rejected: the user asked for it to be a Slate default ("make this into the slate… something by default"), and Slate is where other panels' drawing primitives already live.
- **C — Zebra striping instead of grid lines.** Rejected: the chosen look is hairline grid lines (the Details-panel grid in the reference screenshot), not alternating bands. The World Outliner keeps its own striping; this task does not touch it.

## The primitive (decided here)

Add to `Slate::Context` (declared in `Context.h` near the other `Panel*` widgets, defined in `Context.cpp`):

```cpp
// Default details/inspector row grid: a near-black hairline along the bottom
// of the row band, plus a vertical hairline at dividerX when it lies inside
// the band (the name/value column split). Uses theme().propertyDivider.
void PropertyRowGrid(const Rect& band, f32 dividerX = 0.0f);

// A 1px theme().separator hairline along the bottom edge of a panel header.
void HeaderSeparator(const Rect& header);
```

Behavior (exact, for parity with `InspectorRows::Grid`):
- `PropertyRowGrid`: `Panel({band.x, band.Bottom()-1, band.w, 1}, propertyDivider)`; if `dividerX > band.x` then `Panel({dividerX, band.y, 1, band.h-1}, propertyDivider)`.
- `HeaderSeparator`: `Panel({header.x, header.Bottom()-1, header.w, 1}, separator)`.

## Rollout (decided here)

1. **Add** the two primitives.
2. **Parity:** `InspectorRows::Grid(top, h, divX)` becomes `ui.PropertyRowGrid({panelLeft, top, panelRight-panelLeft, h}, divX)`. Same rects → main Inspector unchanged. This is the regression guard.
3. **Canvas editor (the visible fix):**
   - `row()` draws `PropertyRowGrid` across the row band `{body.x, rowTop, body.w-9, pitch}` with `dividerX = body.x + labelW`.
   - Panel headers use `HeaderSeparator`: under the inspector's page-selector combo, under the library search box, under the timeline controls, and at the top of the hierarchy list. (Exact Y per panel is the builder's call, matching each header's existing layout.)
4. **DRY (no visual change):** re-point the other bespoke grid drawers that already draw `propertyDivider` by hand (`EditorScreen`, `AnimationBlueprintDetails`, `AnimationBlueprintPreview`) at `PropertyRowGrid` where the rects are identical. If any site's rect differs from the primitive's contract, leave it and note it rather than changing its look.

## Left to the builder

- The precise per-panel header-separator Y in the canvas editor, matching each header's current layout.
- Whether `row()` draws the divider across the 31px pitch or the 24px cell — pick whichever makes a continuous, evenly-spaced grid (pitch, most likely), and keep it consistent.
- The DRY delegations in step 4 are opportunistic: do the ones that are exact, skip and note any that aren't.

## Verification plan

- Build Slate + the editor targets.
- Run the Slate and editor test suites (`[slate]`, `[ui]`, canvas/editor tags). If Slate has a draw-capturing test context, add a unit test asserting `PropertyRowGrid` emits the expected one or two `Panel` rects (with and without a divider); otherwise follow the existing convention (these drawers are currently verified visually/by build).
- Confirm by eye: main Inspector unchanged; canvas editor now shows the grid + header strips.

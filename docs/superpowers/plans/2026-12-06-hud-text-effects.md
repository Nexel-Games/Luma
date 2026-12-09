# HUD Text Effects Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add opt-in text outline, drop shadow, and background chip to UI Canvas text, rendered via multi-pass quad replication on the existing bitmap glyph atlas, targeted at game HUDs.

**Architecture:** New renderer-independent fields on `TextComponent` (Approach C). The renderer draws text in four ordered passes (background → shadow → outline → fill) inside the existing text clip, all honoring inherited opacity. Serialization is additive and backward-compatible; the inspector exposes the fields through the existing undo-routed edit helpers.

**Tech Stack:** C++ / Luma UI runtime, stb_truetype bitmap font atlas, Catch2 v3 tests, CMake (Ninja Multi-Config) + MSVC.

**Spec:** `docs/superpowers/specs/2026-12-06-hud-text-effects-design.md`

## Global Constraints

- Every new `TextComponent` effect field defaults to **off / zero**, so existing saved Canvas Assets load unchanged.
- Serializer reader must tolerate missing keys (use the existing `Find(...)`-guarded pattern); never require a new key.
- Reuse existing types only: `Color`, `Math::Vec2`, `Insets`. No new primitive types.
- Effects render inside the existing text clip rect and multiply by inherited `opacity`, exactly like the current fill pass.
- `outlineWidth` is clamped in the renderer to a max of **4.0 px** (not stored).
- Build config for verification: **Development**. Build: `Scripts/Build.ps1`. Test: `Scripts/Test.ps1` (ctest; filter UI with `ctest --test-dir build -C Development -R UI --output-on-failure`).

## Review Focus

- **Old asset with no effect keys** → loads with all effects off (covered: Task 1 round-trip + missing-key test).
- **Effects enabled but text empty** → no background/shadow/outline quads emitted, no crash (covered: Task 2).
- **`outlineWidth` above the 4 px cap, or negative** → clamped, never produces runaway quad counts (covered: Task 2).
- **Shadow softness = 0 vs > 0** → hard shadow emits one copy, soft emits the fixed extra copies, both bounded (covered: Task 2).
- **Opacity inheritance** → effect quads fade with the element/parent opacity like fill (covered: Task 2).

---

### Task 1: Data model + serialization

**Files:**
- Modify: `Engine/UI/Runtime/include/Luma/UI/UITypes.h` (extend `TextComponent`)
- Modify: `Engine/UI/Runtime/src/CanvasSerializer.cpp` (write ~line 151–158, read ~line 228–240)
- Test: `Tests/UI/CanvasAssetTests.cpp`

**Interfaces:**
- Produces: `TextComponent` fields —
  `bool outlineEnabled`, `Color outlineColor`, `f32 outlineWidth`,
  `bool shadowEnabled`, `Color shadowColor`, `Math::Vec2 shadowOffset`, `f32 shadowSoftness`,
  `bool backgroundEnabled`, `Color backgroundColor`, `Insets backgroundPadding`.
  Defaults per spec (outlineColor black/255a, shadowColor {0,0,0,160}, shadowOffset {1,1}, backgroundColor {0,0,0,128}, everything else off/zero).

- [ ] **Step 1: Write the failing round-trip test**

Add to `Tests/UI/CanvasAssetTests.cpp` a test that sets effect fields on an element's `text`, saves, loads, and compares:

```cpp
TEST_CASE("Text effect fields round-trip through serialization", "[canvas][text]") {
    CanvasAsset source = CanvasAsset::CreateDefault("Effects");
    CanvasElementDefinition el;
    el.id = {source.assetId.high, 10};
    el.parent = source.rootId;
    el.type = "Text";
    el.text.content = "HP";
    el.text.outlineEnabled = true;
    el.text.outlineColor = {10, 20, 30, 255};
    el.text.outlineWidth = 2.0f;
    el.text.shadowEnabled = true;
    el.text.shadowColor = {1, 2, 3, 200};
    el.text.shadowOffset = {2.0f, 3.0f};
    el.text.shadowSoftness = 1.5f;
    el.text.backgroundEnabled = true;
    el.text.backgroundColor = {4, 5, 6, 180};
    el.text.backgroundPadding = {1.0f, 2.0f, 3.0f, 4.0f};
    source.elements.push_back(el);

    std::string json = CanvasSerializer::SaveToString(source);
    CanvasAsset loaded;
    std::string error;
    REQUIRE(CanvasSerializer::LoadFromString(loaded, json, &error));
    const CanvasElementDefinition& got = loaded.elements.back();
    CHECK(got.text.outlineEnabled);
    CHECK(got.text.outlineColor == Color{10, 20, 30, 255});
    CHECK(got.text.outlineWidth == Approx(2.0f));
    CHECK(got.text.shadowEnabled);
    CHECK(got.text.shadowOffset.x == Approx(2.0f));
    CHECK(got.text.shadowOffset.y == Approx(3.0f));
    CHECK(got.text.shadowSoftness == Approx(1.5f));
    CHECK(got.text.backgroundEnabled);
    CHECK(got.text.backgroundColor == Color{4, 5, 6, 180});
    CHECK(got.text.backgroundPadding.left == Approx(1.0f));
    CHECK(got.text.backgroundPadding.bottom == Approx(4.0f));
}

TEST_CASE("Text without effect keys loads with effects off", "[canvas][text]") {
    CanvasAsset source = CanvasAsset::CreateDefault("Legacy");
    std::string json = CanvasSerializer::SaveToString(source);
    // json has no effect keys because source leaves them default; reload and confirm defaults.
    CanvasAsset loaded;
    std::string error;
    REQUIRE(CanvasSerializer::LoadFromString(loaded, json, &error));
    for (const auto& e : loaded.elements) {
        CHECK_FALSE(e.text.outlineEnabled);
        CHECK_FALSE(e.text.shadowEnabled);
        CHECK_FALSE(e.text.backgroundEnabled);
    }
}
```

- [ ] **Step 2: Run the tests to verify they fail**

Run: `Scripts/Test.ps1` (or `ctest --test-dir build -C Development -R UI --output-on-failure`)
Expected: FAIL — `outlineEnabled` etc. are not members of `TextComponent` (compile error).

- [ ] **Step 3: Add the fields to `TextComponent`**

In `UITypes.h`, append the fields listed in Interfaces to `TextComponent`, with the spec defaults. Keep `operator`-free (struct already aggregate). Confirm `Color::operator==` exists (it does) for the test comparisons.

- [ ] **Step 4: Write + read the fields in `CanvasSerializer.cpp`**

In the text-writing block (~line 151) add keys: `outlineEnabled`, `outlineColor` (via `WriteColor`), `outlineWidth`, `shadowEnabled`, `shadowColor`, `shadowOffsetX`, `shadowOffsetY`, `shadowSoftness`, `backgroundEnabled`, `backgroundColor`, and `backgroundPadding` as `left/top/right/bottom` floats. In the reader (~line 228) read each with a `Find(...)` guard mirroring the existing fields; match the `Insets` read style used for `LayoutComponent.padding` elsewhere in this file.

- [ ] **Step 5: Run the tests to verify they pass**

Run: `ctest --test-dir build -C Development -R UI --output-on-failure`
Expected: PASS.

- [ ] **Step 6: Commit**

```bash
git add Engine/UI/Runtime/include/Luma/UI/UITypes.h Engine/UI/Runtime/src/CanvasSerializer.cpp Tests/UI/CanvasAssetTests.cpp
git commit -m "feat(ui): add text outline/shadow/background fields with serialization"
```

---

### Task 2: Multi-pass text rendering

**Files:**
- Modify: `Engine/UI/Runtime/src/CanvasRenderer.cpp` (`DrawElement`, text block ~line 183–199)
- Test: `Tests/UI/RenderingTests.cpp`

**Interfaces:**
- Consumes: the `TextComponent` effect fields from Task 1.
- Produces: no new public API. Behavior: `CanvasRenderMetrics.quads` increases by the effect passes; `glyphs` is unchanged (still counts laid-out glyphs once).

**Pass order & quad accounting (decided — implementer writes the loop):**
Draw back-to-front inside the existing `PushClip(computedRect)`:
1. Background (if `backgroundEnabled`): **1** quad over the measured text block expanded by `backgroundPadding`.
2. Shadow (if `shadowEnabled`): glyph loop once at `+shadowOffset` → **G** quads; if `shadowSoftness > 0`, **4** extra ring copies → **4G** quads.
3. Outline (if `outlineEnabled && outlineWidth > 0`): glyph loop in an **8**-offset ring at `clamp(outlineWidth, 0, 4)` → **8G** quads.
4. Fill: existing glyph loop → **G** quads.

where `G = layout.glyphs.size()`. Recommend extracting a `DrawGlyphRun(layout, offsetX, offsetY, color, opacity)` helper to avoid duplicating the loop four times.

- [ ] **Step 1: Write the failing render tests**

Add to `Tests/UI/RenderingTests.cpp`, following the existing text test (`first->text.content = "HP"`, `Metrics().glyphs == 2`). Build on the same `RenderFontProvider` and 2-glyph string so `G = 2`:

```cpp
TEST_CASE("Text outline adds a ring of glyph quads", "[ui][text][effects]") {
    auto instance = MakeTextCanvas("HP");            // helper mirroring existing text setup
    Element* el = /* resolve the text element */;
    el->text.outlineEnabled = true;
    el->text.outlineColor = {0, 0, 0, 255};
    el->text.outlineWidth = 2.0f;
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*instance, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().glyphs == 2);           // layout glyphs unchanged
    CHECK(renderer.Metrics().quads == 2 /*fill*/ + 16 /*8*2 outline*/);
}

TEST_CASE("Text shadow and background add bounded quads", "[ui][text][effects]") {
    auto instance = MakeTextCanvas("HP");
    Element* el = /* resolve */;
    el->text.shadowEnabled = true;                   // hard shadow: +G
    el->text.backgroundEnabled = true;               // +1
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*instance, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().quads == 1 /*bg*/ + 2 /*shadow*/ + 2 /*fill*/);
}

TEST_CASE("outlineWidth is clamped and empty text emits no effect quads", "[ui][text][effects]") {
    auto empty = MakeTextCanvas("");
    Element* el = /* resolve */;
    el->text.outlineEnabled = true; el->text.outlineWidth = 999.0f;
    el->text.shadowEnabled = true; el->text.backgroundEnabled = true;
    RenderFontProvider fonts;
    CanvasRenderer renderer;
    renderer.Build(*empty, 400, 200, {}, &fonts);
    CHECK(renderer.Metrics().quads == 0);            // nothing to draw for empty text
}
```

If no reusable text-canvas helper exists, add a small `MakeTextCanvas(const char* content)` in the test file's anonymous namespace, modeled on `MakeVisualCanvas`, that returns an instance with one Text element and exposes/resolves it. (Implementer's call how to reach the live `Element*`; the existing tests show the resolve pattern.)

- [ ] **Step 2: Run the tests to verify they fail**

Run: `ctest --test-dir build -C Development -R UI --output-on-failure`
Expected: FAIL — only fill quads are emitted today (e.g. outline test gets 2, expects 18).

- [ ] **Step 3: Implement the passes in `DrawElement`**

Replace the single glyph loop (`CanvasRenderer.cpp:192`) with the four ordered passes above, using the `DrawGlyphRun` helper. Compute the background rect from the measured block (`layout.width`/`layout.height`) positioned per the text alignment within `computedRect`, expanded by `backgroundPadding`. Skip every pass when `layout.glyphs` is empty (background too — no text means no chip). Clamp `outlineWidth` to `[0, 4]`. All quads use the already-computed inherited `opacity`.

- [ ] **Step 4: Run the tests to verify they pass**

Run: `ctest --test-dir build -C Development -R UI --output-on-failure`
Expected: PASS (all UI tests, including the existing render/glyph cases, still green).

- [ ] **Step 5: Commit**

```bash
git add Engine/UI/Runtime/src/CanvasRenderer.cpp Tests/UI/RenderingTests.cpp
git commit -m "feat(ui): render text outline, shadow, and background passes"
```

---

### Task 3: Inspector controls

**Files:**
- Modify: `Editor/CanvasEditor/src/CanvasEditor.cpp` (text section ~line 1367–1372)

**Interfaces:**
- Consumes: Task 1 `TextComponent` fields; the existing `color(...)`, `number(...)`, `combo(...)`, and `edit([&](auto& e){...})` helpers (undo/redo already routed through `edit`).

This task has no unit test (editor is immediate-mode UI); verification is build + the manual check below. It is a separate reviewer gate because it can be rejected independently of the renderer.

- [ ] **Step 1: Add the effect controls**

Under the existing text controls (after "Wrap", ~line 1372), add three toggled groups, each gated by a bool control bound through `edit`:
- **Outline:** enable toggle → `outlineEnabled`; `color("Outline color", ...)` → `outlineColor`; `number("Outline width", ..., 0, 4, 0.1)` → `outlineWidth`.
- **Shadow:** enable toggle → `shadowEnabled`; `color("Shadow color", ...)` → `shadowColor`; `number("Shadow X"/"Shadow Y", ...)` → `shadowOffset.x`/`.y`; `number("Softness", ..., 0, 8, 0.1)` → `shadowSoftness`.
- **Background:** enable toggle → `backgroundEnabled`; `color("Background color", ...)` → `backgroundColor`; four `number`s (or the existing padding helper, if one is used for layout padding) → `backgroundPadding` l/t/r/b.

Use the `ColorTarget` pattern already present (see the `color(...)` usage at line 1249) — add new `ColorTarget` entries for outline/shadow/background that return the matching `element.text.*` reference, mirroring the existing `ColorTarget::Text` case near line 811. Match the surrounding control style and labels.

- [ ] **Step 2: Build the editor**

Run: `Scripts/Build.ps1` (config Development)
Expected: editor target compiles with no errors.

- [ ] **Step 3: Manual verification**

Open the canvas editor, select a Text element, toggle each effect:
- Outline/shadow/background appear in the preview and in the game view.
- Undo/redo reverts each change (confirms `edit` routing).
- Effects fade with element opacity and stay within the text clip.

- [ ] **Step 4: Commit**

```bash
git add Editor/CanvasEditor/src/CanvasEditor.cpp
git commit -m "feat(editor): expose text outline/shadow/background in canvas inspector"
```

---

## Notes for the executor

- `MakeTextCanvas` and the `Element*` resolve in Task 2 mirror existing patterns in `Tests/UI/RenderingTests.cpp`; reuse rather than invent.
- If the build fails with "MSVC environment not available," it is likely a transient VS-installer rewrite of `vcvars64.bat` — retry once (see build memory).
- After Task 3, update the beta roadmap (`docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md`) only if this changes a tracked UI capability/status, per AGENTS.md.

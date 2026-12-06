# Luma Engine — Landscape System

Unreal-style terrain for Luma: a streaming, tiled height field with an
interactive sculpt/paint editor mode and a procedural "auto material" that
blends textures by height and slope.

> **Status:** in active development. The core data model, World Partition
> streaming, sculpting, the auto-material pipeline, undo/redo and the editor
> mode are implemented and used. Several tools shipped in the icon pack
> (hydro erosion, visibility holes, mirror, copy/paste, retopologize) are
> planned and not yet wired — see [Known limitations](#known-limitations) and
> [FutureFeatures.md](FutureFeatures.md).

---

## 1. Overview

A Luma landscape is a single scene actor (`LandscapeComponent`) that owns one
shared height field. The field is divided into square **components**;
components are grouped into **streaming proxies** (World Partition cells). At
runtime only the proxies near the viewer are resident, and each resident
component is drawn at a distance-based level of detail.

The analogy to Unreal: `LandscapeComponent` ≈ `ALandscape`, a streaming proxy ≈
`ALandscapeStreamingProxy`, and the editor's **Manage / Sculpt / Paint** tabs
mirror Unreal's Landscape mode.

| Concern | Lives in | Key types |
|---|---|---|
| Height field, sampling, raycast, sculpt math | `Engine/Terrain` | `Terrain::TerrainData`, `Terrain::SculptBrush`, `Terrain::BrushFalloffType` |
| Height serialization | `Engine/Terrain` | `Terrain::TerrainIO::EncodeHeights` / `DecodeHeights` |
| Streaming residency / LOD policy | `Engine/Terrain` | `Terrain::ComputeDesiredCells`, `Terrain::CellState` |
| Scene data (the actor) | `Engine/Scene` | `LandscapeComponent`, `LandscapeLayer` |
| Auto material graph | `Engine/Material` | `LandscapeMaterialSpec`, `BuildLandscapeMaterial`, `ReadLandscapeMaterialSpec` |
| Material graph nodes | `Engine/Material/Graph` | `LandscapeLayerCoords`, `LandscapeAutoLayerWeights`, `LandscapeLayerBlend` |
| Runtime: decode, stream, sculpt, mesh, overlays | `Editor/LumaEditor` | `Editor::LandscapeSystem` |
| Undo/redo | `Editor/LumaEditor` | `Editor::EditorHistory` |
| Editor panel (Manage/Sculpt/Paint) | `Editor/panels/Landscape` | `Editor::Panels::LandscapePanel` |

---

## 2. Data model

### 2.1 The height field

`TerrainData` holds a flat `std::vector<u16>` of heights, row-major, one sample
per grid vertex:

```
index(vx, vy) = vy * VertsX + vx
```

A `u16` is a normalized height around a midpoint (`kHeightMidpoint`, flat =
mid-range). It maps to a world height through the component's `heightScale`:

```
normalized = (raw - midpoint) / (midpoint)      // [-1, 1]
worldHeight = normalized * heightScale           // metres
```

### 2.2 Layout (`LandscapeComponent`)

| Field | Meaning |
|---|---|
| `sectionSize` | Quads per component side (7, 15, 31, 63, 127, 255). |
| `componentsX`, `componentsY` | Component count on each axis. |
| `quadSize` | Metres per quad (before the actor's scale). |
| `heightScale` | Metres spanned by the full `u16` height range. |
| `gridSize` | Components per streaming proxy, per axis (World Partition). |
| `regionSize` | Region size in components (World Partition bookkeeping). |
| `streamingDistance` | Load radius for proxies, in metres. |
| `material` | Virtual path of the landscape material (`""` = default). |
| `heightData` | Base64 of the `u16` height field (see §6). |
| `layers` | Hand-painted weight layers (empty until added). |
| `revision` | Transient mesh-invalidation counter (not serialized). |

Derived sizes:

```
VertsX = componentsX * sectionSize + 1
VertsY = componentsY * sectionSize + 1
ExtentX = componentsX * sectionSize * quadSize   // metres, pre-scale
```

The field is **shared** across all components — components are windows into one
height map, so edits at a component seam stay watertight.

### 2.3 Components and proxies (World Partition)

- A **component** is `sectionSize × sectionSize` quads: the unit of meshing and
  LOD.
- A **streaming proxy** (World Partition cell) is `gridSize × gridSize`
  components: the unit of residency.
- Each frame, proxies within `streamingDistance` of the viewer are resident;
  the rest are released. Resident components get a mesh at a distance-based LOD,
  with a **skirt** (a downward apron on the outer edge) that hides cracks
  between neighbouring LODs. Skirts are single-sided (outward only) so the
  underside of the terrain is not doubled.

---

## 3. Runtime — `Editor::LandscapeSystem`

Owned by the editor; drives one landscape per level. Per frame
`Update(scene, renderer, viewer)`:

1. Finds the landscape actor; on a change, releases every uploaded mesh.
2. `SyncTerrain` — decodes `heightData` into `TerrainData` when the component's
   layout or `revision` changed (see §7 for why this is O(1) in the common
   case); otherwise keeps the live field.
3. Computes the resident proxy/component set (`ComputeDesiredCells`) and a LOD
   per component from camera distance.
4. Builds/releases component meshes to match residency; only components whose
   `revision` changed are rebuilt.

`AppendInstances` then emits one draw instance per resident component with the
landscape's material.

### 3.1 Sculpting

- `Raycast` intersects a ray with the **real height field** (not a flat plane).
- `Stroke(...)` applies one dab of the active brush through
  `Terrain::ApplySculpt`, marks the touched components dirty, and defers the
  height re-encode to `EndStroke` (see §7).
- `ApplyRamp(...)` steps a brush along the two clicked ramp points.

Brush parameters (`LandscapeBrushSettings`): tool, `radius` (m), `strength`
(0–1), `falloff` (0–1), `falloffType`, and `erosionTalusDeg` for the erosion
tool. Falloff curves: **Smooth** (S-curve), **Linear**, **Spherical**, **Tip**.

Sculpt tools, each a `Terrain::SculptMode`:

| Tool | Effect |
|---|---|
| Sculpt | Raise (Shift lowers). |
| Erase | Lower (Shift raises). |
| Smooth | Average neighbouring heights. |
| Flatten | Level toward the height sampled when the stroke started. |
| Ramp | Two points → a straight ramp of brush width. |
| Erosion | Thermal erosion: slopes past the talus angle slump into scree. |
| Noise | Natural variation (Shift subtracts). |

### 3.2 Partition selection & overlays

`DrawOverlays` draws depth-tested lines: the brush ring on the surface, the ramp
segment, and component / proxy borders. The borders are only drawn in the
**Manage** tab (so a finished terrain is clean). In Manage ▸ Select,
`SelectProxyAt` picks the partition cell under the cursor (Shift adds to the
selection) and selected/hovered cells are highlighted instead of the brush ring.

---

## 4. Auto material

The "auto landscape material" is an ordinary Luma graph material (`.lmat`) built
to a fixed template, so it opens and edits in the Material Editor like any
other, yet the Landscape panel can read its layers back and rebuild it.

### 4.1 Spec → graph

`LandscapeMaterialSpec` (up to 4 `LandscapeMaterialLayer`s) → `BuildLandscapeMaterial`:

```
LandscapeLayerCoords (mappingScale = world metres per tile)
   └─► per-layer TextureSampleParameter2D  (Base Color, Normal)
LandscapeAutoLayerWeights (per-layer height/slope rules)
   └─► LandscapeLayerBlend  (Base Color, Normal, Roughness)
        └─► Material Output
```

- **Layer 0** is the base; it fills whatever the other layers do not cover.
- **Layers 1–3** cover the base where their **height** and/or **slope** rules
  pass. A higher layer number wins where rules overlap (e.g. Peak Rocks > Snow >
  Cliff). Each rule has a blend band (metres / degrees) for soft transitions.
- A layer with no base-color texture renders as its flat **tint**, so the blend
  reads before any texture is assigned.
- Per layer: `tint`, `baseColorTexture`, `normalTexture`, `roughness`, and the
  height/slope rules.
- **Triplanar** (spec `triplanar` + `triplanarSharpness`, Paint-tab toggle):
  samples each texture on the three world axis planes and blends by the surface
  normal, so textures do not stretch on steep slopes and cliffs. Implemented by
  the `LandscapeTriplanarSample` graph node (compiled to the `LumaTriplanar` /
  `LumaTriplanarNormal` GLSL helpers); base color and normal both use it when on.
- **Distance tiling** (spec `distanceTiling` + `distanceTilingScale` +
  `distanceTilingFade`, Paint-tab controls under Triplanar): the triplanar base
  color cross-fades to a larger "macro" tiling with camera distance, hiding the
  texture's repeat in the distance while keeping detail up close.

`ReadLandscapeMaterialSpec` walks the graph back into a spec (layer names,
tints, textures, roughness, rules, `mappingScale`), returning `nullopt` when the
material is not an auto landscape material. This round-trip is what lets the
Paint tab edit an existing material.

### 4.2 Editing in the Paint tab

- **Create Auto Material** writes a new `M_Landscape` with one base layer and
  assigns it.
- **Add Layer** offers presets — Slope (Cliff), Height (Snow), Height + Slope
  (Peak Rocks), Blank — which auto-save.
- Each layer exposes tint, base-color/normal texture slots (engine asset
  picker), roughness, and its height/slope rules; **Save Material** rebuilds the
  graph (a shader recompile).

### 4.3 Getting textures in

Two supporting tools (both outside the editor, for bulk setup):

- `Scripts/Tools/extract_unreal_textures.py` — extracts the source image from
  Unreal `.uasset` textures (embedded PNG, or an Oodle-compressed bulk buffer
  via the local `oo2core.dll`), swaps BGRA→RGBA, and converts DirectX normals to
  OpenGL. Writes Luma `T_*` PNGs ready for the importer.
- `Tools/LandscapeMaterialGen` — builds and verifies an `.lmat` from a JSON
  spec using the same `BuildLandscapeMaterial` as the panel (reload + read-back +
  compile check).
- In-editor: `Scripts/Python/Generate_LandscapeAutoMaterial.py` builds the same
  graph through the Code Editor's `luma.materials` API (see
  `docs/PYTHON_MATERIAL_GENERATION.md`).

> **Licensing:** confirm that any third-party texture pack (e.g. an Unreal
> Marketplace auto-material pack) permits use outside Unreal Engine before
> shipping its textures.

---

## 5. Undo / redo — `Editor::EditorHistory`

A **global**, action-based stack shared by the whole editor. Each entry is two
closures: `undo` reverses a change, `redo` re-applies it. `Push` records an
already-applied change and drops any redo branch ahead of the cursor; while an
action runs, `Applying()` is true so reversals are not recorded as new edits.
Bounded depth (128), cleared on scene switch.

Shortcuts: **Ctrl+Z** undo, **Ctrl+Y** or **Ctrl+Shift+Z** redo; also the
**Edit ▸ Undo / Redo** menu. `PerformUndo` / `PerformRedo` show the entry's
label ("Undo: Sculpt") and prune any dangling selection.

Landscape operations recorded:

| Operation | What is stored |
|---|---|
| Sculpt / Erase / Smooth / Flatten / Noise / Erosion stroke | The changed vertices' bounding rectangle, before and after (raw `u16`). |
| Ramp | Same rectangle capture around `ApplyRamp`. |
| Create Landscape | Undo removes the actor; redo restores the whole component. |
| Delete Landscape | Undo restores the whole component (incl. `heightData`); redo removes it. |

Height edits store only the changed rectangle (not the whole field), so memory
stays bounded. `LandscapeSystem::ApplyHeightPatch` writes a rectangle back,
marks the touched components dirty and re-encodes.

The broader editor also records entity reparent, grouping and hide/show on the
same stack. Material-layer edits are **not** on the undo stack — they are saved
to the `.lmat` asset and are reversed by editing the material.

---

## 6. File format

The height field is serialized **inside the scene** on `LandscapeComponent`:

- `heightData` is `TerrainIO::EncodeHeights(heights)` — standard base64 of the
  little-endian `u16` samples, length `VertsX*VertsY`.
- `DecodeHeights(text, expectedCount)` reverses it and validates length; a
  mismatch (e.g. the layout was changed) resets the field to flat with a warning
  rather than crashing.

The material is an ordinary `.lmat` graph asset at `material`'s virtual path.

---

## 7. Performance

The height field is large (a 631×631 landscape is ~398 k samples, ~1 MB of
base64), so the hot paths avoid touching the whole field per frame:

- **Encode once per stroke, not per dab.** A held brush applies many dabs per
  second; the live mesh rebuilds from `TerrainData` via the dirty-component
  revision, so the full base64 re-encode (and its hash) is deferred to
  `EndStroke`. Previously it ran every dab.
- **O(1) resync.** `SyncTerrain` decides whether to re-decode by comparing the
  component's `revision` counter, not by hashing the whole `heightData` string
  every frame. An unchanged, visible landscape now costs ~nothing per frame.
- **Per-component meshing.** Only components a dab touched are rebuilt
  (`MarkDirty` bumps a per-component revision); the rest keep their mesh.
- **Residency + LOD.** Off-screen / distant proxies are released; near
  components get lower-poly LODs with crack-hiding skirts.

> These are algorithmic reductions (work per frame / per dab), not a measured
> frame-time delta. Interactive profiling on target hardware is the next step.

---

## 8. Icons

Landscape tool icons ship as the **Luma_Landscape** full-colour pack under
`Content/Editor/Luma_Landscape` (PNG at 16–256 px, plus SVG masters). They are
registered in `Engine/UI/Slate/include/Luma/Slate/IconSources.inc`
(`Luma_Landscape/PNG/32x32/<name>.png`) and atlased into
`Content/Editor/Icons/SlateIcons.png` by `Scripts/PackEditorIcons.cjs`. The
`Luma_Landscape/` prefix marks them full-colour (kept un-tinted) in
`Engine/UI/Slate/src/Icons.cpp`.

To change an icon: edit `IconSources.inc`, then `node Scripts/PackEditorIcons.cjs`.

---

## 9. Testing

| Area | Tests |
|---|---|
| Terrain data / IO / streaming / brush / skirts | `Tests/Terrain/*` (`[terrain]`) |
| Auto-material build / read-back / compile | `Tests/Material/LandscapeMaterialTests.cpp` (`[landscape]`, `[material]`) |
| Graph node catalogue & coverage | `Tests/Material/ExpressionRegistryTests.cpp`, `ExpressionCompileTests.cpp` |
| Component registry (built-ins include Landscape) | `Tests/Scene/ComponentRegistryTests.cpp` |

`LandscapeSystem` and the panel are editor-side UI and are verified
interactively rather than by unit tests.

---

## 10. Known limitations

- **Hand-painted weight layers** (`LandscapeComponent::layers`) and a splat
  shader that blends them are not yet wired; current blending is the automatic
  height/slope material (which can now optionally use triplanar projection).
- Icon-pack tools **Hydro Erosion, Visibility (holes), Mirror, Copy/Paste,
  Retopologize** have art and enum slots but no implementation yet.
- Material-layer edits are not on the undo stack (they persist in the `.lmat`).
- Redoing a height edit *after* the landscape actor has been deleted and
  recreated is a no-op (the recorded actor id is stale); normal linear undo/redo
  is unaffected.

See [FutureFeatures.md](FutureFeatures.md) for the roadmap.

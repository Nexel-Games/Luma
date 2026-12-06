# Landscape System — Future Features

A roadmap of enhancements, grouped by area. Items are **proposals**, not
commitments, and roughly ordered by dependency within each group. Nothing here
is implemented yet unless the main [README](README.md) says so.

---

## 1. Auto Material

Extensions to the procedural material once the current system is complete. (Each
is a material-graph feature, editable per landscape.)

| Feature | Purpose |
|---|---|
| **Triplanar mapping** ✅ *implemented (per layer)* | Project textures on three world axes and blend by the surface normal, so textures stop stretching on steep cliffs and overhangs. Material-wide **Triplanar (all)** default plus a per-layer **Triplanar** toggle and its own **Sharpness**, so cliffs can be triplanar while flat grass stays planar. See `LandscapeTriplanarSample` (`projection` = Triplanar/Planar) + `LumaTriplanar` / `LumaTriplanarNormal` GLSL. |
| **Distance-based tiling** ✅ *implemented (per layer, independent of triplanar)* | Cross-fades to a larger "macro" tiling with camera distance to break up the obvious repeat across large views. Now independent of triplanar: a layer can have distance tiling on a flat planar projection (`LumaPlanar`) or on triplanar (`LumaTriplanar`). Material-wide **Distance Tiling (all)** / **Macro Scale** / **Fade Distance** defaults plus per-layer **Distance Tiling** with its own **Macro Scale** and **Fade Distance** (each inherits the material default until changed). Normal-map distance tiling remains a follow-up. |
| **Height-based texture blending** ✅ *implemented* | Blends layer boundaries by each texture's own height (its **Height Map**, or base-colour luminance when none) so the taller texture interlocks through the transition instead of a linear fade. Paint tab: **Height Blend** + **Transition Width**, and a per-layer **Height Map** slot. See `LandscapeHeightBlend` (graph node, sits between the auto weights and the layer blends) + `LumaLandscapeHeightBlend` GLSL. |
| **Curvature masking** ✅ *implemented* | Adds a per-layer **Curvature Rule** (−1 concave valleys/crevices … +1 convex ridges/edges) alongside the height and slope rules, so dirt collects in hollows and wear shows on edges. Curvature is derived from the world normal's variation (`LumaLandscapeCurvature`, screen-space — approximate/view-dependent until the heightmap splat pipeline lands). See the extended `LandscapeAutoLayerWeights`. |
| **Biome masking** ✅ *implemented (v1: tint + base colour)* | A large-scale world-space noise mask (`LandscapeBiomeMask`) cross-fades each layer between its A look and a **Biome B** look across smooth borders, so one landscape carries several biomes. Paint tab: **Biomes** + **Region Size** + **Border Sharpness**, and per layer a **Biome B Tint** and optional **Biome B Base** texture. v1 varies tint + base colour; per-biome normals/roughness and a mask-texture source are the next step. |
| **Manual paint overrides** | Let an artist paint a weight that locally overrides the automatic height/slope placement (the hand-painted weight layers the data model already reserves). |
| **Seasonal parameters** | Expose snow coverage, tint and vegetation params as material parameters that can be animated or driven globally for season/weather changes. |

**Enabling work these share:**
- A real **splat/weight pipeline**: per-vertex or per-texel layer weights
  (`LandscapeComponent::layers`) uploaded to the GPU and consumed by the
  material, which triplanar, curvature and manual-override all build on.
- More **landscape graph nodes** (triplanar sampler, world-normal/curvature
  inputs, distance blend) alongside the existing `LandscapeLayerCoords` /
  `LandscapeAutoLayerWeights` / `LandscapeLayerBlend`.

---

## 2. Sculpt tools (icons shipped, not yet implemented)

The icon pack already includes art for these; they need runtime support.

| Tool | Purpose |
|---|---|
| **Hydro Erosion** | Hydraulic erosion (water transport) for realistic drainage, deltas and sediment — beyond the current thermal/talus erosion. |
| **Visibility (holes)** | Mask out quads to carve caves, tunnels and overhang entrances. |
| **Mirror** | Mirror sculpting across an axis for symmetric terrain. |
| **Copy / Paste** | Capture a region's heights and stamp them elsewhere (terrain stamps). |
| **Retopologize** | Resample/clean a region's resolution or relax its triangulation. |
| **Alpha / Pattern brushes** | Brush shapes driven by a texture (alpha) or a tiling pattern, in addition to the current Circle brush. |

---

## 3. Streaming, scale & authoring

| Feature | Purpose |
|---|---|
| **On-disk terrain asset (`.lterrain`)** | Move the height field out of the scene into a streamed asset so very large worlds don't bloat the scene file, and proxies load/save per cell. |
| **Heightmap import / export** | Import 16-bit PNG/RAW heightmaps and export the field, for round-tripping with World Machine / Gaea / real DEM data. |
| **GPU-side streaming & virtual texturing** | Stream height and splat data as virtual textures for world-scale terrain. |
| **Runtime (Play-mode) streaming** | Drive residency from the player camera with async load/unload and a budget, not just the editor camera. |
| **Collision generation** | Per-component collision (heightfield collider) for gameplay and physics. |

---

## 4. Rendering

| Feature | Purpose |
|---|---|
| **Tessellation / continuous LOD** | Smooth, crack-free LOD transitions (geomorphing) instead of discrete LODs + skirts. |
| **Grass & foliage scatter** | Density-map-driven instanced foliage keyed off material layers (grass on the grass layer, etc.). |
| **Virtual shadow / far-field** | Efficient shadows and a cheap far mesh for terrain that fills the horizon. |

---

## 5. Editor & workflow

| Feature | Purpose |
|---|---|
| **Undo for material-layer edits** | Put Paint-tab layer edits on the global `EditorHistory` (currently only the `.lmat` records them). |
| **Undo coalescing / stroke naming** | Group a rapid series of dabs that are already one stroke; clearer labels in the Edit menu. |
| **Layer reordering & per-layer visibility** | Drag to reorder auto-material layers and solo/hide a layer while tuning. |
| **Spline tools** | Roads, rivers and ramps that deform the terrain and paint a layer along a spline. |
| **Minimap / region overview** | A top-down map of loaded cells and selection for large landscapes. |

---

## Dependencies at a glance

- **Splat/weight pipeline** unblocks most of §1 (triplanar override, curvature,
  manual paint, biomes) and foliage scatter in §4.
- **`.lterrain` asset** (§3) unblocks world-scale streaming, import/export and
  runtime streaming.
- The §2 sculpt tools are mostly self-contained additions to
  `Terrain::ApplySculpt` + `LandscapeSystem`.

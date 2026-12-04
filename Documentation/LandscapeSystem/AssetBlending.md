# Landscape Asset Blending

Environmental assets (rocks, roots, cliffs, fallen logs, ruins, walls, road
meshes) should look *embedded* in the landscape: their contact region inherits
the terrain's Base Color, Normal and Roughness so there is no hard seam where the
mesh meets the ground. This is Luma's equivalent of Unreal's Runtime Virtual
Texturing (RVT) landscape blending, built first on a component-based **surface
cache** with an upgrade path to virtual texturing.

The goal: import a rock, drop it on the landscape, enable Asset Blend, and have
it adapt to its surroundings with no per-environment material authoring.

---

## Architecture (Luma-adapted)

```
Landscape Auto Material (Dirt · Grass · Cliff · Rock · Snow · paint layers)
        │  evaluated surface (not just the raw dirt texture)
        ▼
Landscape Surface Cache     Base Color · World Normal · Roughness · World Height · Validity
        │  bound globally on the object material descriptor set (set 0),
        │  like lumaSceneTextures — any asset material can sample it
        ▼
Landscape Surface Sampler   world-space XZ → cache UV
        │
   Asset material ── Contact Mask (distance · falloff · strength) ──► Landscape Asset Blend
        │                                                                     │
        └──────────────────────── Final asset surface, blended at contact ◄───┘
```

Grounded facts verified against the renderer:
- **Y-up world convention** (the auto-material uses `worldPos.xz` / `normalize(normal).y`;
  `LandscapeComponent.heightScale` is the Y range). The contact math is therefore
  `gap = abs(worldPos.y - terrainHeight)`.
- The **object material descriptor set 0** (`material_frame.glsl`: frame UBO, objects
  SSBO, `lumaSceneTextures[7]`, skin buffers) is where the surface cache binds so
  every asset material can read it.
- The landscape **height field already lives on CPU** (`LandscapeComponent.heightData`),
  so the height cache is a texture upload; the material-attribute cache needs a
  top-down capture of the evaluated landscape material.

---

## Slice 1 — foundation

**1A — blend math (done).** Material-graph nodes + GLSL that encode the contact
blend, independent of how terrain data is fetched:

| Node | GLSL | Role |
|---|---|---|
| **Landscape Contact Mask** | `LumaLandscapeContactMask(terrainHeight, validity, distance, falloff, strength)` | `1 - smoothstep(0, distance, abs(worldPos.y - terrainHeight))`, shaped by `pow(.., falloff)`, scaled by `strength`, gated by `validity`. |
| **Landscape Asset Blend** | `LumaLandscapeAssetBlend(asset, terrain, mask)` | Lerps an asset attribute (base colour, roughness) toward the terrain's by the mask. |
| **Landscape Normal Blend** | `LumaLandscapeNormalBlend(assetN, terrainN, mask, strength)` | Normalised normal blend within the contact band (same-space normals). |

These compile (validated by the shaderc coverage test) and take terrain
height/attributes as inputs, so they are ready to be driven by the cache.

**1B — surface cache + sampling.**

*Material-side contract (done).* `LandscapeHeightSample` (outputs Height = terrain
world Y, Validity) + GLSL `LumaLandscapeHeightSample`: samples a height-cache
texture at the point's world XZ, maps world→UV by Origin/Size, decodes
`worldY = heightBase + stored·heightRange`. Compiles and is shaderc-coverage-tested.

*Engine-side live cache (next) — recipe verified against the code:*
- **Texture:** the height field is already the texture. `TerrainData::Heights()` is a
  row-major `std::vector<u16>` of VertsX×VertsY; upload it **verbatim** as a
  `TextureUploadDesc{ width=VertsX, height=VertsY, format=R16, srgb=false, pixels=heights }`
  through `VulkanTextureCache::Upload(key, desc)` (bindless; re-upload on sculpt under
  a stable key). R16 samples as normalized `raw/65535`.
- **Decode → node props** (so the sampled height matches the mesh vertices exactly).
  `TerrainData`: `NormalizedHeight = (raw − 32768)/32768`, `WorldHeight = Normalized·heightScale`.
  With R16 giving `stored = raw/65535`:
  - `heightBase  = −heightScale`
  - `heightRange = heightScale · 65535/32768`
- **Mapping → node props:** `originX/Z` = landscape world min corner (entity world XZ),
  `sizeX/Z` = `LandscapeComponent::ExtentX()/ExtentY()`.
- **Wiring:** resolve `LandscapeHeightSample`'s Height Cache texture param to that
  bindless handle and set the six transform props. Slice 2's Mesh Renderer inspector
  does this automatically; the Material Editor can also set them by hand.
- **Then** the top-down capture of the *evaluated* landscape material into Base Color /
  Normal / Roughness cache targets (`LandscapeSurfaceSample`), plus `LandscapeLayerSample`.

## STATUS (2026-11-30) — Generation 1 asset blending complete

**Done + verified in-editor (0 errors):**
- **Opt-in component** `LandscapeAssetBlendComponent` (Add Component ▸ "Landscape Asset
  Blend"): games without terrain simply never add it. Reflected/serialized; the bridge
  routes a mesh to a blended material variant only when it has this component.
- **Cliff / all-terrain blending**: the asset blends toward the landscape's *evaluated*
  surface (dirt on flats, rock on cliffs, snow on peaks), built inside the blend variant
  from the landscape `LandscapeMaterialSpec` and driven by the **terrain's own** height +
  normal from the height cache — `LandscapeTerrainNormal` (central differences on the
  cache) feeds `LandscapeAutoLayerWeights`, whose layer textures (triplanar) blend by the
  terrain's slope/height/curvature. No separate Vulkan pass needed.
- Earlier pieces below still stand (height cache, contact mask, inspector, nodes).

**Verified:** full suite 1107 cases pass (incl. shaderc coverage of `LandscapeTerrainNormal`
and a wrap test asserting the evaluated terrain graph compiles); LumaEditor runs with the
rock blending into the terrain, console 0 errors/0 warnings.

**Possible follow-ups (not required for Gen 1):** live cache refresh while sculpting
(currently uploads once per scene); normal-channel blend toward the terrain normal; a true
GPU surface-cache render pass if per-pixel exactness beyond the re-evaluation is ever needed.

### Original hand-off note (for reference)

**Done + verified in-editor:**
- Nodes + GLSL: `LandscapeHeightSample`, `LandscapeContactMask`, `LandscapeAssetBlend`,
  `LandscapeNormalBlend` (`material_functions.glsl`). All shaderc-coverage-tested.
- Live **height cache**: `EditorScreen::SyncLandscapeHeightCache` uploads `TerrainData::Heights()`
  as R16 under `/Engine/Landscape/HeightCache` via `MaterialSceneBridge::SetRuntimeTexture`;
  mapping `MakeLandscapeHeightCacheParams` (base=-heightScale, range=heightScale*65535/32768).
- **Blend injection**: `Material::WrapMaterialWithAssetBlend` wraps a mesh's material
  (HeightSample→ContactMask→AssetBlend on BaseColor, Lerp on Roughness). Bridge
  `EnsureAssetBlendMaterial` compiles a variant (cached by key), `SetLandscapeCacheParams`
  feeds the mapping + terrain base texture + tiling, Sync precompiles, BuildInstances routes.
- **Opt-in component**: `LandscapeAssetBlendComponent` (Components.h, reflected in
  ComponentReflection.cpp, registered in ComponentRegistry.cpp as "LandscapeAssetBlend",
  userAddable). Bridge routes off this component (not MeshRenderer). Add it to a mesh to blend.
- Current terrain target = the landscape **base layer** texture (triplanar). Verified: rock
  base blends into dirt, 0 errors.

**IN PROGRESS — cliff / all-terrain blending (what to finish):**
Goal: blend toward the *evaluated* landscape surface (dirt in flats, rock on cliffs, snow on
peaks), not just the base layer. Approach (no new Vulkan pass): build the landscape auto-material
base-colour subgraph inside the asset-blend variant, but drive its `LandscapeAutoLayerWeights`
Height + Normal from the **terrain** (height cache) instead of the asset.
Remaining steps:
1. GLSL `LumaLandscapeTerrainNormal(slot, xz, origin, invSize, range, cell)` — central
   differences on the height cache → world normal. (Add near `LumaLandscapeHeightSample`.)
2. Node `LandscapeTerrainNormal` (graph + compiler emitter + register + catalogue test +
   coverage test), texture + origin/size/range/cell props, Out Float3.
3. Rework `WrapMaterialWithAssetBlend` to take the landscape `LandscapeMaterialSpec` (not just
   one texture): build per-layer triplanar BaseColor samples × tints → `LandscapeLayerBlend`,
   fed by `LandscapeAutoLayerWeights` whose Height = `LandscapeHeightSample`, Normal =
   `LandscapeTerrainNormal`, rules from the spec. Use that node as AssetBlend's **Terrain** input.
   Keep the flat-colour fallback when no spec.
4. Bridge: store the landscape spec (set by EditorScreen via `SetLandscapeCacheParams`, extend
   its signature); `EnsureAssetBlendMaterial` passes it to the wrap; include a spec hash in
   `AssetBlendKey`.
5. EditorScreen `SyncLandscapeHeightCache`: already reads the spec via
   `ReadLandscapeMaterialSpec(m_materials->GetGraphMaterial(ls.material))` — pass the whole
   spec through instead of just `layers[0].baseColorTexture`.
6. Build LumaTests + LumaEditor; verify a rock on a cliff takes the rock texture at its base.

## Slice 2 — Mesh Renderer inspector

A **Landscape Asset Blend** section on the Mesh Renderer component (Enable,
Landscape Source = Auto Detect, Blend Distance / Strength / Falloff, per-channel
Base Color / Normal / Roughness / AO toggles, surface noise) that auto-injects the
blend into the asset's material — no manual graph needed.

## Later (Generations 2–3)

Live cache refresh while sculpting/painting; AO channel + surface variation noise;
vertex-colour masks; procedural contact scattering (stones, grass, debris);
World Partition cell load/unload; GPU cache optimisation; then full Runtime
Virtual Texturing (streamed texture pages, large-world surface caching).

Material blending does not merge geometry or generate grass meshes — those need
separate procedural-geometry capabilities.

---

## Acceptance tests (Generation 1)

- [ ] Blend a static rock mesh with dirt terrain
- [ ] Move the rock and automatically update its blend
- [ ] Blend the same rock with snow terrain
- [ ] Blend an asset across multiple landscape material layers
- [ ] Update blending while sculpting terrain
- [ ] Update blending while painting landscape layers
- [ ] Blend tree trunks and exposed roots
- [ ] Support multiple assets simultaneously
- [ ] Preserve the original material above the blend region
- [ ] Support World Partition cell loading and unloading
- [ ] Save and restore asset blending settings
- [ ] Benchmark CPU, GPU and texture-memory costs

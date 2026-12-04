# STATUS — Terrain System (Unreal-caliber Landscape)

Active multi-session feature. UE 5.8 at `D:/output/UnrealEngine-5.8` is the
**architectural reference only** — study the model, never copy code.

## Goal (user)
A sophisticated, Unreal-style terrain/landscape system for Luma Engine:
- Multi-layer terrain material with **height-based (and slope-based) layer
  blending** — "scope the terrain by height → phase that layer in/out".
- **World Partition** — a streaming grid of terrain cells/proxies.
- **Unreal-style Landscape editor mode**: Manage / Sculpt / Paint tabs with the
  full brush set (Sculpt, Erase, Smooth, Flatten, Ramp, Erosion, Hydro, Noise,
  Visibility, Mirror, Copy, Select), brush type/falloff, New Landscape params
  (Section Size, Sections/Component, #Components, Overall Resolution), import/export.
- Dedicated **terrain shaders** (heightmap normals, multi-layer splat blend, LOD).
- Terrain data saved **into the project** as its own asset.

## Starting point (what existed before this feature)
- `LandscapeComponent` (Engine/Scene/.../Components.h): ONE flat tile — 65×65
  normalized `heights`, single `size`/`heightScale`, layers = name/material/visible
  only (no weight data). Reflected + serialized inline in the scene.
- Editor `LevelMode::Landscape` + `Editor/panels/Landscape` panel: Sculpt/Smooth/
  Flatten, raycast vs a flat plane at actor Y, rebuild one mesh (`BuildLandscapeMesh`
  in EditorScreen.cpp ~L2913), drawn through the normal PBR mesh path.
- NO chunking, LOD, streaming/World Partition, weight painting, height-based
  blend, or terrain shader.

## Architecture (target)
- **Engine/Terrain** (new engine module, `Luma::Terrain`): renderer-agnostic core.
  - Tiled model: Landscape = `numComponents.x * numComponents.y` components of
    `sectionSizeQuads × sectionSizeQuads` quads (UE Component/Section model).
  - Heightmap = u16 quantized (UE-style, midpoint 32768), weightmaps = u8 per layer.
  - `TerrainLayer`: material/layerInfo + height-blend + slope-blend auto rules + UV tiling.
  - Height/slope sampling, normals, world↔grid mapping, auto-layer bake+normalize.
  - Later: per-cell `TerrainTile` storage for World Partition streaming; LOD mesh builder.
- **Terrain → render feed**: component LOD meshes submitted via existing RHI; a new
  terrain pipeline/shader does the multi-layer splat blend (heightmap normal, triplanar
  option, height/slope blend in shader driven by weightmaps).
- **Scene**: `LandscapeComponent` becomes a lightweight handle → terrain asset + transform
  + transient render state (heavy data lives in the terrain asset, not inline scene JSON).
- **Editor**: expand Landscape mode into Manage/Sculpt/Paint with the full brush set.

## Staged roadmap
1. **[in progress] Core data model** — `Engine/Terrain` module: tiled heightmap +
   weightmap layers + height/slope blend eval + bake/normalize + sampling/normals.
   Unit-tested. (No renderer/editor changes yet — safe foundation.)
2. Terrain asset (.lterrain) IO + make `LandscapeComponent` reference it; migrate the
   existing sculpt/mesh path onto `TerrainData`.
3. LOD mesh builder (per-component, with edge-stitching / morph) + render submission.
4. Terrain shader: heightmap normals + multi-layer weightmap splat blend + height/slope
   blend; wire into the Vulkan deferred path.
5. World Partition: streaming grid of terrain cells (load/unload by camera), per-cell
   storage, external-actor-style persistence.
6. Editor Landscape Mode rebuild: Manage/Sculpt/Paint tabs, full brush set, New Landscape
   params, Paint-layer weight editing, import/export heightmap.
7. Polish: erosion/hydro/noise brushes, mirror/copy, holes/visibility, perf pass.

## Decisions
- Stage 1 stores one contiguous whole-landscape heightmap + per-layer weightmaps for
  clean cross-seam sampling; migrate to per-cell chunks in Stage 5 (World Partition).
- Height quantized u16 like UE (lossless-enough sculpt, half the memory of f32).
- Centered local origin (extent/2) so terrain drops into the current actor transform.

## Progress (engine core done + tested, renderer/editor wiring in progress)
- **Stage 1 (data model) — DONE.** Engine/Terrain: tiled Component/Section model,
  u16 heightmap, per-layer u8 weightmaps, bilinear sampling, central-difference
  normals, slope, height/slope auto-blend (`EvaluateAutoWeight`/`BakeAutoLayers`).
- **Stage 2 asset IO — DONE.** `TerrainIO` binary `.lterrain` (magic LTRN v1), round-trip
  + corrupt-header tests. (Scene-handle migration = Stage 2b, see below.)
- **Stage 3 LOD mesh builder — DONE.** `TerrainMesh` -> engine `MeshData`
  (pos/normal/tangent/uv0), whole-terrain + per-component, power-of-two LOD stride,
  boundary-preserving so same-LOD seams match.
- **Stage 5 streaming policy — DONE (decision layer).** `TerrainStreaming`:
  `ComputeDesiredCells` (resident set by camera + loadRadius) + `LodForDistance`.
  The asset load/unload + render hookup is the runtime part, still to wire.
- **Stage 2b (render bridge) — in progress.** Editor viewport mesh now built by
  `Luma::Terrain::BuildTerrainMesh` via a LandscapeComponent->TerrainData adapter
  (`BuildLandscapeMeshViaTerrain` in EditorScreen.cpp). Compile-verifying LumaEditor.

## Still to do (runtime-coupled — need build-run iteration in the live editor)
- Stage 2b full: LandscapeComponent -> terrain-asset handle; save/load `.lterrain`
  into the project; sculpt/paint operate on a multi-component TerrainData.
- Stage 4: dedicated Vulkan terrain pipeline + shader (heightmap normals, weightmap
  splat blend, height/slope blend). Large renderer change; verify visually.
- Stage 5 wiring: act on `ComputeDesiredCells` to stream cell meshes + per-cell LOD.
- Stage 6: editor Landscape Mode rebuild (Manage/Sculpt/Paint, full brush set, New
  Landscape params, Paint-layer weights, import/export). Matches the UE screenshots.
- Stage 7: erosion/hydro/noise/mirror/copy/visibility brushes + perf.

- **Stage 7 brush math — DONE (core brushes).** `TerrainBrush`: Raise/Erase, Smooth,
  Flatten, Noise (deterministic value-noise), Ramp, and layer Paint (renormalizing).
  Pure/testable. Erosion + Hydro still to add.

## Verification log
- `LumaTests "[terrain]"`: 790 assertions, 20 cases PASS (data/IO/mesh/streaming/brush).
- LumaEditor builds clean with the terrain render bridge (exit 0).
- Full `LumaTests`: 1018/1020 cases pass. The 2 failures are PRE-EXISTING, not terrain:
  (a) ComponentRegistryTests expects 12 built-ins but finds 14 (earlier uncommitted
  rig/lighting work added 2 components — stale assertion); (b) ContentBrowserTests
  copy_file fixture collision (leftover temp file). Neither touches terrain code.

## Where the headline asks stand
- "multi-layer blend by height" — blend MATH done + tested (auto rule + paint); the
  VISUAL needs the Stage 4 Vulkan splat shader (not yet wired).
- "World Partition" — residency/LOD POLICY done + tested; load/unload + render hookup
  not yet wired (needs the renderer + a running editor to verify).
- "UE-like editor" — backend ops ready; the Manage/Sculpt/Paint UI rebuild (Stage 6)
  is next and is best verified with the editor running.

- **Stage 6 (first pass) — BUILT.** Landscape panel rewritten as Manage/Sculpt/Paint tabs
  (Editor/panels/Landscape); New Landscape params (res/size/height scale); brushes
  Sculpt/Smooth/Flatten/Noise with Size/Strength/Falloff; layer list. `EditorScreen::
  SculptLandscape` now runs `Luma::Terrain::ApplySculpt` (MakeTerrain → brush →
  WriteHeightsBack). LumaEditor links clean; `[terrain]` 790/20 PASS. Not yet verified
  interactively in the running editor.

- **2026-11-30 round (feedback fixes) — BUILT, tests 1032/1033** (only fail: pre-existing
  ContentBrowserTests.cpp:460 SK_Hero thumbnail main-thread). Grid overlays only in Manage;
  Manage>Select picks partition cells (Shift adds, list + Clear); Delete needs Confirm;
  skirts outward-only (underside fix); layers empty until the user creates an auto
  material, Add Layer presets in Paint; Falloff Type is a combo.
- Unreal texture import: `Scripts/Tools/extract_unreal_textures.py` (embedded PNG, or
  Oodle FCompressedBuffer via local UE oo2core.dll; BGRA8 R/B swap; DX->GL normals).
  MWAM Ground set (7 col + 7 nrm, 4K) written to
  `Ancient Ruines/Assets/Landscape/Textures/T_MWAM_*`.

- `Tools/LandscapeMaterialGen` (spec JSON -> .lmat via BuildLandscapeMaterial, then
  reload + read-back + compile check). Landscape project `M_Landscape.lmat` rebuilt with
  MWAM Grass/Rock/Snow/Stones (backup in project Saved/Backup). Panel SyncSpec now
  re-reads on GraphVersion change (compiled; link blocked by running editor).

- Landscape project: `Assets/Scripts/Python/Generate_LandscapeAutoMaterial.py` (Code
  Editor Run, luma.materials API) builds the same graph as BuildLandscapeMaterial (diffed
  identical: 25 nodes / 34 links). The old editor overwrote the textured M_Landscape on
  close (stale Paint spec bug, now fixed); regenerated (Dirt base).

- **2026-11-30 (icons + undo + perf + docs)** — editor builds, LumaTests 1043/1043.
  - Landscape icon pack wired: `Content/Editor/Luma_Landscape` (full-colour,
    `Luma_Landscape/` prefix added to Icons.cpp IsFullColor + PackEditorIcons.cjs);
    IconSources.inc repointed + new enum slots; atlas repacked; panel uses them.
  - Global undo/redo: `Editor/LumaEditor/EditorHistory.{h,cpp}` (action stack,
    Ctrl+Z/Y/Shift+Z, Edit menu via PerformUndo/Redo). Landscape sculpt/ramp record
    changed-rect before/after (LandscapeSystem::ApplyHeightPatch); create/delete store
    the whole component. NOTE: a parallel session also built on EditorHistory (entity
    reparent/group/hide + PerformUndo/Redo); duplicates reconciled.
  - Perf: Encode deferred per-dab→per-stroke (EndStroke); SyncTerrain O(1) via
    `revision` token instead of per-frame full-heightData hash (m_heightHash removed).
  - Docs: `Documentation/LandscapeSystem/{README,FutureFeatures}.md`.
  - Editor was running during build → Content staging copy failed (locked). User must
    close + rebuild/relaunch to stage the new icons/atlas and see undo/perf.

- **2026-11-30 (triplanar + smooth fix)** — tests 1048/1048, editor builds, content staged.
  - Smooth sculpt: wide low-pass kernel (brush-scaled, centre-included) + gentler rate,
    so it softens sharp edges instead of flattening (was 1-vertex Laplacian).
  - Triplanar auto material (advanced feature): new `LandscapeTriplanarSample` graph node
    (Graph/Compiler Expressions/Landscape.cpp) + `LumaTriplanar`/`LumaTriplanarNormal` in
    material_functions.glsl (shaderc-validated via CompileCoverageTests). Spec gains
    `triplanar` + `triplanarSharpness`; BuildLandscapeMaterial swaps planar samples for
    triplanar when on; ReadLandscapeMaterialSpec round-trips it. Paint tab: Triplanar +
    Sharpness. Tests: ExpressionRegistry/CompileCoverage/LandscapeMaterial updated.

- **2026-11-30 (distance tiling)** — tests 1048/1048, editor staged. Distance macro
  tiling on the triplanar colour: `LandscapeTriplanarSample` gains macroScale/fadeDistance
  props; `LumaTriplanar` GLSL cross-fades to a larger tile by camera distance
  (MaterialCameraPosition). Spec `distanceTiling`/`distanceTilingScale`/`distanceTilingFade`;
  Paint tab controls under Triplanar; round-trip + shaderc coverage validated.

## Next action
User: verify in editor (Select cells, Paint layers, falloff combo); build the Ancient
Ruines auto material from T_MWAM_* in Paint. Brush icon pack from user pending.
Commit when authorized.

## 2026-11-30 — Per-layer triplanar & distance tiling (decoupled)
- Triplanar and distance tiling are now independent and settable per layer (LayerFeature Inherit/On/Off in LandscapeMaterialSpec); material-level checkboxes remain as defaults + "set all".
- New GLSL LumaPlanar / LumaPlanarNormal (flat world X/Z + distance macro fade); LandscapeTriplanarSample gained projection enum (Triplanar/Planar).
- Builder resolves per-layer, lazy coords node; reader round-trips per-layer flags; Paint tab shows separate Triplanar / Distance Tiling master blocks + per-layer toggles.
- Verified: LumaTests full suite 1050 cases pass (incl. real-shaderc coverage + new per-layer test); LumaEditor built & staged. Nothing committed.

## 2026-11-30 — Per-layer triplanar sharpness / macro scale / fade
- Added per-layer numeric overrides (triplanarSharpness, distanceTilingScale, distanceTilingFade; 0 = inherit material default via ResolveLayerValue). Builder resolves per layer; reader pins a value only when it differs from the material default; Paint tab shows the knobs under each layer's Triplanar / Distance Tiling toggle.
- Verified: full suite 1050 cases pass (incl. real-shaderc coverage + extended per-layer test); editor linked & content staged (POST_BUILD copy is flaky on this box, staged manually). Nothing committed.

## 2026-11-30 — Global undo now tracks Inspector property edits
- EditorHistory now records component property changes (transforms typed in Details, light/material/reflected fields, toggles, enums, text, colours) as one undo step per edit. InspectorRows accumulates a per-frame PropertyEditSignal (PanelContext); EditorScreen snapshots the selection's serialized components before the dock draws (CapturePropertySnapshot) and diffs on edit-session end (Begin/EndPropertyEditFrame, PushPropertyEditUndo), restoring via ComponentDesc read/write.
- Scrubs/typed values/colour-picks coalesce into one step; gizmo drags keep their own transform undo (no double-record, since external value changes don't set SpinBox.changed). Landscape component excluded (own sculpt undo; huge heightmap payload). Multi-edit propagation captured across all affected entities.
- Built LumaEditor clean + staged; full suite 1050 cases pass. In-editor runtime behavior not covered by automated tests. Nothing committed.

## 2026-11-30 — Height-based texture blending
- New LandscapeHeightBlend node sits between LandscapeAutoLayerWeights and the three LandscapeLayerBlend nodes: it sharpens the shared weights by each layer's height (its Height Map, or base-colour luminance) so boundaries interlock instead of cross-fading. GLSL LumaLandscapeHeightBlend (luminance-weighted, zero-weight layers excluded, Transition Width band).
- Spec gained heightBlend + heightBlendContrast + per-layer heightTexture; builder inserts the node and wires each layer's height source (dedicated height sample when set, else the reused base-colour sample); reader resolves the weights path through it and round-trips. Paint tab: Height Blend + Transition Width + per-layer Height Map slot.
- Verified: full suite 1081 cases pass (incl. real-shaderc coverage of the new node + round-trip test); LumaEditor built & staged. Nothing committed.

## 2026-11-30 — Curvature masking
- Per-layer Curvature Rule added alongside height/slope rules in LandscapeAutoLayerWeights (band over -1 concave .. +1 convex). New GLSL LumaLandscapeCurvature() derives signed curvature from the world normal's screen-space variation (pixel-stage guarded, ~[-1,1]); LumaLandscapeCoverage/LumaLandscapeAutoWeights extended to a third rule.
- Spec LandscapeMaterialLayer gained curvatureRule/Min/Max/Blend; graph node props, compiler Rules() (now 3 rules/layer), builder and reader round-trip; Paint tab per-layer Curvature Rule + Min/Max/Blend sliders. Documented as approximate/view-dependent until the heightmap splat pipeline lands.
- Verified: full suite 1082 cases pass (incl. real-shaderc coverage of the new helper + round-trip test); LumaEditor built & staged. Editor was closed to relink (was open from the height-blend in-editor test). Nothing committed.

## 2026-11-30 — Biome masking (v1)
- New LandscapeBiomeMask node: 3-octave world-XZ value noise -> [0,1] (GLSL LumaLandscapeBiomeMask + LumaValueNoise/LumaHash2, no derivatives). Per layer, a Lerp(A,B,mask) cross-fades the tint and (when a Biome B base texture is set) the base-colour sample across smooth borders.
- Spec: biomes + biomeScale + biomeContrast + per-layer biomeTintB + biomeBaseColorB. Builder inserts mask + Lerps; reader resolves A/B through the Lerps (lerpA/lerpB helpers) and round-trips. Paint tab: Biomes + Region Size + Border Sharpness; per-layer Biome B Tint + Biome B Base slot (Biomes toggle seeds B tint from A).
- v1 varies tint + base colour; per-biome normal/roughness + mask-texture source deferred. Verified: full suite 1083 cases pass (incl. real-shaderc coverage + round-trip); LumaEditor linked fresh (content-copy POST_BUILD is flaky on this box; not needed for this feature). Nothing committed.

## 2026-11-30 — Landscape Asset Blending: Slice 1A (blend math)
- New material nodes LandscapeContactMask / LandscapeAssetBlend / LandscapeNormalBlend + GLSL LumaLandscapeContactMask (1 - smoothstep(0,dist,abs(worldPos.y-terrainHeight)) shaped by falloff, scaled by strength, gated by validity; Y-up verified), LumaLandscapeAssetBlend, LumaLandscapeNormalBlend. Encodes the asset->terrain contact blend independent of how terrain data is fetched; terrain height/attrs are node inputs.
- Renderer mapping confirmed for Slice 1B: object material descriptor set 0 (material_frame.glsl: frame UBO, objects, lumaSceneTextures[7], skin) is where the surface cache binds; heightData already on CPU (height cache = upload), material-attr cache = top-down capture pass.
- Docs: Documentation/LandscapeSystem/AssetBlending.md (architecture + Gen-1/2/3 roadmap + acceptance tests). Verified: full suite 1083 cases pass (incl. real-shaderc coverage of the 3 nodes); LumaEditor linked fresh (content-copy POST_BUILD flaky; not needed). Slice 1B (surface cache + sampling nodes + set-0 binding) is next. Nothing committed.

## 2026-11-30 — Asset Blending Slice 1B (height-cache sampling contract)
- New LandscapeHeightSample node (2 outputs: Height world-Y, Validity) + GLSL LumaLandscapeHeightSample: samples a height-cache texture at world XZ, maps via originX/Z + sizeX/Z, decodes worldY = heightBase + stored*heightRange; validity 0 off-footprint. Emitter memoizes vec2 and swizzles per output.
- This is the material-side contract an asset uses: LandscapeHeightSample -> LandscapeContactMask -> LandscapeAssetBlend/NormalBlend. Verified: full suite / material+landscape+coverage pass incl. real-shaderc coverage of the new GLSL.
- NEXT (1B engine side): generate the R16 height texture from LandscapeComponent.heightData, register it via the bindless path (VulkanTextureCache / MaterialGpuDesc) for a slot, and set the node's transform props (origin=world min corner, size=ExtentX/Y, base/range from heightScale). Then the material-attribute capture pass (base colour/normal/roughness) is 1B step 2. Nothing committed.

## 2026-11-30 — Asset Blending 1B: recipe pinned, engine integration pending
- Material-graph contract COMPLETE + verified: LandscapeHeightSample -> LandscapeContactMask -> LandscapeAssetBlend/NormalBlend (+ GLSL), full suite + shaderc coverage pass.
- Engine integration recipe derived from code (in AssetBlending.md): upload TerrainData::Heights() (row-major u16, VertsX*VertsY) verbatim as R16 TextureUploadDesc (srgb=false) via VulkanTextureCache::Upload(key,desc); node props heightBase=-heightScale, heightRange=heightScale*65535/32768, originX/Z=entity world min corner, sizeX/Z=LandscapeComponent ExtentX/Y. Then resolve the node's Height Cache texture param to that bindless handle + set props (Slice 2 inspector automates).
- NEXT: implement that upload + material-param resolution + sculpt refresh (renderer/MaterialSceneBridge), verify a rock blends in-editor; then the material-attribute capture pass. Nothing committed.

## 2026-11-30 — Asset Blending 1B: height cache LIVE (engine wiring verified)
- MaterialSceneBridge::SetRuntimeTexture(path,desc,srgb,renderer): registers a runtime texture under a virtual path (uploads via renderer.UploadTexture, caches in m_textures) so materials resolve it instead of a file.
- Material: kLandscapeHeightCachePath = '/Engine/Landscape/HeightCache'; MakeLandscapeHeightCacheParams(originX,originZ,extentX,extentZ,heightScale) -> {origin,size,heightBase=-heightScale,heightRange=heightScale*65535/32768} (unit-tested).
- EditorScreen::SyncLandscapeHeightCache: before m_bridge.Sync each frame, uploads TerrainData::Heights() verbatim as R16 (VertsX*VertsY, srgb=false) under the cache path + computes/logs the mapping. m_landscapeHeightCacheParams stored for the Slice-2 inspector.
- VERIFIED in-editor: console 'Asset-blend height cache ready ... (631x631) origin (0,0) size (630x630) base -256', 0 errors/0 warnings, terrain renders, M_Landscape compiles. An asset material (LandscapeHeightSample path+mapping -> ContactMask -> AssetBlend) now samples real terrain height.
- NEXT: Slice 2 Mesh Renderer inspector auto-wires the node + path + mapping (so no manual material); then live refresh on sculpt (currently uploads once) and the material-attribute capture pass (base colour/normal/roughness). Full suite green; editor built fresh. Nothing committed.

## 2026-11-30 — Asset Blending Gen 1 complete (component + cliff/all-terrain)
- LandscapeAssetBlendComponent (opt-in; reflected/serialized/registered userAddable). Bridge routes a mesh to a blended material variant only when it has this component (removed the per-MeshRenderer fields).
- Cliff/all-terrain: WrapMaterialWithAssetBlend now takes the landscape LandscapeMaterialSpec and builds its evaluated base colour (LandscapeAutoLayerWeights + per-layer triplanar + LandscapeLayerBlend) driven by the TERRAIN's height (LandscapeHeightSample) + normal (new LandscapeTerrainNormal node = central differences on the height cache). Bridge stores the spec via SetLandscapeCacheParams; EditorScreen reads it via ReadLandscapeMaterialSpec; key hashes the spec.
- New node LandscapeTerrainNormal + GLSL LumaLandscapeTerrainNormal. Verified: full suite 1107 pass (incl. shaderc coverage + wrap-evaluates-terrain test); LumaEditor runs, rock has the component, blend variant compiles, console 0 errors/0 warnings.
- Follow-ups: live cache refresh on sculpt (uploads once); normal-channel terrain blend; optional true GPU surface-cache pass. Nothing committed.

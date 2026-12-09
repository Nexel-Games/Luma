# Luma Character & Animation Pipeline — Program Tracker

> The single source of truth for building Luma's **AAA character pipeline**:
> import → skeleton → skinning → materials → retargeting → animation graph →
> runtime. Every item here is a real, verifiable deliverable. **No shortcuts, no
> placeholders, no demo stand-ins, no "good enough" — a feature is done only when
> it fully works and is proven with evidence.**
>
> Reference architecture: **Unreal Engine 5.8** source at `D:/output/UnrealEngine-5.8`
> (study the architecture — `USkeleton`, `USkeletalMesh`/`USkinnedAsset`,
> `USkeletalMeshComponent`, `UAnimInstance`, `FAnimNode`, IK Rig / IK Retargeter,
> GPU skin cache — **never copy code**). Our own dedicated rigging system is the
> **Luma Rig Builder (LRB)** at `D:/Luma Rig Builder`.

**Owner:** user leads; Claude implements incrementally against this board.
**Feeds:** `GOAL.md` Phase 3.6 (Animation) and the `AgentTasks/` T-NNNN board —
this tracker is the detailed program; completed workstreams flip the matching
GOAL.md boxes and get a T-NNNN task card per push.

---

## Status legend
- `✅ DONE` — implemented, builds, **verified working with evidence** (viewport/test/log).
- `🟡 PARTIAL` — foundation exists; explicitly listed gaps remain.
- `🔲 TODO` — not started.
- `[x]` / `[ ]` — individual task done / not done.

## Definition of "done" (applies to every task)
Clear ownership · defined API · proper lifecycle · error handling with **loud,
user-facing diagnostics** (never a silent fallback that hides a broken import) ·
logging · serialization where relevant · a test or a reproducible viewport check ·
editor integration where relevant. **If it can't be demonstrated working, it isn't done.**

---

## Current reality snapshot (audited 2026-11-27)

**What genuinely works today:**
- Core **GPU/CPU skinning path is correct.** A character whose clip matches its
  own skeleton (the Alpha "bot") deforms and animates perfectly in-viewport.
- **Skeletal import** builds `LumaSkeletonData` (joints, parent indices, local
  bind transforms) and `LumaSkinnedMeshData` (mesh + inverse-bind matrices +
  per-vertex influences), grouping all meshes under a shared skeleton node
  (`SkeletalFactory::MeshNamesForSkeleton`).
- **Multi-part Skeletal Assembly** (Erika = Body + Clothes + Eyelashes + Eyes)
  imports and renders as one entity.
- **Animation graph / state machine runs end-to-end**: `ABP_NewAnimation` +
  Character Controller drive Erika on WASD through a state machine.
- CPU pose eval, skin-matrix build, and **name-based** `RetargetAnimationToSkeleton`
  exist in `Engine/Scene/AnimationSystem`.

**What is broken or unproven (this tracker's targets):**
1. **Cross-skeleton retargeting fails.** A Mixamo clip on Erika logs
   *"uses a different skeleton than mesh … and its source rig could not be
   loaded"* and the mesh deforms badly (collapsed/distorted limbs). Name-based
   retarget falls back to garbage rotations. → **W2.**
2. **Material inspector mis-types parameters.** `Base Color Tiling` / `Normal
   Tiling` (a `Math::Vec2`) render as **color swatches** (→ yellow, since
   `{1,1}`→RG), offsets render black, tints white. The entity Inspector draws
   non-scalar material params as colors instead of classifying by type. → **W1.1.**
3. **Material/texture import fidelity unverified** for complex characters (sRGB
   vs linear per channel, normal-map green, correct slot→texture binding). → **W1.2.**
4. **No animation-retargeting stage in LRB.** LRB ships Phases 1–8 (import →
   skeleton → bone mapping → rig gen → IK/FK → constraints → skinning) but **no
   pose/clip retargeting phase** — the exact piece needed to fix (1). → **W2.**

---

## Strategy & approaches considered

**Chosen architecture (the user's design):** Luma does not depend on whatever
skeleton a DCC/Mixamo ships. On import we **migrate any source rig into one
canonical Luma-native rig via LRB** (bone-map → generate rig → transfer skin),
then **retarget all animation onto that canonical rig**. This makes retargeting
deterministic — the UE approach (`USkeleton` compatibility + IK Rig/Retargeter),
built as our own.

**Sequencing — approaches weighed:**
- **A — Import fidelity first (CHOSEN).** Fix materials/texture binding and verify
  skeletal import correctness before layering retargeting. Rationale: LRB
  inherits any garbage from a bad mesh import (bad bind pose / weights / materials
  = bad retarget output no matter how good the retargeter is). Fast, visible wins.
- **B — LRB integration first.** Bigger architectural payoff sooner, but validates
  a retargeter against possibly-dirty imports and delays visible progress. Rejected
  as the *first* increment; it becomes the main thrust (W2) right after W1.
- **C — Patch name-based retarget only.** Cheapest, but it's the band-aid that
  produced today's state and never reaches AAA. Rejected.

**LRB integration model:** LRB's core modules (`LumaRigCore`, `LumaRigMath`,
`LumaRigSkeleton`, `LumaRigBoneMapping`, `LumaRigSolvers`, `LumaRigSkinning`) are
deliberately dependency-free of its UI/OpenGL. We link those cores into the engine
import path as a native library (not an offline bake tool), per LRB's stated design
goal. Decided; see W2.1.

---
---

# W1 — IMPORT FIDELITY · 🟡 PARTIAL · **(first increment)**

**Goal:** any character we import looks *materially correct* and is structurally
sound (right textures in right slots, correct color space, one shared skeleton,
valid bind pose, correct bounds) — before we touch retargeting.
**Definition of phase done:** Erika (and one other complex character) import with
correct materials/textures and a validated skeleton/bind-pose, with zero silent
fallbacks; every mismatch is surfaced to the user.

### W1.1 Material parameter typing in the Inspector · 🔲 TODO · *(confirmed bug)*
Root cause: the entity Inspector's material-parameter drawer renders every
non-scalar param as a color swatch. `Base Color Tiling`/`Normal Tiling` (`Vec2`)
→ yellow; offsets → black; tints → white.
- [ ] Classify each `MaterialParameter` by value type: **Scalar** (slider/number),
      **Vec2** (two numeric fields — tiling/offset), **Color** (swatch + picker).
      Reuse/extend `Material::IsColorParameter`; add `IsVec2Parameter`/dimension query.
- [ ] Inspector material section draws the widget matching the type (numeric
      Vec2 for tiling/offset, color only for true colors).
- [ ] Verify the stored values are correct Vec2s (display bug vs data bug) and
      fix storage if the migration wrote a color where a Vec2 belongs.
- [ ] Round-trip: edit tiling in Inspector → save → reload → value preserved.
- **DoD:** Erika's `Base Color Tiling` shows `1.0, 1.0` as numbers, editable; no
  yellow/black bars anywhere for tiling/offset params. Screenshot evidence.

### W1.2 Texture & material-slot import fidelity · 🔲 TODO · *(investigate+fix)*
- [ ] Audit `TextureFactory`/`MaterialFactory`/`MaterialPipeline`: confirm
      base-color sampled sRGB, normal/roughness/metallic/AO sampled **linear**,
      normal green channel handled (DirectX vs OpenGL convention).
- [ ] Confirm each imported texture binds to the correct material slot per the
      source material (no cross-wiring; `_tmp_skin` etc. are the *real* source
      maps, verify they land on the right inputs).
- [ ] Confirm per-part materials on a multi-part assembly map 1:1 to source
      materials (Body/Clothes/Eyes each keep their own material + maps).
- [ ] Surface a clear import report of every texture/material created and bound.
- **DoD:** Erika renders with correct albedo/normal/roughness (no washed-out or
  wrong-gamma surfaces); import report lists every map and its slot. Screenshot evidence.

### W1.3 Skeleton & bind-pose validation on import · 🟡 PARTIAL
- [ ] Verify all parts of a multi-part assembly resolve to **one** skeleton asset
      (not per-part); fail loudly if a source ships mismatched sub-skeletons.
- [ ] Validate inverse-bind matrices and bind pose against the skeleton
      (`LumaSkinnedMeshData::IsValid`) and report any joint without influences.
- [ ] Compute and store a correct combined AABB across all parts (culling/bounds).
- [ ] Validate influence weights sum to ~1.0 per vertex; normalize + warn otherwise.
- [ ] **(found 2026-11-27)** Skeletal-mesh (`.lskmesh`) thumbnails generate on the
      **main thread** when GPU-rendered types should stay off it — `ContentBrowserTests`
      "Thumbnails load on worker threads" fails (ContentBrowserTests.cpp:460). Fix the
      thumbnail threading path for skeletal types.
- **DoD:** importing Erika logs one skeleton, a valid bind pose, normalized weights,
  and correct bounds; a deliberately-broken source produces a clear error, not a
  silent bad mesh.

### W1.4 Import diagnostics — no silent fallbacks · 🔲 TODO
- [ ] Replace silent retarget/skeleton fallbacks with explicit, user-visible
      warnings in the Console *and* the Import dialog (what mismatched, what we did).
- [ ] Add an "Import Summary" surface per character (parts, skeleton, materials,
      textures, clips, warnings).
- **DoD:** the current *"source rig could not be loaded"* case shows an actionable
  message telling the user retargeting is needed (bridges into W2).

### W1.5 Combine split skeletal meshes on import · ✅ DONE · *(verified in editor)*
Root cause of the "character comes in as separate meshes" bug: the importer wrote
**one `.lskmesh` per source mesh node** (e.g. `SK_Alpha_Joints` + `SK_Alpha_Surface`),
so a character looked right only where something re-assembled the parts (main
viewport); `MaterialPreview`/Rig Builder, and the asset itself, were fragmented.
- [x] `ModelTranslator::BuildSkinnedMeshes` now **merges** all mesh nodes sharing a
      skeleton into one `LumaSkinnedMeshData` — a submesh (section) per part, skin
      influence ranges kept parallel to the merged vertex buffer, shared joints'
      inverse-binds verified consistent (was previously *"combining not supported"*).
- [x] `SkeletalFactory` writes the merged result; `MeshPipeline` plans **one asset
      per skeleton** (named `SK_<skeleton>`) when combining.
- [x] New **`combineSkeletalMeshes`** mesh setting, **default ON** (separate from the
      static `combineMeshes`, which stays off so static-mesh import is unchanged);
      opt out in the Import dialog to keep parts split.
- [x] Tests: 2-part glTF fixture + translator-merge / pipeline-plan / factory-write
      tests; full `[import]` suite green (915 assertions). Import-dialog layout test
      updated for the new settings row.
- **DoD:** ✅ re-imported a character → one `SK_<skeleton>` skeletal mesh, a section
  per part, bound to one skeleton; renders whole, no "Skeletal Assembly / Total Parts"
  split. Verified in-editor 2026-11-28 (screenshot). *(Changes uncommitted — layered
  on in-progress skeletal-import WIP.)*

---
---

# W2 — LUMA RIG SPINE & RETARGETING (LRB integration) · 🔲 TODO · **(main thrust)**

**Goal:** one canonical Luma-native rig per character, produced by migrating the
imported source rig through LRB; all animation retargets onto it deterministically.
Fixes the root cause of Erika's deformation.
**Definition of phase done:** a Mixamo clip authored on skeleton X plays correctly
on Erika (skeleton Y) after both are migrated to Luma rigs — no distortion, no
"source rig could not be loaded."

> **Integration model (decided 2026-11-27):** LRB's **core modules link into the
> engine as native static libs** (`LumaRig::Math/Core/Diagnostics/Skeleton/
> BoneMapping/Constraints/Solvers/Skinning/Assets/Rig/Importers` — all already
> dependency-free of UI/OpenGL). LRB's **editor UI (Dear ImGui) and viewport
> renderer (OpenGL 3.3) are NOT ported — they are rebuilt in Luma's Slate + Vulkan
> RHI** as a dockable **Rig Builder** window, registered through `PanelRegistry`
> exactly like the Material and Animation Blueprint editors. Detailed task list for
> the in-engine feature set is expanded from the user's LRB roadmap — **pending.**

### W2.1 Link LRB core modules into the engine · ✅ DONE
- [x] Add the dep-free LRB core libs to the engine build (`ThirdParty/LumaRig` +
      `ThirdParty/glm`); exclude `LumaRigEditorLib`, `Source/Rendering` (OpenGL),
      `imgui_docking`. All 11 cores compile + link in-engine (commit 549f6899).
- [x] Reconcile engine ↔ LRB math — `Engine/Rig` (`Luma::Rig`) owns the glm↔
      `Luma::Math` boundary; both column-major / (x,y,z,w) right-handed, so copies.
      Pinned by RigMathTests (no-transpose, convention). Smoke: LRB auto-mapper runs
      in-engine (commits 1d9d826f, 45ceb6ca).
- [ ] Define the **Luma-native rig asset** format (canonical skeleton + bone-map +
      control rig + skin) and its serialization; round-trip test. *(deferred to the
      next plan — format locked once the authoring feature set is known.)*
- **DoD:** engine builds and links LRB cores ✅; rig-asset round-trip pending.

### W2.1b Rig Builder editor window (Slate + Vulkan) · 🟡 PARTIAL *(shell done)*
- [x] Rig Builder is a full-screen **editor window** (not a dock panel) in the
      window strip — like the Material Editor / Code Editor — opened from
      **Window ▸ Rig Builder**. Core `RigBuilderWindow` owns the content; a new
      `openWindow(windowId)` hook on `PluginEditorServices` lets the **opt-in
      `RigBuilder` plugin** open it (plugin disabled → no menu entry). Shell calls
      `Luma::Rig` live to prove the editor→Engine/Rig→LRB chain (commits a1f4138c→83fcd7f8).
- [ ] Rebuild LRB's **viewport** on Luma's Vulkan RHI (mesh + skeleton + rig-shape
      rendering, camera) — replacing `OpenGLViewportRenderer`.
- [ ] Rebuild the LRB panels in Slate: **Rig Inspector, Bone Mapping, Skin Weight
      Editor**, and the skeleton/rig outliner — feature parity with the standalone.
- [ ] Wire the panels to the linked LRB cores (no logic rewrite — UI calls cores).
- **DoD:** open the Rig Builder window in-engine, import/select a character, and see
  skeleton + rig + skin-weight heatmap render and respond — matching standalone LRB.

> **Architecture note (confirmed with user):** rig **migration-on-import** is
> always-on engine **core** (`Engine/Rig` + LRB cores, no plugin needed); the
> **authoring UI** is the opt-in `RigBuilder` **plugin**. So imports always
> rebuild into the Luma canonical rig even with the plugin disabled.

### Log
- _2026-11-27 — W2.1 landed: LRB cores + glm vendored, `Engine/Rig` glm↔Luma math
  bridge (tested), in-engine smoke of LRB auto-mapper, and the Rig Builder window
  shell as an editor plugin. 4 commits on `dev` (549f6899 → a1f4138c)._

### W2.1c Rig Builder window content — panels + viewport (from LRB roadmap) · 🟡 IN PROGRESS
The window hosts its **own** workspace (no Home panels), per LRB spec §5/§19. Panels
to build in Slate, driven by the vendored LRB cores (Phases 1–8 logic already exists):
- [~] **Character Viewport** (Vulkan) — rebuild LRB's OpenGL viewport on Luma's RHI.
      **Done:** renders the *selected* character (full multi-part assembly) in bind
      pose via the shared `MaterialPreview` renderer, **drag-to-orbit**, cyan
      **skeleton/bone overlay** with a **Show Skeleton** toggle, grid/floor + sky,
      "select a character" empty state (verified 2026-11-28). Wheel zoom, F/R,
      Show Mesh/Skeleton/Grid, shared level-viewport pill toolbar. **Pending:** pan,
      x-ray, picking, gizmos, wireframe, skin-weight heatmap, rig-control viz.
- [x] **Window shell** — rebuilt on the editor's `Slate::DockSpace` (drag-to-redock,
      splitters, Reset Layout), level-editor menu bar/toolbar, Inspector-style Details.
- [~] **Skeleton Hierarchy** — outliner-style bone tree, search, select, expand/collapse,
      mapped-slot tags. **Pending:** create/delete/reparent/mirror (Phase 3 editing).
- [~] **Rig Inspector (Details)** — character, selected bone (parent, children, bind
      location, rig slot), camera. **Pending:** joint limits, control properties.
- [~] **Bone Mapping** — `Luma::Rig` API (`BoneMapping.h`: templates, `AutoMapBones`,
      `ValidateBoneMapping` over the vendored LRB mapper/validator, `[bonemapping]`
      tests); panel with template picker, auto-map on open, per-slot searchable bone
      picker, assign-selected/clear, required-coverage bar, validation → Console.
      **Pending:** custom template slots, persisting the mapping (W2.2).
- [~] **Luma Rig (control rig)** — `Luma::Rig::BuildControlRig` over the vendored
      `RigGenerator` (control per mapped slot + root + limb pole vectors, driven
      bone, parent chain, shape/color/size, world rest pos; `[rigbuild]` tests).
      **Rig panel** lists controls grouped by category, selectable (reveals the
      driven bone in the Skeleton tree); **Build Rig** in the Rig menu + toolbar;
      Details shows the rig. **Viewport control gizmos**: bone-oriented wireframe
      rings/boxes/diamonds/arrows in control colors, Show > Rig Controls toggle,
      drawn through the overlay-line path. **Pending:** editing/posing controls.
- [ ] **Skin Weight Editor** — influence viz, paint, normalize, smooth, mirror (Phase 8).
- [ ] **Rig Asset Browser**, **Console**, **Rig Validation** panels.
- [ ] **Control Rig Graph** (Phase 9), **Animation Timeline / Pose testing** (Phase 10).
- **DoD:** open the Rig Builder window, import/select a character, and author a rig —
  skeleton + rig + skin-weight heatmap render and respond, matching standalone LRB.

### W2.2 Migrate-on-import: source rig → Luma rig · 🟡 IN PROGRESS
- [x] On skeletal import, auto-map the source skeleton onto the Luma humanoid rig +
      validate (`Luma::Rig::MigrateSkeleton`), in `CreateSkeletonAsset`. Always-on.
- [x] Generate the Luma control rig at import (shared `BuildControlRig`). NOTE: the
      control rig drives the character's OWN bones (semantic slots), so skin weights
      do NOT need re-expressing — compatibility is at the control/slot level.
- [x] Persist mapping + rig as a `.lrig` JSON sidecar beside the `.lskeleton`
      (`WriteRigDocument`/`ReadRigDocument`; `[migration]` round-trip tests). Skips
      non-humanoid skeletons (<60% required coverage); logs result to the console.
- [x] Load the persisted `.lrig` in the Rig Builder on open (shows the imported rig
      + mapping, marked "imported"; bridge `LoadedSkeletonAssetPath` + `loadRig` hook).
      Any manual edit (Auto-Map, assign, Build Rig) drops the "imported" marker.
- [ ] Consume the rig at runtime / for animation (bind clips to the control rig).
- **DoD:** importing Erika yields a Luma rig + validated bone map; importing the
  bot yields its own; both logged and inspectable.

### W2.3 Animation retargeting (the missing LRB stage) · 🔲 TODO
- [ ] Build pose/clip retargeting: express a source clip's bone transforms onto
      the target Luma rig via the bone map (translation retarget for root/pelvis,
      rotation retarget for limbs; handle differing bind poses/proportions).
- [ ] Replace/supersede name-based `RetargetAnimationToSkeleton` with the rig-based
      path; keep name-based as a fast path only when skeletons are identical.
- [ ] Options that matter for quality: retarget root motion, preserve foot
      placement baseline (full IK is W4), scale/proportion compensation.
- **DoD:** the Mixamo `A_mixamo_com` clip plays on Erika with correct, undistorted
  deformation in the viewport. Side-by-side before/after screenshot evidence.

### W2.4 Skeleton compatibility & clip sharing · 🔲 TODO
- [ ] A clip imported against one skeleton is reusable on any character sharing the
      same Luma rig (UE `USkeleton`-compatibility analogue).
- [ ] Clear UI for "which rig does this clip target" and compatible-mesh resolution.
- **DoD:** one Mixamo locomotion set drives both Erika and a second human character.

---
---

# W3 — ANIMATION GRAPH / STATE MACHINE HARDENING · 🟡 PARTIAL

**Goal:** the AnimationBlueprint graph is production-grade — correct blending,
transitions, parameters, and evaluation — on top of the now-reliable rig.
**Definition of phase done:** a multi-state locomotion graph (idle/walk/run +
blendspace) runs with smooth transitions driven by parameters, no pops, no glitches.

### W3.1 Audit & fix the existing graph runtime · 🔲 TODO
- [ ] Review `AnimationBlueprintCompiler` / `AnimationGraphCompiler` /
      `AnimationInstance` for correctness against the rig-based pose pipeline.
- [ ] Verify state-machine transition evaluation, blend durations, and pose
      blending (`AnimationPoseBlending`) produce no discontinuities.
- **DoD:** documented pass with each node type exercised by a test graph.

### W3.2 Blend spaces & parameter-driven blends · 🔲 TODO
- [ ] 1D/2D blend spaces (speed, direction) feeding the state machine.
- [ ] Parameter binding (Speed, IsMoving already exist) validated end-to-end.
- **DoD:** Erika's walk/run blends by speed parameter with no foot-slide pops
  beyond what root motion/IK (W4) will later remove.

### W3.3 Animation notifies & events · 🔲 TODO
- [ ] Notify track architecture (footsteps, gameplay events) on clips.
- **DoD:** a footstep notify fires at the correct frame during playback.

---
---

# W4 — AAA ANIMATION FEATURES · 🔲 TODO

**Goal:** the features that separate a working pipeline from a AAA one. Scoped
after W1–W3 land; detailed when we get here.
- [ ] Root motion (extract + drive the Character Controller from the clip).
- [ ] Foot IK / full-body IK on top of the LRB solvers (W6-era LRB work).
- [ ] Additive & layered animation (aim offsets, upper-body overrides).
- [ ] GPU skin-cache / performance pass; skeletal LODs; bone-count limits.
- [ ] Morph targets / blend shapes (facial), if characters need them.
- [ ] Animation compression + streaming.

---

## LRB 15-phase roadmap (Brickstar Games spec — feeds W2)

Standalone LRB is **done through Phase 8**; its cores are now vendored in-engine.
Remaining phases (done in-engine against the vendored cores, or ported from LRB):
- [x] 1 App Foundation · 2 Import · 3 Skeleton · 4 Bone Mapping · 5 Rig Gen ·
      6 IK/FK · 7 Constraints · 8 Skinning *(standalone-complete; cores vendored)*
- [ ] **9 Control Rig Graph** — node-based rig authoring (reuse Luma GraphEditor).
- [ ] **10 Animation & Pose Testing** — playback, timeline, pose library, blend.
- [ ] **11 Animation Retargeting** — source→target map, proportional correction,
      root motion (this IS tracker **W2.3**; fixes Erika's cross-skeleton deform).
- [ ] **12 Advanced Rigging** — creatures/quadrupeds, facial, twist bones, correctives.
- [ ] **13 Asset Serialization** — versioned Luma rig assets (tracker **W2.1 rig-asset**).
- [ ] **14 Optimization & Validation** — profiling, malformed-asset + large-skeleton tests.
- [x] **15 Engine Integration** — *in progress*: native plugin ✅, plugin-manager entry ✅,
      dedicated window in the strip ✅, own workspace / no Home panels ✅; still: engine
      rendering viewport, asset registry, skeletal-anim + **LABG** integration, runtime eval.

---

## How we work this board
1. Take the top unchecked task in the active workstream (W1 first).
2. Implement it fully — build green, verified in-viewport or by test.
3. Flip the box, add a dated one-line note below its sub-phase.
4. On push, add/update the matching `AgentTasks/` T-NNNN card and, when a
   workstream completes, flip the related `GOAL.md` Phase 3.6 box.

### Log
- _2026-12-08 — **Third-person standalone proven end-to-end** (branch
  `claude/third-person-playable-impl`). W2.3 runtime retarget now runs outside the
  editor: a new engine `AnimationBlueprintSystem` (`ISceneSystem`) compiles the ABP,
  retargets Mixamo Idle/Walk/Run through the `.lrig` and poses the character in the
  **standalone** `Runtime/Sandbox` build. Added a pure-XGraph spring-arm follow camera,
  camera-relative movement, standalone gameplay wiring (XGraph + ABP + input), and a
  standalone **world renderer** (shared `Engine/SceneRender` module). Verified: the
  ThirdPersonDemo project renders + animates in `LumaEngine.exe`. Full write-up:
  `Task-Dos/THIRD_PERSON_PLAYABLE_LEVEL.md` §7._
- _2026-11-27 — Tracker created. W1 chosen as first increment. Diagnosed:
  engine skinning correct; retarget is the deformation root cause; Inspector
  Vec2-as-color confirmed; LRB has no retarget phase yet._
- _2026-11-28 — **W1.5 done**: skeletal import now merges split parts sharing a
  skeleton into one `.lskmesh` (section per part); new `combineSkeletalMeshes`
  setting default ON; `[import]` suite green (915 assertions); verified in-editor.
  **W2.1c Character Viewport** partially done: selected character (whole assembly)
  + skeleton overlay + orbit render in the Rig Builder window. All uncommitted
  (layered on in-progress skeletal-import WIP)._
- _2026-11-28 — Rig Builder window rebuilt on `Slate::DockSpace` with level-editor
  chrome (viewport pill widgets moved to `Slate/ViewportToolbar.h`, shared with the
  level viewport). **Bone Mapping** built: `Luma::Rig` mapping API + panel; `[rig]`
  suite green (8 cases / 61 assertions). Mapping is per-session (not persisted yet).
  Uncommitted._
- _2026-11-28 — **Luma Rig generation** wired: `BuildControlRig` exposes the
  vendored `RigGenerator` in plain engine types; Rig Builder gets a Rig panel +
  Build Rig action (validates the mapping first, reports to Console). `[rig]`
  suite green (9 cases / 84 assertions). Next: run mapping+rig at skeletal import
  and persist them (W2.2 import-time); viewport control gizmos. Uncommitted._
- _2026-11-28 — Viewport control gizmos added (oriented single-ring FK controls,
  sized down to limb scale). Rig Builder now renders through its OWN preview scene
  (`m_characterPreview`), separate from the material/thumbnail preview, per review.
  `[rig]` green (9/84). Uncommitted._
- _2026-11-28 — **W2.2 import-time done**: skeletal import now auto-maps + validates +
  builds the Luma control rig and writes a `.lrig` sidecar next to the skeleton
  (`Engine/Rig/Migration.*`; hook in `SkeletalFactory::CreateSkeletonAsset`;
  AssetImport now links Luma::Rig). Non-humanoid skeletons skipped. `[rig]` green
  (12 cases / 111 assertions). Next: load the `.lrig` in the Rig Builder on open.
  Uncommitted._
- _2026-11-28 — Rig Builder now loads the persisted `.lrig` on character open
  (falls back to live auto-map when none). `[rig]` green (12/111). Uncommitted._

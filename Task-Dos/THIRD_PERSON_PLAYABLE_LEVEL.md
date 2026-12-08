# Third-Person Playable Level — Capability Audit, Scaffold & Gap Plan

> **Goal of this document:** ensure Luma can *build and play a level with an
> animated third-person character* — import animations → auto-rig to the Luma
> `.lrig` → drive a locomotion Animation Blueprint from a Character Controller →
> play. This is the detailed companion to `CHARACTER_PIPELINE_TRACKER.md` (W2/W3)
> and `GOAL.md` §3.6 (Animation) / §6.2 (Templates).
>
> **Authored in a headless Linux cloud session that CANNOT build (MSVC + Vulkan,
> Windows-only) or run the editor.** Everything here is grounded in the code by
> `file:line`, but the code sketches below are **UNBUILT** — compile, fix, and
> verify them in a machine session. Nothing here flips a tracker box to DONE.

---

## 1. End-to-end path — what already works (verified by reading)

The pipeline is ~90% present. Confirmed in code:

| Stage | Status | Where |
|---|---|---|
| Import merges multi-part skeletal meshes into one `.lskmesh` (section/part) | ✅ | `Engine/AssetImport/src/Translators/ModelTranslator.cpp` (BuildSkinnedMeshes); tracker W1.5 |
| Import auto-maps source skeleton → Luma humanoid rig, builds control rig, writes `.lrig` sidecar (always-on) | ✅ | `Engine/Rig/src/Migration.cpp`; hook in `Engine/AssetImport/src/Factories/SkeletalFactory.cpp` (`CreateSkeletonAsset`) |
| Cross-skeleton retarget through the `.lrig` sidecars | ✅ | `Engine/Rig/src/Retarget.cpp`; `Editor::RetargetClipThroughRigSidecars`, wired as the ABP compile callback at `Editor/LumaEditor/EditorScreen.cpp:3495` (`context.retargetThroughRig`) |
| Animation Blueprint compile → instance → state machine/blend → pose | ✅ | `Engine/Scene/src/AnimationBlueprint*`, `AnimationInstance.cpp`, `AnimationGraphCompiler.cpp` |
| Controller feeds `Speed`/`IsMoving` into the ABP, pose applied as override | ✅ **editor only** | `Editor/LumaEditor/EditorScreen.cpp:3516-3533` (`UpdateAnimationBlueprintPreviews`) |
| Player input (WASD) → `CharacterControllerComponent` during Play | ✅ **editor** | `Editor/LumaEditor/EditorScreen.cpp:7255` |
| CharacterController moves + faces the actor | ✅ (world-space) | `Engine/Scene/src/SceneSystems.cpp:49-73` (`CharacterControllerSystem::FixedUpdate`) |
| Third-person XGraph nodes (jump, velocity, grounded, controller yaw/pitch, possess, set view target, set/get anim param, attach to socket) | ✅ | `Engine/XGraph/src/Nodes/ThirdPersonNodes.cpp` |
| Authoring components reflected + Inspector | ✅ | `Engine/Scene/include/Luma/Scene/Components.h`; `ComponentReflection.cpp`; `Editor/panels/Inspector/src/Inspector.cpp` |
| Play possesses the primary Camera; no default fly controller on it | ✅ | commit `0ab03d02`; `ControllerComponent` doc in `Components.h:316` |

**Net:** in the **editor / Play-in-Editor**, a character with a skeletal
`MeshRenderer` + `AnimationBlueprint` + `CharacterController` will **move and
animate** on WASD today, with clips retargeted onto its Luma rig. That already
satisfies "a playable level with an animated character" *in-editor*.

---

## 2. Real gaps (the only things standing between here and "fully playable")

### Gap 1 — No **engine-side** Animation Blueprint runtime system (standalone parity) · 🔲
The ABP is instantiated / retargeted / parameter-driven / pose-applied **only in
the editor** (`EditorScreen.cpp:3516`). There is **no `ISceneSystem`** in
`Engine/Scene` that does this during Play, so a **packaged / standalone** build
(`Runtime/Sandbox`) will **not animate** the character. This is exactly GOAL §3.6's
"packaged parity unverified".

**Fix shape:** add an `AnimationBlueprintSystem : ISceneSystem` in
`Engine/Scene/src/SceneSystems.cpp` (register next to `CharacterControllerSystem`
at line ~175) that, per entity with `AnimationBlueprintComponent` + skeletal
`MeshRendererComponent`:
1. lazily compiles+initializes an `AnimationInstance` (cache keyed by entity),
2. reads the sibling `CharacterControllerComponent` and sets
   `speedParameter`/`movingParameter` (same math as `EditorScreen.cpp:3517-3523`),
3. `Evaluate`s and writes `AnimationPoseOverrideComponent`.
   The retarget callback (`RetargetClipThroughRigSidecars`) currently lives in
   `Editor::` — to use it at runtime, **lift it (or an equivalent) into
   `Engine/Rig`** so both editor and engine share one retarget entry point. The
   editor preview can then delegate to the engine system instead of duplicating it.

### Gap 2 — Third-person **follow camera** is a stub · 🔲
`xg.camera_and_projection.set_spring_arm_length` only stores a variable
(`Engine/XGraph/src/Nodes/ThirdPersonNodes.cpp:342`); nothing positions a camera.
`set_view_target` only sets the primary camera. So there is **no spring-arm /
follow camera** — the scaffold uses a *static* behind-the-character camera.

**Fix shape (pick one):**
- **Component+system (recommended, authoring-free):** add a
  `ThirdPersonCameraComponent { Entity target; f32 armLength=4.5; f32 height=1.6;
  f32 yaw,pitch; f32 lookSensitivity; }` + a `ThirdPersonCameraSystem` that each
  frame places the camera at `target.pos + boom(yaw,pitch,armLength) + height`,
  looking at the target, consuming mouse-look, optional collision probe via
  `PhysicsApi::Raycast`. Reflect + register like the other components/systems.
- **Back the XGraph nodes:** make `set_spring_arm_length` / a new
  `update_spring_arm` node actually drive a camera transform, so the rig is
  authorable in an XGraph blueprint (the user's stated "XGraph creates the
  third-person controller" path). The nodes already exist; give them real bodies.

### Gap 3 — Movement is world-space, not camera-relative · 🟡 (small)
`CharacterControllerSystem` (`SceneSystems.cpp:67-70`) adds input directly to
world X/Z. For true third-person, WASD should be **relative to camera yaw**, and
the character should face its *movement* direction. Rotate `(right, forward)` by
the active camera's yaw before applying. Small, isolated change; do it with Gap 2
so "forward" means "away from camera".

> Gaps 1–3 are the standard "make it a real third-person controller" work. None is
> required to *see a moving, animating character in the editor today* (section 1),
> but all three are required for a **standalone** third-person game that feels right.

---

## 3. The scaffold in this change

`Templates/ThirdPerson/`
- **`ThirdPerson.lscene`** — a valid, ready-to-open level: sky Environment,
  directional Light (shadows), a 40×40 Ground plane (+BoxCollider), a
  **PlayerCharacter** (skeletal `MeshRenderer` + `AnimationBlueprint` +
  `CharacterController`), and a primary **Third Person Camera** placed behind/above.
  The `MeshRenderer.mesh` and `AnimationBlueprint.blueprint` are **empty
  placeholders** — fill them after import (§4). Empty mesh → draws a Cube + warns,
  so the scene always loads.
- **`README.md`** — quick fill-in steps.
- **`ABP_ThirdPersonLocomotion.spec.md`** — exact spec to author the locomotion
  `.labg` in the Animation Blueprint editor (not hand-authored here: the `.labg`
  payload reuses the Material-Graph node JSON and must pass the LABG validator —
  build it in the editor, where the compiler diagnostic guards it).

This wires GOAL §6.2 "Third Person" from *thumbnail-only* toward a real template
**package**. (Data-driven template *loading* — scaffolding a project from this on
"New Project ▸ Third Person" — is still a separate §6.2 task; for now open the
`.lscene` directly.)

---

## 4. Import workflow — "one skeleton, the rest animations-only"

This is the user's required workflow and the engine supports it; do it in the
Content Browser / Import dialog on the machine:

1. **Import the ONE character** (the hero) from your FBX: **skeleton + mesh +
   (optionally) its bind/idle clip.** Keep `combineSkeletalMeshes` **ON** (default)
   so a multi-part character becomes one `SK_<skeleton>` with a section per part.
   This import auto-writes the `.lrig` sidecar next to the `.lskeleton`.
2. **Import every other locomotion clip ANIMATION-ONLY** — in the Import dialog
   choose **animation only** (no skeleton, no mesh). Each clip records its source
   skeleton so it can be retargeted onto the hero's Luma rig at ABP-compile time.
   Pick a coherent **locomotion set**: Idle, Walk (fwd), Run (fwd), optionally
   Jump/Turn — humanoid.
   - If the dialog lacks a clean "animation-only" toggle, that is the first thing
     to confirm/fix on the machine: verify `AnimationPipeline` / `AnimationFactory`
     (`Engine/AssetImport/src/Pipelines/AnimationPipeline.cpp`,
     `Factories/AnimationFactory.cpp`) imports a clip **without** emitting a
     skeleton/mesh and binds it to the chosen existing skeleton.
3. **Author the locomotion ABP** per `ABP_ThirdPersonLocomotion.spec.md`
   (Idle↔Walk↔Run on the `Speed` float + `IsMoving` bool). Save → note its virtual
   path.
4. **Fill the scaffold**: open `ThirdPerson.lscene`, select **PlayerCharacter**, set
   `MeshRenderer.mesh` = the hero `SK_...` path (and `additionalSkeletalMeshes` for
   extra parts), set `AnimationBlueprint.blueprint` = the ABP path. Keep the
   controller's `Speed`/`IsMoving` names matching the ABP parameters.
5. **Play.** Expect: character stands in Idle, blends to Walk/Run on WASD, faces
   its movement direction. (Follow camera = Gap 2; until then the static camera
   gives a third-person framing.)

---

## 5. Build / verify checklist (machine session — this project's "done" bar)

> This repo's rule: keep the build green, verify in-viewport or by test — "if it
> can't be demonstrated working, it isn't done."

- [ ] `./Scripts/Configure.ps1 && ./Scripts/Build.ps1 -Config Development` — green.
- [ ] `./Scripts/Test.ps1 -Config Development` — in particular
      `LumaTests.exe "[scene][animation]"`, `"[import]"`, `"[rig]"` all pass.
- [ ] Open `Templates/ThirdPerson/ThirdPerson.lscene` — loads with ground, sky,
      light, a placeholder-cube character, static camera (no errors in Console).
- [ ] Do the §4 import + fill, **Play**: character **moves and animates** (Idle →
      Walk → Run by speed), retargeted onto its Luma rig, no collapsed limbs.
      *(Screenshot = the evidence the tracker wants.)*
- [ ] If targeting standalone: close **Gap 1** and confirm `Runtime/Sandbox` also
      animates the character; close **Gap 2/3** for a real follow camera.

---

## 6. Status note for the trackers (do not mark DONE until verified)

- `GOAL.md §3.6` — leave `[ ]` items as-is; the standalone-ABP driver (Gap 1) is
  the concrete remaining code for "packaged parity".
- `GOAL.md §6.2` — Third Person now has a scene scaffold + ABP spec (this change);
  data-driven template *loading* still pending.
- `CHARACTER_PIPELINE_TRACKER.md` — W2.3 runtime retarget is present
  (`RetargetClipThroughRigSidecars`); W3 hardening + Gaps 1–3 here are the path to
  a production third-person controller.

_Authored 2026-12-08 from a cloud session (no build). Scaffold + plan only._

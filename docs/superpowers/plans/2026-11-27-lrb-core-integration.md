# LRB Core Integration + Rig Builder Window Shell — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Vendor the Luma Rig Builder (LRB) dependency-free core libraries into the Luma Engine build, bridge their math to the engine, prove they work linked in, and stand up an empty dockable **Rig Builder** editor window — the foundation every later rig feature sits on.

**Architecture:** LRB's core static libs (`LumaRig::Math/Diagnostics/Core/Skeleton/BoneMapping/Constraints/Solvers/Skinning/Assets/Rig/Importers`) are **vendored unchanged** under `ThirdParty/LumaRig/` and built by the engine's CMake. They keep their internal **glm** math (glm is vendored header-only); a new thin **`Engine/Rig`** module owns the **glm ↔ `Luma::Math`** boundary and is the only engine code that includes LumaRig headers. LRB's ImGui editor and OpenGL renderer are **not** vendored — the editor UI is rebuilt natively; this plan delivers only the dockable window shell, registered through the existing `PanelRegistry`.

**Tech Stack:** C++20, CMake (MSVC), glm (header-only), Assimp (engine's existing `ThirdParty/assimp`), Luma Slate UI, Catch2 (engine test harness).

**Spec:** `CHARACTER_PIPELINE_TRACKER.md` — workstream **W2.1** (link cores) and **W2.1b** (Rig Builder window shell). W2.1c (full feature panels) and the Luma-native rig asset format are **out of scope** here — they await the user's LRB roadmap.

## Global Constraints
- **Preserve LRB core source unchanged.** Vendoring copies LRB's `Source/<module>` verbatim; do not rewrite its glm math or logic. Fixes, if forced, are logged in the plan's notes.
- **Vendored LRB code is third-party:** included as SYSTEM headers so the engine's `/W4 /permissive- /WX` does not apply to it (same treatment as `entt`).
- **Only `Engine/Rig` may include `LumaRig/...` headers.** No other engine or editor module includes glm or LumaRig directly; they go through `Engine/Rig`.
- **Engine math is authoritative at the boundary:** all data crossing into scene/renderer/asset code is `Luma::Math`, never glm.
- **Build stays green in all configs after every task.** No task leaves the tree non-building.
- Copyright headers on vendored files are left intact (LRB is "Brickstar Games").

## Review Focus
- **glm↔Luma matrix convention mismatch** (row/column-major, handedness): a converted transform that round-trips numerically but renders mirrored/transposed. → pinned in Task 2 tests (compare against a hand-computed known matrix, not just A→B→A).
- **Assimp target collision:** LRB's `Importers` wants `assimp::assimp`; the engine already builds Assimp. Double-adding breaks configure. → pinned in Task 1 (configure must succeed reusing the engine's existing target).
- **Quaternion sign/order** in glm↔Luma conversion (wxyz vs xyzw, negated-but-equivalent): → pinned in Task 2 tests (assert component order and rotate a vector, not just equality).
- **Panel id collision / dock persistence:** a `rigbuilder` panel id clashing with an existing id, or not surviving layout save/load. → pinned in Task 4 (unique id asserted; open/close persists).
- **Window-menu visibility:** the window must be openable when closed by default. → pinned in Task 4 (registered with `showInWindowMenu = true`, `openByDefault = false`).

---

### Task 1: Vendor glm + LRB cores and build them with the engine

**Files:**
- Create: `ThirdParty/glm/` (vendored glm headers, header-only)
- Create: `ThirdParty/LumaRig/Source/<module>/...` — copy verbatim from `D:/Luma Rig Builder/Source/{Math,Diagnostics,Core,Skeleton,BoneMapping,Constraints,Solvers,Skinning,Assets,Rig,Importers}` (each module's `include/`, `src/`, `CMakeLists.txt`)
- Create: `ThirdParty/LumaRig/CMakeLists.txt` — top-level shim: define `lrb_configure_warnings()` (treat LRB as SYSTEM/no-WX), expose a `glm::glm` INTERFACE target pointing at `ThirdParty/glm`, alias the engine's existing Assimp as `assimp::assimp` if not already defined, then `add_subdirectory` each vendored module
- Modify: `CMakeLists.txt` (root) — `add_subdirectory(ThirdParty/LumaRig)` placed **after** the Assimp target exists (after `Engine/Asset`/wherever Assimp is added), guarded by the same `LUMA_BUILD_*` option style as neighboring modules

**Interfaces:**
- Consumes: the engine's existing Assimp target.
- Produces: CMake targets `LumaRig::Math`, `::Diagnostics`, `::Core`, `::Skeleton`, `::BoneMapping`, `::Constraints`, `::Solvers`, `::Skinning`, `::Assets`, `::Rig`, `::Importers` available to the rest of the build.

- [ ] **Step 1: Copy** the eleven LRB core modules and glm into `ThirdParty/` as listed. Exclude `Source/Editor`, `Source/Rendering`, and any `imgui`/`glad`/`glfw`.
- [ ] **Step 2: Write** `ThirdParty/LumaRig/CMakeLists.txt` shim and add the root `add_subdirectory`. Reconcile the Assimp target (reuse, don't re-add).
- [ ] **Step 3: Configure** the project.
  Run: `cmake -S . -B build/<preset>` (project's existing preset)
  Expected: configures with no "target already exists" / missing-glm errors; `LumaRig::*` targets listed.
- [ ] **Step 4: Build** just the LRB core targets.
  Run: `cmake --build build/<preset> --target LumaRigCore LumaRigSkeleton LumaRigBoneMapping LumaRigSkinning LumaRigSolvers`
  Expected: all compile and link (static libs produced).
- [ ] **Step 5: Commit** — `chore(rig): vendor LRB core libraries + glm into engine build`

---

### Task 2: `Engine/Rig` module — glm ↔ Luma::Math conversion layer

**Files:**
- Create: `Engine/Rig/include/Luma/Rig/RigMath.h`
- Create: `Engine/Rig/src/RigMath.cpp`
- Create: `Engine/Rig/CMakeLists.txt` (`add_library(LumaRig_Engine ...)` → alias `Luma::Rig`; links `Luma::Core Luma::Math` PUBLIC and `LumaRig::Math` PRIVATE; glm as SYSTEM/PRIVATE)
- Modify: `CMakeLists.txt` (root) — `add_subdirectory(Engine/Rig)`
- Test: `Tests/Rig/RigMathTests.cpp` (+ register in the test CMake like existing suites)

**Interfaces:**
- Produces (in `namespace Luma::Rig`):
  - `Math::Vec3 ToLuma(const glm::vec3&)` / `glm::vec3 ToGlm(const Math::Vec3&)`
  - `Math::Mat4 ToLuma(const glm::mat4&)` / `glm::mat4 ToGlm(const Math::Mat4&)`
  - `Math::Quat ToLuma(const glm::quat&)` / `glm::quat ToGlm(const Math::Quat&)`
  - Conventions documented in the header (glm column-major; Luma's storage order stated explicitly).

- [ ] **Step 1: Write the failing tests** in `Tests/Rig/RigMathTests.cpp`:
  - `vec3 round-trips`: `ToLuma(ToGlm(v)) == v` for a non-trivial vector.
  - `mat4 matches a hand-computed value`: build a known translate+rotate in glm, convert, assert each element equals the hand-computed `Luma::Math::Mat4` (catches transpose/handedness — not just round-trip).
  - `quat rotates correctly`: convert a 90°-about-Y glm quat, rotate `(1,0,0)` via `Luma::Math`, assert ≈ `(0,0,-1)` (or the engine's documented convention), and assert component order.
- [ ] **Step 2: Run tests, verify they fail** (functions undefined).
  Run: `ctest --test-dir build/<preset> -R RigMath --output-on-failure`
  Expected: FAIL (unresolved / assertion).
- [ ] **Step 3: Implement** the `ToLuma`/`ToGlm` overloads in `RigMath.cpp` per the signatures above, matching the matrix/quat conventions the tests pin.
- [ ] **Step 4: Run tests, verify they pass.** Expected: PASS.
- [ ] **Step 5: Commit** — `feat(rig): add Engine/Rig module with glm<->Luma::Math bridge`

---

### Task 3: Smoke-link an LRB core call from engine code

**Files:**
- Create: `Engine/Rig/include/Luma/Rig/RigCore.h` (facade header; no glm/LumaRig types in its public signatures)
- Create: `Engine/Rig/src/RigCore.cpp` (includes LumaRig headers; uses the Task 2 bridge)
- Modify: `Engine/Rig/CMakeLists.txt` — link `LumaRig::Skeleton LumaRig::BoneMapping` PRIVATE
- Test: `Tests/Rig/RigCoreSmokeTests.cpp`

**Interfaces:**
- Consumes: Task 2 conversions; `LumaRig::Skeleton`, `LumaRig::BoneMapping`.
- Produces (in `namespace Luma::Rig`): `struct BoneMapResult { int mappedCount; bool ok; };`
  `BoneMapResult AutoMapHumanoidSmoke(const std::vector<std::pair<std::string,int>>& jointsAndParents);`
  — builds a LumaRig working skeleton from the given joints, runs LRB's humanoid auto-mapper, returns how many bones mapped. (Pure proof the vendored cores execute in-engine.)

- [ ] **Step 1: Write the failing test** in `Tests/Rig/RigCoreSmokeTests.cpp`: feed a minimal humanoid joint list (hips→spine→head, arms, legs with LRB-recognized names) to `AutoMapHumanoidSmoke`; assert `result.ok` and `result.mappedCount >= <N>` (N = the recognizable core bones in the fixture).
- [ ] **Step 2: Run test, verify it fails.**
  Run: `ctest --test-dir build/<preset> -R RigCoreSmoke --output-on-failure`
- [ ] **Step 3: Implement** `AutoMapHumanoidSmoke` in `RigCore.cpp` using LRB's `WorkingSkeleton` + `AutoBoneMapper` (humanoid template). Keep LumaRig types out of the public header.
- [ ] **Step 4: Run test, verify it passes.**
- [ ] **Step 5: Commit** — `test(rig): prove vendored LRB cores run linked into the engine`

---

### Task 4: Dockable Rig Builder window shell

**Files:**
- Create: `Editor/panels/RigBuilder/include/Luma/Editor/Panels/RigBuilderPanel.h`
- Create: `Editor/panels/RigBuilder/src/RigBuilderPanel.cpp` (draws a placeholder: title + "Rig Builder — coming online" state, using existing Slate widgets; no LRB logic yet)
- Create: `Editor/panels/RigBuilder/CMakeLists.txt`; add to `Editor/panels/CMakeLists.txt`
- Modify: `Editor/LumaEditor/EditorScreen.cpp` (~line 2873–2913 panel block) — register the panel via the local `panel(...)` helper + `panels.Register(...)`

**Interfaces:**
- Consumes: `Editor::PanelRegistry`, `Editor::PanelDesc`, the `panel(...)` helper in `EditorScreen.cpp`.
- Produces: a registered `PanelDesc{ id="rigbuilder", title="Rig Builder", icon=<existing editor icon>, owner="Engine", showInWindowMenu=true, openByDefault=false, closable=true }` with a `draw` callback into `RigBuilderPanel`.

- [ ] **Step 1: Write a failing registration check** (headless, in the editor/panel test suite if one exists; else a minimal test linking the panel lib): after the editor registers panels, `EditorPanels().Find("rigbuilder") != nullptr` and its `showInWindowMenu` is true. If no such harness exists, replace with a build-time assertion task note and verify manually in Step 4.
- [ ] **Step 2: Run it, verify it fails** (panel not yet registered).
- [ ] **Step 3: Implement** `RigBuilderPanel` (placeholder draw) and register it in `EditorScreen.cpp` with the `PanelDesc` above.
- [ ] **Step 4: Build the editor and verify the window.**
  Run: `cmake --build build/<preset> --target LumaEditor`
  Expected: builds; launching the editor shows **Window ▸ Rig Builder**, which opens a dockable tab that docks into the strip. (User visually confirms; screenshot to the tracker log.)
- [ ] **Step 5: Commit** — `feat(editor): add dockable Rig Builder window shell`

---

## Notes / deferred (next plan, after the LRB roadmap)
- Luma-native **rig asset** format + serialization (W2.1 third bullet) — deferred until the feature set is known so we don't lock the format prematurely.
- Rig Builder **Vulkan viewport** + the Skeleton / Bone Mapping / Skin Weight panels (W2.1b full, W2.1c) — next plan.
- LRB `Importers`/`Assets` are vendored and linked but not yet wired into the engine import path (that's W2.2 migrate-on-import).

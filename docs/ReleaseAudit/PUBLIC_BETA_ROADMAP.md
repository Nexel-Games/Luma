# Luma Engine — Public Beta Roadmap

Last assessed: 2026-12-04. Owner: engine maintainers and all agents working in this repository.

## Mandatory maintenance

Every agent working on Luma Engine must read this roadmap before changing the engine. Before finishing its task, the agent must update the relevant entries below when its work changes a capability, status, dependency, blocker, or verification result. Record the date, exact build/test or runtime check, result, and remaining work. Keep statuses evidence-based and replace stale claims. A task unrelated to roadmap items should add or update an appropriate entry when it affects beta readiness. Do not mark a milestone complete based solely on code existing, a unit test, or a successful compile. Preserve subsystem checkpoints under `.agent/` and link them here when useful.

Status meanings: **Missing** = no usable end-to-end implementation found; **Partial** = implementation exists but a required path is incomplete or unverified; **Verify** = source exists but current end-to-end behavior is not established; **Done** = all acceptance evidence recorded on the candidate build. Priorities: **P0** blocks the promised first public beta; **P1** required for a trustworthy beta experience; **P2** advanced capability to finish or explicitly exclude from the published beta feature list. These are planning classifications, not a claim that every P2 feature is complete or safe to advertise.

## Beta promise and release gate

Windows x64 users can install the editor on supported hardware, create a project, make an interactive 3D game using documented tools, play and save it, package it into a standalone folder, and run that folder on another supported Windows machine without the editor or source tree. The game includes scene rendering, camera, controls, collision, audio and its selected gameplay logic. A small first playable game and an independent new-user walkthrough are release gates. Exact device coverage and content scope must be recorded from actual tests.

**Current decision: not ready for this public beta.** Two confirmed P0 gaps are the standalone runtime and game packaging. `Runtime/Sandbox/main.cpp` accepts `--project` for mounting/settings but pushes `SandboxLayer` and ends frames without loading the project startup scene or submitting world rendering. `Engine/Plugins/include/Luma/Plugins/PluginPackaging.h` explicitly marks packaging blocked and tests assert that state. Existing editor play is separate (`SceneRunner` clones and ticks the authoring scene). Packaging cannot be declared done until a real standalone game runs away from this checkout. No credible calendar estimate or completion percentage exists until the runtime vertical slice is measured.

Existing `docs/ReleaseAudit/BETA_COMPLETION_ROADMAP.md`, `RELEASE_BLOCKERS.md`, and `STABLE_RELEASE_GAP_REPORT.md` describe an earlier revision and defer standalone packaging. They are historical and must not override this beta promise. README milestone status is also stale. Reconcile the release docs during milestone B8.

## Baseline and open evidence (2026-12-04)

| Area | State | Evidence / next proof |
|---|---|---|
| Project creation | Partial | `Project::Create` creates project directories, descriptor and startup-scene path; ProjectBrowser offers Empty, First Person, Third Person and Top Down. Verify every template produces a usable scene and assets from a clean install. |
| Editor authoring | Partial | Editor, scene, content browser, imports, material/animation tools and scene serialization exist. Current clean-install, recovery and end-to-end workflows are unverified. |
| Play in editor | Partial | `SceneRunner::Begin` clones the scene and runs registered systems, with pause/stop. Prove camera, input, physics, game logic, UI and scene restoration for beta sample. |
| Standalone game | Missing | `Runtime/Sandbox/main.cpp` mounts a project but has no startup scene load, scene runner or scene rendering path. |
| Game package/cook | Missing | `GamePackagePlan` deliberately blocked; `Tests/Plugins/PackagingTests.cpp` verifies blocked state. |
| Gameplay authoring | Partial | XGraph compiler, runtime, scene integration and engine bindings exist. Prove a supported complete game loop and behavior in both PIE and standalone. |
| Input / physics / navigation | Partial | Input modules and CRXSH scene integration exist; navigation grid, obstacles and path following have implementation. Current whole-game and standalone coverage not established. See `.agent/STATUS-INPUT-SYSTEM.md`, `.agent/STATUS-CRXSH.md`, `.agent/STATUS-NAVIGATION.md` as historical checkpoints and verify source. |
| Materials and rendering | Partial | Vulkan deferred viewport and graph material compilation exist. `Engine/Rendering/Shader/src/ShaderCompiler.cpp` contains stub compiler paths; determine whether production uses these paths or the separate ShaderCompiler module before making claims. Validate shader dependencies and deployment. |
| Animation / character | Partial | Skeletal animation, LABG and character tools exist. Nested state machines inside state pose graphs are explicitly rejected in `Engine/Scene/src/AnimationBlueprintCompiler.cpp`. Prove a gameplay character in PIE and standalone. |
| Terrain, water, particles, GI | Partial | Implementations and checkpoints exist; actual coverage and runtime integration need verification. Fluid has GPU compute with approximate surface and no confirmed scene-collider interaction. LumeX GPU shader availability alone does not prove GPU execution. Lumenite checkpoint records uncompleted hardware GI work; verify current source before advertising. See `.agent/STATUS.md`, `.agent/STATUS-FLUID.md`, `.agent/STATUS-LUMEX.md`, `.agent/STATUS-LUMENITE.md`. |
| Testing / distribution | Partial | Many Catch2 targets exist. No current clean-machine release candidate, end-to-end package test, hardware matrix, full-suite result, or independent beta walkthrough established in this audit. |
| Working tree / storage | Partial | Broad unrelated in-progress changes exist. Main Debug build was incomplete; D: had under 0.5 GB free when checked. Preserve work and confirm free space and binary timestamps before builds. |

## B0 — Establish trustworthy baseline [P0, Partial]

- [ ] Inventory source revision, branch, working-tree changes, toolchain, GPU/driver, available disk, build configurations, enabled plugins, and known failing tests. Keep user changes intact.
- [ ] Run a cleanly scoped Debug and Development build of editor, standalone runtime, shaders and tests. Record commands, logs and binary timestamps; resolve failures caused by the candidate.
- [ ] Run current full test suite and classify every failure by reproducible cause and ownership. Add CI gates for build, tests, shader compile and package smoke.
- [ ] Audit old status documents against source. Record unresolved questions instead of treating historical notes as current results.
- Acceptance: reproducible baseline report, no unexplained P0/P1 build/test failure, usable artifacts and traceable logs.

## B1 — Project creation and authoring [P0, Partial; depends B0]

- [ ] Exercise create/open/reopen/recent-project flow for each offered template, names with spaces/Unicode, duplicate paths, read-only folders, and missing assets. Verify startup scene exists and selected template supplies its advertised controller, camera, assets and input.
- [ ] Verify create/add/remove/duplicate/parent entities and components, transform/gizmos, save/reopen scenes, undo/redo, prefabs, asset references and missing component preservation.
- [ ] Verify FBX/glTF/texture/audio import from external files; dependency discovery, scale/orientation, materials, skeletons, reimport, error handling and portability.
- [ ] Verify material graph compilation, instance overrides, textures, preview, scene rendering, save/reload and error diagnostics. Identify which shader compiler implementation is reachable and fix or clearly disable incomplete paths.
- [ ] Validate character, animation clip, skeleton, LABG, camera, input, UI canvas and audio creation with actual sample assets.
- Acceptance: independent tester creates a playable scene entirely in UI, closes and reopens project, and sees identical authored state without manual file edits.

## B2 — Gameplay and editor play [P0, Partial; depends B1]

- [ ] Choose and document a supported gameplay authoring path for beta, including XGraph node availability and/or native scripting lifecycle. Inventory unavailable nodes and surface clear diagnostics in editor.
- [ ] Implement and test begin/update/end, events, input actions, entity references, spawn/despawn, state changes and error reporting on the selected path. Test graph serialization and invalid graphs.
- [ ] Prove game camera, controls, character movement, rigid bodies, colliders, triggers, raycasts, animation, UI and sound together in play. Confirm input capture and play/pause/resume/stop behavior.
- [ ] Verify editor state restoration, resource cleanup, repeat-play stability, scene changes and fixed timestep handling, including failure and plugin shutdown.
- Acceptance: documented sample has a controllable character, interaction, objective and restart/exit, survives 50 play/stop cycles and reload, and automated integration coverage catches regressions.

## B3 — Standalone runtime [P0, Missing; depends B0–B2]

- [ ] Design a runtime-owned application entry point shared with the editor where appropriate, without editor dependencies. Parse project/package manifest and startup scene; mount project, engine and plugin assets/config relative to executable.
- [ ] Register component types and runtime scene systems, load scene and assets, initialize gameplay, input, camera, animation, physics, audio and UI, then render using the runtime scene and handle frame/update/shutdown lifecycles.
- [ ] Honor application title, graphics/window settings, input mappings, startup scene and plugin configuration. Provide actionable errors and exit codes for missing/corrupt files, unsupported Vulkan device and initialization failures.
- [ ] Validate editor/runtime parity and behavior with multiple scenes, pause, focus changes, resize, shutdown, script errors, missing assets and plugin failures.
- Acceptance: the sample game launches from a standalone runtime using only its staged project files, renders its scene, accepts input, plays through and exits, with no editor process.

## B4 — Build, cook and package [P0, Missing; depends B3]

- [ ] Define deterministic package manifest, destination layout and supported Windows runtime dependencies. Validate selected startup scene and all referenced assets, transitively including meshes, materials/textures, animations, XGraph, UI, audio and plugin content/config.
- [ ] Implement asset cooking or a documented safe uncooked staging format; compile/stage required shaders, runtime binaries, DLLs, third-party redistributables and runtime plugins. Exclude editor and development-only modules; preserve license notices.
- [ ] Add editor package action, configuration and destination selection, progress/cancellation, useful build logs, actionable errors and safe handling of existing output. Make the packaging plan truthful and update its blocked-state tests.
- [ ] Add automated end-to-end test that creates a project, packages it twice, checks manifest/dependencies, launches it in a clean location without source-tree paths, and validates sample gameplay. Test failure and recovery for missing assets and plugins.
- [ ] Test package on a second supported machine/user profile without installed editor, SDK or development environment. Confirm shader discovery, runtime DLLs, Vulkan availability and paths with spaces.
- Acceptance: Package produces a self-contained runnable game folder and independent tester completes sample gameplay on a second machine; clean-folder automated smoke passes.

## B5 — Core subsystems and game parity [P0/P1, Partial; depends B2–B4]

- [ ] **Physics P0:** validate static/dynamic/kinematic bodies, box/sphere/capsule, character controller, collision filters, raycasts, triggers, moving bodies, synchronization, serialization and deterministic error paths in editor and standalone. Verify complex mesh/terrain collisions or document unsupported forms.
- [ ] **Input P0:** verify keyboard/mouse and the supported gamepad path, focus/pointer capture, rebinding, action maps, config persistence, packaged runtime and disconnect handling. Mark unsupported devices explicitly.
- [ ] **Animation P0:** verify skeletal import, retargeting where advertised, animation graph state changes, blend nodes, root motion and play/packaged parity. Resolve unsupported nested state machines or expose a clear limitation.
- [ ] **Audio/UI P0:** verify playback, mixing, spatial behavior if advertised, UI interaction, fonts, resolution scaling, settings and packaged assets. Diagnose missing device gracefully.
- [ ] **Navigation P1:** verify geometry collection, obstacle/link routing, follower execution and dynamic-world behavior in actual play and standalone; document grid limits and unsupported mesh terrain.
- [ ] **Save/settings P1:** provide a documented persistent save location, safe write/recovery, configuration versioning and working display/audio/input settings for the sample game.
- Acceptance: each beta-advertised feature works through authoring, save/load, PIE and packaged runtime, with focused regression and integration evidence.

## B6 — Advanced engine features [P2 unless explicitly included in beta]

- [ ] **Fluid/water:** remove stray oversized kernels and ring artifacts, reconstruct a smooth depth/thickness surface with proper material, depth and lighting. Add GPU collisions with scene containers and moving objects, robust filling/draining and mass/volume controls; validate spill, settling and object interaction. Details in `.agent/STATUS-FLUID.md`. Current water cannot be advertised as complete physical container filling.
- [ ] **LumeX:** establish actual CPU/GPU executor behavior, simulation, graph and parameter binding, collisions, event spawning, render modes, serialization, editor preview and packaging. Shader files alone do not prove GPU dispatch. Reconcile `.agent/STATUS-LUMEX.md` and current code.
  - 2026-12-04: component System Asset override fixed (Partial). Picker/drag-drop references are virtual `/Game/...` paths; the scene system, scripting API and Inspector previously only opened raw file paths and silently played the template preset. Now resolved through `LumeXAssetLoader` (host-installed resolver); changed assets respawn the instance, re-saved `.lumex` files hot-reload in the editor; `.lumex` drops onto the Inspector slot or viewport (assign to effect actor / place new actor). Verified: `LumaTests "[lumex]"` 506 assertions/23 cases pass (new override + hot-reload case); editor drag-drop onto Campfire replaced the preset with an authored asset. Remaining: standalone runtime must install the resolver once B3 loads scenes; packaging of `.lumex` unverified.
  - 2026-12-04: playback speed + evolving turbulence (Partial). Runtime now substeps each instance at the asset's fixed timestep (bounded by Max Substeps x speed-up) instead of one long step at high speeds; new per-asset `playbackRate` (Simulation Speed) multiplies the component's Playback Speed, which now applies live (inspector edits / gameplay) rather than only at spawn; editor preview Sim Speed uses the same path. New emitter `curlNoiseSpeed` (Curl Speed, bindable) scrolls the curl-noise field over system age so turbulence re-forms instead of bending every particle the same way. Curve editor no longer runs away when dragging a key near the top (value range frozen for the drag). Verified: `LumaTests "[lumex]"` 526 assertions/25 cases pass; editor checks (component speed 0 freezes / 4x speeds up live; tornado effect with Curl Speed visibly changes shape). Volumetric grid fix (same day): volumetric particles are now split into up to 4 spatially separate volumes per frame (`Engine/Rendering/Vulkan/src/Vulkan/LumeX/VolumeClusters.*`: cell-linked groups, overlapping bounds merged, smallest-merge to fit the budget); each volume gets its own fitted 64^3 grid, raymarch UBO/descriptor set and temporal history slot (matched to the previous frame by centre), and volumes composite back to front. Verified: `[lumex]` 535 assertions/28 cases and `[rendering]` 8737 assertions/43 cases pass (new `VolumeClusterTests`); editor check with two campfires + tornado shows all three crisp. Not verified: a run with Vulkan validation layers enabled. Remaining limit: more than 4 separate volumetric effects merge into shared volumes.
  - 2026-12-04: particle sprite materials (Partial). Per-emitter sprite Texture / Normal Map (engine asset picker), Blend Mode (Alpha / Additive, premultiplied pipeline), Lighting (Unlit / Lit: normal-mapped wrapped diffuse + back-lit translucency + sky ambient, Self-Lit), Soft Fade (scene depth), Erosion, Frame Blend, Rotation Range, Random Start Frame (per-particle flipbook phase), Heat Haze (refraction pass over the lit scene after volumetrics). Built-in library `/Engine/Textures/Particles` (T_Smoke_8x8 + normal, T_Fire_8x8 ragged tongues at 256 px/frame, T_Spark, T_Debris + normal) from `Scripts/Content/generate_particle_textures.py`. Actor scale now scales a LumeX effect (shape, velocities, forces, sprite sizes, curl-noise scale; timing unchanged), live on transform edits. Verified: `[lumex]` 674 assertions/32 cases and `[rendering]` 8737/43 pass (new material round-trip, rotation range, flipbook phase, actor scale cases); editor run with `--vulkan-validation` showed no VUID/validation errors in the log; visual checks of lit smoke, additive fire at scale 1 and 6. Not verified: heat haze close-up screenshot; per-emitter soft fade / volumetric noise frequency do not follow actor scale; packaging of the texture library.
- [ ] **Lumenite:** capability negotiation and graceful fallback; verify real ray/probe dispatch, history, reflections and scene sampling on supported hardware, and document the actual active backend. Reconcile `.agent/STATUS-LUMENITE.md`.
  - 2026-12-05: hardware DDGI backend verified **active** on an RTX GPU with real mesh geometry (imported Cornell Box, 7 instances): `hardware RT active`, no per-frame fallback, Vulkan validation clean (capture `build/luminite-t1-cornell.png`). Prior "no traceable geometry" fallback was correct (stock FireDemo scene is VFX-only). Non-RT fallback + backend resolution covered by `Tests/Lumenite/LumeniteTests.cpp`. In progress: real-time path-traced GI/reflections/ReSTIR on top of the DDGI cache (plan `docs/superpowers/plans/2026-12-04-luminite-realtime-pathtracing.md`), incl. NRD+RTXDI vendor (done) and a `Lumenite -> Luminite` rename (final task). Added `Tools/LumaImport` (headless importer).
- [ ] **Terrain:** asset lifecycle, multi-tile editing, rendering, materials, LOD seams, collision and runtime streaming. Verify current implementation before acting on old `.agent/STATUS.md`.
- [ ] **Waterscape:** water body rendering/material, waves, scene integration, underwater behavior, runtime/packaged support and fluid interaction where offered.
- [ ] **Navigation, AI, networking, localization, advanced audio, scripting and plugins:** inventory current code against advertised interfaces; complete and validate each chosen beta feature or state precise limitations in release notes. Do not infer readiness from module existence.
- Acceptance: each feature listed as supported has a working end-to-end example, measured limits and regression tests. Incomplete capabilities remain visible in this roadmap and are not represented as finished.

## B7 — Reliability, performance, compatibility and security [P1; depends B1–B4]

- [ ] Exercise crash/kill/restart and autosave/recovery, malformed inputs, invalid assets/graphs, disk-full and write-permission failures, plugin load errors and missing DLLs without losing user data.
- [ ] Stress editor startup/shutdown, project/scene switching, import/reimport, play/stop, package/repackage and long sessions; track leaks, GPU validation, handles and frame stalls.
- [ ] Define and measure startup, scene load, editor idle CPU/memory, gameplay frame time, package time and size on named hardware. Profile bottlenecks before optimization.
- [ ] Test supported Windows/GPU/driver matrix, Vulkan capabilities and clear unsupported-device messages; include non-ray-tracing fallback.
- [ ] Validate asset/project/scene migrations and backwards compatibility on real fixtures; define backup/recovery policy. Review native plugin trust boundary, third-party licenses and distribution obligations.
- Acceptance: no reproducible release-blocking crash, data loss or packaging failure; documented performance and device matrix with issue ownership.

## B8 — Public beta distribution and documentation [P0/P1; depends B1–B7]

- [ ] Create reproducible editor distribution with binaries, content, shader tools or precompiled shaders as needed, templates, runtime, dependencies and notices. Verify install, upgrade, uninstall and separate output folders.
- [ ] Publish minimum/recommended hardware, Vulkan/driver requirements, installation and troubleshooting, project creation, importing, scene editing, gameplay, input/physics, play and packaging tutorials.
- [ ] Deliver one documented, redistributable sample game and its packaged build, release notes, known limitations, issue reporting and a feedback process.
- [ ] Replace obsolete release-audit claims, align README and architecture docs with actual product behavior, and clearly identify experimental systems.
- Acceptance: a person unfamiliar with the repository installs on a clean machine and completes create → author → play → package → run with documentation alone.

## B9 — Candidate sign-off [P0]

- [ ] Freeze the exact beta scope and candidate revision; build signed/release artifacts if distribution policy requires them.
- [ ] Run full CI, manual gameplay/package walkthrough, clean-machine install, compatibility matrix, stress and regression suite against the same candidate. Archive results and logs.
- [ ] Triage all open issues with severity, owner and workaround; no unresolved P0 or unaccepted P1. Record explicit acceptance by the responsible release owner.
- [ ] Publish an honest list of supported and experimental features, known limitations, and support channels. Do not label beta-ready before every P0 gate has evidence.

## Change log

- 2026-12-04 — Initial source audit. Confirmed runtime does not load/render game scenes and package planning is blocked. Project creation, editor play and broad subsystem foundations exist; end-to-end coverage remains unverified. Roadmap replaces earlier beta assumptions that deferred game packaging. No full build, full suite or clean-machine test was performed for this audit.
- 2026-12-04 — LumeX: fixed System Asset override (virtual-path resolution, respawn/hot-reload, Content Browser drag-drop). Development build + `[lumex]` tests + manual editor check.
- 2026-12-04 — LumeX: substepped playback speed (asset Simulation Speed + live component speed), evolving curl noise (Curl Speed), curve-editor drag fix. Development build + `[lumex]` tests + manual editor check.
- 2026-12-04 — LumeX/Vulkan: per-volume volumetric rendering (up to 4 clustered volumes, each with its own grid + temporal history). Development build + `[lumex]`/`[rendering]` tests + manual editor check.
- 2026-12-04 — LumeX/Vulkan: particle sprite materials (textures, normal maps, lit/additive/soft/erosion/frame blend, random start frame, heat haze), built-in particle texture library, actor-scaled effects. Development build + `[lumex]`/`[rendering]` tests + validation-layer editor run + manual visual check.

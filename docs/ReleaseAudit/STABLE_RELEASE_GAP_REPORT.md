# Luma Engine 1.0 Stable — Gap Report

> **⚠️ SUPERSEDED / HISTORICAL — reconciled 2026-12-06.** Frozen snapshot of revision `bee080c4` (`feature/lighting-foundation`, audited 2026-11-30). It predates XGraph gameplay scripting, the standalone-runtime scene-load path, and the `Engine/Packaging` cook/stage pipeline; claims such as "XGraph absent", "no gameplay scripting", and packaging "deferred/blocked" are no longer true on `main`. **Current source of truth:** [`PUBLIC_BETA_ROADMAP.md`](PUBLIC_BETA_ROADMAP.md) for beta status and [`Task-Dos/GOAL.md`](../../Task-Dos/GOAL.md) for per-subsystem progress. Kept for historical reference only — do not plan against it.

Requirements to reach a stable 1.0 **after** beta. Revision `bee080c4`. Assumes the beta (per `BETA_COMPLETION_ROADMAP.md`) has shipped.

## 1. Stability & regression coverage
- Expand automated coverage to the gaps GOAL.md itself lists: Asset Registry stress, renderer resource lifetime, input, physics (once added), project/build systems.
- Add **interactive/integration tests** (editor smoke beyond the existing `MaterialEditorSmoke`): startup, PIE cycle, import, save/load — automated in CI.
- Long-duration soak (editor left running; repeated play) with the memory tracker asserting no growth.
- **Done when:** CI runs unit + integration + soak; no open P0/P1; regression suite guards each shipped subsystem.

## 2. Mature, documented public APIs
- Freeze and document public headers per module (`include/Luma/<Module>`); define API stability guarantees and deprecation policy.
- Reconcile `GOAL.md` and `docs/Architecture/` with actual modules (currently only `Foundation.md`).
- **Done when:** each shipped subsystem has an API reference page matching behavior.

## 3. Gameplay & scripting (if deferred from beta)
- A real gameplay-control path: native `ScriptComponent` lifecycle at minimum; decide Lua (vendored) and/or XGraph (absent) for stable.
- Unified engine API contract shared across C++/scripting with consistent object lifetime/ownership.
- **Done when:** a gameplay sample game runs on the supported path with input + animation (+ physics if shipped).

## 4. Physics
- Integrate a backend behind an abstraction (PhysX is vendored; or Jolt per GOAL 3.4). Rigid/static/dynamic bodies, colliders, character controller, raycasts, triggers, debug draw, scene sync.
- **Done when:** a dynamic body falls onto static geometry in PIE with debug visualization; covered by tests.

## 5. Game packaging / distribution (if in product scope)
- Cook/package a project to a standalone Shipping build (assets + runtime + shaders), no editor dependency; build progress/logs in-editor.
- **Done when:** "Package" produces a runnable game folder that launches standalone.

## 6. Broader platform & GPU verification
- Document and test supported GPU/driver matrix (currently validated on dev hardware only; Vulkan layer warnings observed in test env).
- Clean-machine install test matrix; unsupported-environment diagnostics.
- **Done when:** supported-config matrix is published and tested.

## 7. Performance validation
- Define targets (frame time, editor idle CPU/RAM, startup, scene load, import, graph compile) and measure against reproducible scenes.
- Profiler UI (GOAL 8.3) shipped; GPU memory reporting.
- **Done when:** targets defined and met with measurements, not estimates.

## 8. Compatibility & migration guarantees
- Asset/scene/material/project version upgraders (serialization has reflection + some migration: `.lmat` v3→v4, scene component migration — extend and formalize).
- Redirectors for renamed assets in non-open scenes (GOAL 5.6 open item).
- **Done when:** old projects open in new versions via documented migration.

## 9. Robustness / security
- File-path validation and safe project-file handling; plugin/script trust boundaries documented (DLL plugins execute native code — define trust model); malformed-asset fuzzing; third-party vuln + license review (assimp, PhysX, Lua, miniaudio, glm, entt, shaderc, GLFW, stb, tinyexr, miniz, Catch2, LumaRig).
- **Done when:** a security/license review is complete and documented.

## 10. Complete release documentation
- Full user + developer docs, troubleshooting, release notes, third-party notices, feedback channel.
- **Done when:** documentation set is complete and current.

## Deferred frameworks (not required for first stable unless scoped in)
Networking/multiplayer, navigation/AI, save-game, localization, VFX/particles, advanced terrain (World Partition streaming + splat shader), advanced audio (3D/spatial/buses). Classify per product scope; none are assumed mandatory for 1.0 stable.

## Summary
Beta→stable is primarily **hardening, verification breadth, documentation, and two big additive subsystems (physics, packaging)** — plus resolving the gameplay-scripting scope if it was deferred. The rendering/material/animation/editor core is already deep; stable work is about guarantees and coverage, not rebuilding.

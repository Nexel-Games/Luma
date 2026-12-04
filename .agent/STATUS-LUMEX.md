# LumeX — Implementation Status

## Completed / Active Milestones
- **Phase 00 — Engine Audit & Migration:** Audited engine modules (`Core`, `Math`, `Serialization`, `Scene`, `RHI`, `RenderVulkan`, `ShaderCompiler`, `CRXSH`, `XGraph`), migrated `xg.luma_vfx_runtime_particle_control.*` to LumeX runtime bindings.
- **Phase 01 — Shared Particle Core (`Engine/LumaParticleCore`):** Implemented `ParticleLayout`, `ParticleStorage` (generational `ParticleID`, free-list, compact alive list), `ParticleRandom`, `SpatialHashGrid`, and `BoundedEventQueue`.
- **Phase 02 — LumeX Asset Architecture:** Implemented `LumeXSystemAsset`, `LumeXEmitterAsset`, `LumeXModuleAsset`, `LumeXFunctionAsset`, `LumeXParameterCollectionAsset`, `LumeXEffectTypeAsset`, `LumeXSimulationCacheAsset`, `LumeXVectorFieldAsset`, serialization, and 11 built-in templates (`FX_Fire`, `FX_Explosion`, `FX_Smoke`, `FX_Sparks`, `FX_Rain`, `FX_Snow`, `FX_MagicOrb`, `FX_SwordTrail`, `FX_Debris`, `FX_Lightning`, `FX_Fireflies`).
- **Phase 03 & 07 — CPU Simulation Runtime & Lifecycle (`LumeXService`):** Fractional spawning, bursts, 12 emitter shapes, forces/curl/vortex/drag, plane collision, parameter overrides, event queues, and instance pooling.
- **Phase 04, 05, 10 — GPU & Rendering Shaders (`shaders/lumex/`):** Compiled SPIR-V shaders `ParticleCommon.glsl`, `ParticleSpawn.comp`, `ParticleUpdate.comp`, `ParticleCollision.comp`, `ParticleCompact.comp`, `ParticleBitonicSort.comp`, `ParticleSprite.vert/.frag`, `ParticleRibbon.vert/.frag`, `ParticleMesh.vert/.frag`.
- **Phase 06 — Actors & Components:** Registered `LumeX`, `LumeXEmitter`, `LumeXForce`, `LumeXKillVolume`, `LumeXCollision`, `LumeXTrail`, `LumeXBeam`, `LumeXWeather` components, actor templates, and `LumeXSceneSystem` in `LumaEditor`.
- **Phase 12 — Graph Compiler (`LumeXGraphCompiler`):** Stage validation, attribute read/write layout analysis, execution ordering, and GLSL snippet generation.
- **Phase 16 — XGraph Integration (`LumeXNodes.cpp`):** Bound all 16 `xg.luma_vfx_runtime_particle_control.*` nodes to `LumeXService`.
- **Phase 17 — Project Settings (`LumeXProjectSettings`):** Runtime budgets, scalability tiers, and serialization.
- **Unified Engine API (`Luma::API`):** Added `LumeXApi`, `LumeniteApi`, and `WaterscapeApi` with full `ApiRegistry` registration (`LumeX`, `Lumenite`, `Waterscape` namespaces) in `EngineBindings.cpp` for C++, scripts, and XGraph.
- **Verification:** `LumaTests.exe "[particlecore],[lumex],[lumenite],[waterscape]"` passed **348 assertions in 15 test cases** (`0` failures).

## LumeX Editor (Phase 13) — active

- **Phase 01 audit:** `.agent/LUMEX-EDITOR-AUDIT.md` records the real foundation: asset type,
  open handler, asset-window tabs, DockSpace, Slate controls, and the stub
  `EditorScreen::OpenLumeXEditor`. Audit found the runtime is CPU-authoritative and that
  user parameters are inert and no lifetime curves exist.
- **Editor module:** `Editor/LumeXEditor` hosts a per-asset `LumeXEditor` document in a
  native `AssetWindowManager` tab. See the audit for the integration decision.
- **Verification:** build + `[lumex]` tests run after the editor implementation lands.

## Phase 15 — Event system (CPU) — landed 2026-12-04 (lead)

Niagara-style **event generators + event handlers (sub-emitters)** on the CPU runtime,
the compositional core of explosions/smoke/fire. All additive; every pre-existing asset
is byte-for-byte unchanged (generation flags default off, handler list empty).

- Data model (`LumeXAssets.h`): `LumeXEventHandlerBinding` (eventType, sourceEmitterId,
  spawnCountMin/Max, inheritVelocity, inheritPositionJitter, maxEventsPerFrame, enabled);
  emitter flags `generateDeathEvents/CollisionEvents/SpawnEvents` + `eventHandlers`.
- Runtime (`LumeXService`): emitters push death/collision/spawn events into a per-tick
  `SystemInstance::frameEvents`; a second pass (`ProcessEventHandlers`) spawns secondary
  particles at each matched event's location (optional inherited velocity + position
  jitter), throttled by maxEventsPerFrame. `SpawnParticle` gained pos/vel overrides;
  warmup + TriggerBurst updated. Same-tick generate→consume (no multi-frame latency,
  no infinite cascade: event-driven spawns never re-emit).
- Template `FX_ExplosionComposite`: Core (fiery burst, death events) → Smoke + Sparks
  (event-spawned) + Flash (Light renderer one-shot). 4 emitters.
- Serialization additive (`eventHandlers` array + 3 bool flags), backward-compatible.
- Tests: `[lumex][runtime][events]` (40 deaths → 80 smoke, counts verified) and
  `[lumex][assets][events]` (template shape + handler round-trip + no-event back-compat).
  Full `[lumex]` suite green: **400 assertions / 15 cases**, built clean under /W4 /WX.

### Next Niagara-caliber increments (priority order)
1. Flipbook/sub-UV sampling into the render snapshot (fire/smoke frames) — fields exist, unused.
2. Real curl-noise / vector-field sampling (replace sin/cos stub; `LumeXVectorFieldAsset` unused).
3. Light renderer wiring verification end-to-end (explosion flash) in the Vulkan path.
4. Collision-event splashes + spawn-event driven lights; editor surfacing of event handlers.
5. GPU simulation path (compute shaders already compiled) for high counts.

## Flipbook / sub-UV sampling — landed 2026-12-04 (lead)

Fixed and completed flipbook animation (next after events; prior shader code looped
`fps` times over lifetime off `normalizedAge` — not a real sub-UV animation).

- `FlipbookSubImageIndex(age, life, cols, rows, fps)` (inline, `LumeXService.h`): continuous
  frame index in [0, cols*rows). fps>0 = real-fps loop (fmod); fps<=0 = play the sheet
  once across the particle's life (last frame holds, no wrap). Single frame -> 0.
- `RenderParticleSprite.subImageIndex` computed in `CollectRenderSprites` (so scene + editor
  preview + any consumer get it); plumbed through `RHI::LumeXSpriteParticle.subImageIndex`
  and the editor sprite fill into GPU `sizeRotSeed.w`.
- `ParticleSprite.vert` now tiles from that index (floor -> col/row) instead of the old
  age*fps*N formula; glslc recompiles the spv at build.
- Tests `[lumex][runtime][flipbook]` (index math: life mode, fps-loop wrap, single frame;
  + snapshot carries the index). Full `[lumex]` green: **416 assertions / 17 cases**, clean
  /W4 /WX build of LumaTests + LumaEditor.
- Follow-up: optional sub-image bilinear blend (bSubImageBlend) between adjacent frames.

Phase-15 "next increments" list above: item 1 (flipbook) done; remaining 2-5 unchanged.

## Curl-noise turbulence — landed 2026-12-04 (lead)

Replaced the axis-aligned sin/cos pseudo-noise (not divergence-free) with real
divergence-free curl noise — the turbulence primitive that makes smoke/fire swirl
and fold without collapsing to sinks.

- New reusable header `Engine/Math/include/Luma/Math/Noise.h` (header-only, matches the
  INTERFACE Math module): `PerlinNoise3` (improved Perlin, zero on lattice), `CurlNoise3`
  (curl of a 3-component Perlin vector potential via central differences; incompressible),
  `CurlNoiseFbm3(p, octaves)` (sum of divergence-free octaves stays divergence-free).
- `LumeXEmitterAsset.curlNoiseOctaves` (default 1, additive serialize). StepEmitter now adds
  `CurlNoiseFbm3(pos*freq, octaves) * amplitude` to acceleration (only when amplitude>0).
- GPU consistency: `ParticleCommon.glsl` `LumeXCurlNoise` rewritten to a matching
  gradient-noise curl (new `LumeXGrad3`/`LumeXGradNoise`), so `ParticleUpdate.comp` uses the
  same incompressible field when the GPU path runs. Shaders recompile via glslc at build.
- Tests `[math][noise]` / `[math][noise][curl]`: determinism, lattice-zero, boundedness,
  non-trivial magnitude, and approximate incompressibility (mean|div| < 0.25*mean|curl| over
  a grid); fbm 1-octave == base. Math suite 101 assertions/17 cases; full `[lumex]` 416/17;
  clean /W4 /WX build.
- Reusable by Fluid / Terrain / vector-field baking later.
- Note: 7 pre-existing full-suite failures (Material/MaterialSceneBridge/XGraph) are the other
  agent's in-flight work, unrelated to and untouched by these LumeX/Math changes.

Phase-15 "next increments": items 1 (flipbook) + 2 (curl-noise) done. Remaining: vector-field
asset sampling, light-renderer end-to-end, GPU sim, editor surfacing of events/curves.

## Vector fields — landed 2026-12-04 (lead)

Made the dead `LumeXVectorFieldAsset` a real, sampleable Niagara-style flow field.

- Asset (`LumeXAssets`): `IsValid`, trilinear `Sample(localPos)` (origin-centered, edge-clamped),
  `Serialize`/`Deserialize` (x-fastest vector array), and `GenerateCurlNoise(dim, halfExtents,
  frequency, octaves, seed)` which bakes a divergence-free turbulence volume via Math::Noise.
- Emitter refs a field by path with `vectorFieldIntensity` + `vectorFieldTightness`
  (0 = pure force/accel, 1 = velocity driven to exactly field*intensity; faithful to Niagara's
  intensity/tightness). Additive serialize.
- Runtime does NO file I/O: `SpawnDesc::resolvedVectorFields` (path -> baked field) is supplied
  by the host; `CreateInstance` resolves each emitter to a stable pointer into
  `SystemInstance::vectorFields`. `StepEmitter` samples in the emitter's sim space and applies
  force + velocity-match.
- Tests `[lumex][assets][vectorfield]` (trilinear corners/midpoint/clamp, empty-field inert,
  round-trip, curl bake 8^3=512 non-trivial) and `[lumex][runtime][vectorfield]` (tightness 1
  snaps velocity to 3.0; tightness 0 ramps 0.3 as force; unresolved path = no effect).
  Full `[lumex]` 437 assertions / 19 cases; clean /W4 /WX build.
- FOLLOW-UP (host side, not done): the editor/scene must resolve `vectorFieldPath` -> load/bake a
  `LumeXVectorFieldAsset` -> populate `SpawnDesc::resolvedVectorFields`, so fields show in the
  preview/runtime. A `.lvf`/vector-field asset type + importer is the natural next step.

Phase-15 "next increments": flipbook + curl-noise + vector fields (runtime) done. Remaining:
host-side vector-field resolution, light-renderer end-to-end, GPU sim, editor surfacing.

## Vector-field host wiring — landed 2026-12-04 (lead)

Closed the gap from the previous increment: vector fields are now resolved and live.

- Reusable resolver in `LumeXAssets`: `ResolveLumeXVectorField(path)` and
  `ResolveLumeXVectorFields(systemAsset, out)`. Resolution rules (shared by all hosts):
    * `"curl"` / `"curl:<freq>:<octaves>:<dim>:<halfExtent>"` -> bake curl-noise (deterministic
      seed from the spec string) via `GenerateCurlNoise`;
    * an existing JSON file on disk (e.g. a `.lvf`) -> load + `Deserialize`;
    * anything else -> invalid/inert. Dedups by path, skips intensity==0.
- Wired into every live host spawn path: `LumeXSceneSystem::OnPlayBegin` + `StepAuthoring`
  (scene play & editor viewport authoring), `LumeXEditor::ResetPreview` (LumeX editor preview),
  and `LumeXApi::EnsureRuntimeHandle`. Each calls `ResolveLumeXVectorFields` to populate
  `SpawnDesc::resolvedVectorFields` before `CreateInstance`. Runtime still does no file I/O.
- Tests `[lumex][...][wiring]`: procedural spec validity/determinism/dedup/skip, and a true
  end-to-end `.lvf` file written to temp -> resolved -> drives particle velocity to 4.0.
  Full `[lumex]` 451 assertions / 21 cases; clean /W4 /WX build (LumaTests + LumeXEditor).
- FOLLOW-UPS: (a) XGraph spawn nodes only use `MakeTemplate` (no field refs) so they were left
  untouched — add the same one-liner if a template ever references a field; (b) no editor UI yet
  to set `vectorFieldPath`/intensity/tightness (set via asset JSON/API for now) -> belongs with
  "editor surfacing of events/curves/fields"; (c) a first-class `.lvf` asset type + importer +
  content-browser thumbnail.

Phase-15 "next increments": flipbook + curl-noise + vector fields + host wiring done.
Remaining: light-renderer end-to-end, GPU sim, editor surfacing (events/curves/fields).


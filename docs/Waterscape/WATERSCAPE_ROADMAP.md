# Waterscape — Advanced Water System Roadmap

Owner: Brickstar Games / engine maintainers. Created 2026-12-06 from the product direction given by the project lead. Agents must keep the status columns evidence-based (see `docs/ReleaseAudit/PUBLIC_BETA_ROADMAP.md` rules) and record verification in `.agent/STATUS-FLUID.md`.

## Product decision (2026-12-06)

| Name | What it is | Code | Default |
|---|---|---|---|
| **Water System** (legacy) | Lightweight water: Gerstner water bodies (ocean/lake/river/pond/custom), splines, buoyancy, underwater, XGraph API. Low processing cost. | `Engine/Waterscape` module (C++ namespace `Luma::Waterscape`), Place Actors / Add Component category **Water System** | Always on |
| **Waterscape** (advanced) | Integrated water simulation, world-building, environmental interaction and hydrodynamics framework. | `Engine/Fluid` module (`Luma::Fluid`), compiled-in plugin `Plugins/Waterscape/Waterscape.lplugin`, category **Waterscape** | Plugin, **disabled by default**; enable in Edit > Plugins |

Source folders/namespaces keep their old names for now (other work is in flight in both modules). Renaming `Engine/Waterscape` → `Engine/WaterSystem` and `Engine/Fluid` → `Engine/Waterscape` is tracked as W0.3; serialized component ids (`WaterBody`, `FluidOcean`, ...) and XGraph API ids (`Waterscape.FindWaterBody`, ...) must stay stable or be migrated.

The water surface mesh represents the underlying simulation; it is not the system that creates the illusion of water. There is no dedicated Waterscape editor: everything is reached through the level viewport, Inspector, Place Actors and a contextual viewport toolbar.

## Five foundations

1. **Water Body Framework** — creation, configuration and connectivity of water bodies.
2. **Hydrodynamics Framework** — fluid simulation, pressure, currents, displacement, physical interaction.
3. **Terrain Integration Framework** — riverbeds, shorelines, terrain deformation, erosion.
4. **Aquatic Ecosystem Framework** — procedural vegetation, rocks, sediment, environmental placement.
5. **Water Rendering Framework** — physically based surface and underwater rendering driven by simulation data.

## Simulation architecture (target)

Hybrid, multi-resolution. Never one full-resolution 3-D solver for an open world.

```
Waterscape World Manager (bodies, connectivity, environmental state)
 ├─ Spectral (FFT)        oceans, swells
 ├─ Shallow water (SWE)   rivers, lakes, floods, coastal flow
 └─ 3-D fluid (PBF/FLIP)  rapids, splashes, waterfalls (inside Fluid Simulation Bounds)
Unified Fluid Coupling Layer: mass, momentum, boundaries, state exchange
 → Terrain · Physics (CRXSH) · Rendering · LumeX VFX · Ecosystem · XGraph
```

Techniques: FFT spectral waves; shallow-water equations; FLIP/APIC and SPH/PBF for local volumetric liquid; SDF collision boundaries; adaptive grids; two-way rigid–fluid coupling; GPU compute. Also required: async GPU execution, simulation streaming, sleeping regions, fixed timestep + adaptive substeps, simulation LOD, memory budgets, multiplayer replication strategy. Solver transitions conserve volume and momentum as accurately as practical.

## Status legend

**Done** = implemented and verified in the editor (capture/test recorded). **Partial** = exists, path incomplete or unverified. **Missing** = not started.

## Phases

### W0 — Plugin split and naming [Partial]
- [x] W0.1 Waterscape compiled-in plugin, off by default; components, actor templates, scene system and inspector drawers register only when enabled (`Engine/Fluid/src/Plugin/WaterscapePlugin.cpp`, `Fluid::RegisterWaterscapePlugin`). Disabled projects keep Waterscape component data (unresolved, owner `Waterscape`) and the load warning points to Edit > Plugins.
- [x] W0.2 User-facing names: legacy categories → "Water System"; advanced → "Waterscape" (Ocean, Fluid Simulation Domain, Water Source, Water Drain; components "Waterscape …").
- [ ] W0.3 Source rename (`Engine/WaterSystem`, `Engine/Waterscape`) with id migration, once concurrent work in both modules has landed.
- [ ] W0.4 Renderer: create Waterscape GPU pipelines lazily (today fluid/ocean pipelines initialise even when the plugin is off; they stay idle).
- [ ] W0.5 Runtime host (standalone game) registers the plugin when the packaged project enables it (depends on beta B3).

### W1 — Water Body Framework [Partial]
- **2026-12-06 Hybrid river/lake landed:** `FluidShallowWaterComponent.shape` River (open spline: parabolic channel under the spline, auto inflow `riverFlow` at the first point, drain at the last) / Lake (closed spline shoreline at the actor's height, basin ramping over `shoreWidth`) / Rectangle. Bed = landscape under the body (`followTerrain`, decoded heights cached by revision) carved by the shape; outside the shape = walls. (Particle drawing superseded — see the running-water decision below.) Inspector: spline point rows, Add Point / Remove Last / Reverse Flow; selected body draws its spline + river banks in the viewport. Bed rebuilt only when its inputs change.
- **2026-12-06 Running water (user handed design authority: "I want running water — in a container, able to run, with drainage"):** the particle look was rejected; the shallow-water surface is drawn as a mesh built on the GPU straight from the simulation state (`ShallowWater.vert`, no vertex buffer; dry cells next to water slide to the wet/dry contact line so the shoreline is smooth, dry quads collapse) with the ocean's optics (`ShallowWater.frag`: refraction of the scene colour/depth copy, Beer-Lambert absorption, Fresnel sky reflection, GGX sun, flow-map ripples carried by the current, white water from the simulation + contact foam, soft edge film). `WaterSurfaceCommon.glsl` shares noise/bubble/sky helpers with `Ocean.frag`. `ShallowWaterParticles.comp` removed. Containers: static colliders resting on raised floors hold water (two raster passes).
- **2026-12-06 Water Source / Drain follow their transform:** an oriented box from the actor (position = centre, rotation = box axes and the flow direction, scale × `size` = extents; at least one cell). Emitter `initialVelocity` is local (rotates with the actor), also for particle-domain inlets. The CPU computes the covered cell count (`ShallowWaterSourceCells`) so the inflow volume is exact at any angle. Test `[shallow]` "sources move, scale and rotate with their transform".
- **2026-12-06 Viewport spline handles:** the selected river / lake's control points are hit-tested in the viewport before the gizmo (`PanelContext::viewportHandles`, generic): drag across the ground plane, Ctrl+drag up/down, gizmo translate snap applies, one undo step per drag.
- **2026-12-06 Spline-placed water bodies + landscape shaping (user workflow):** new engine module `Engine/Spline` (`SplineComponent`: points relative to the actor, `closed`; Catmull-Rom `SplineTessellate`; Inspector drawer with Place Points / Remove Last Point; points dragged in the viewport). Place Actors > Waterscape > **River** / **Lake** create an empty spline actor (no predefined points). Inspector: **Create New River / Lake Body** -> click points in the viewport (landscape raycast, else the ground plane; first click moves the actor there; Enter / Esc finish, Backspace removes the last point; one undo step per click) -> **Generate Water Body** (**Remove Water Body** undoes it). `FluidShallowWaterComponent.generated` gates the simulation; `splinePoints` is legacy (migrated onto a SplineComponent on load, kept generated, landscape shaping off). With **Shape Landscape** (`affectLandscape`, default on for new bodies) the spline is attached to the landscape: `ShapeLandscapeForWaterBody` cuts the river channel / lake basin under the spline (raise the spline -> terrain rises, lower it -> digs in) and blends back over `bankFalloff`; the editor (`EditorScreen::UpdateWaterBodyLandscapes`) restores the heights it replaced (kept in `landscapePatch`) and re-shapes when the spline or settings change (after a drag ends), and gives them back when the body is removed or deleted. Fixed: landscape heights were read as flat (TerrainData::Adopt rejects empty layer lists), so beds did not actually follow sculpted terrain.
- **2026-12-06 River behaviour refinements (user feedback):** a river starts dry and runs from its source to its end (inflow primed with the channel's volume over ~40 s) instead of collapsing from a pre-filled shape; it restarts only when the river itself changes (shape, position, settings, its own landscape edit, **Regenerate Water**) - other objects moving only reshape the bed under the running water. A river / lake cut into the landscape meets the real terrain outside its channel (no invisible walls; the banks are simulated out to the bank falloff, region edges open), so water spills and runs on the ground instead of piling against walls (CPU diagnostic: 3-6 m water mounds at walls gone). Mesh: dry cells below the neighbouring water lie on their own ground (no sheet hanging in the air ahead of a front); walls end the sheet at the last wet cells; thin sheets carry no white water / contact foam. Spline points: click one to select it and move it with the transform gizmo (`PanelContext::subTargetPosition`), Esc / clicking elsewhere returns to the actor.
- **2026-12-06 Second-order GPU solver:** `ShallowWaterStep.comp` now runs SSP-RK2 (two dispatches per substep: U1 into the other buffer, then the average back in place) with MUSCL reconstruction (minmod; first order at shorelines) and the second-order hydrostatic reconstruction with the centred bed source (Audusse et al. 2004); Courant 0.3. The CPU `ShallowWaterSolver` mirrors it as the test reference. Dam-break depth L1 error vs Ritter: 0.131 -> 0.058 (new test). Sill test changed to a weir that forces critical flow (a low bump in subcritical flow no longer gains a numerical backwater).
- **2026-12-06 Unreal-informed refinements** (studied UE 5.8 WaterAdvanced `AShallowWaterRiver` settings - Match Spline Height / Remove Outside Spline / Smoothing Width & Cutoff - architecture only, no code copied): GPU spline guide buffer (`ShallowWaterView::guide`: target surface + outside flag per cell, binding 4) - wet water relaxes to the spline's level (`matchSplineRate`, default 0.5/s) and water spilled outside the shape drains (`removeOutsideRate`, 0.5/s); rendered surface smoothed with a binomial 3x3 over wet neighbours within 0.25 m (falls stay sharp).
- **2026-12-06 Connected bodies + overflow control:** a river ending in a generated lake feeds it (the lake gains the river's flow at the mouth as an inflow; the river's cells inside the lake are GPU sinks, guide flag 2, so the two surfaces do not overlap); river cells below an ocean's sea level are sinks too. Overflow: priming boost capped at the channel's capacity (width x depth/2 x 1.5 m/s), the river end drains the full channel width, shaped banks stand max(0.3 m, 0.35 x depth) above the water. Bank foam: contact foam no longer scales with full speed, shear foam only for strong eddies. Test: "A river that ends in a lake feeds it".
- Remaining: per-point width/depth/flow; insert points mid-spline in the viewport; overlapping bodies shaping the same landscape area (each restores its own originals; order not managed); sculpting inside a shaped area is overwritten on the next re-shape (needs landscape edit layers); more body types (pond, pool, waterfall, wetland, canal); terrain snapping/auto downhill routing tools; scalloped bank edge where the terrain dips below the river surface (virtual walls).
Body types, one shared simulation framework (custom bodies, reservoirs, streams, springs, dynamic flood regions share it):

| Type | Behaviour | Status |
|---|---|---|
| Ocean | Waves, tides, currents, coastal interaction, camera-relative detail, no spline | Partial (FluidOcean: FFT waves, wind, foam, buoyancy, interaction) |
| River | Spline: flow, variable width/depth/elevation, rapids, tributaries | Missing (Waterscape); legacy only |
| Lake | Closed spline: depth, levels, inflow/outflow, internal currents | Missing |
| Pond | Small enclosed, local simulation, aquatic vegetation | Missing |
| Pool | Artificial bounds, displacement, drains, overflow, circulation | Missing |
| Waterfall | Gravity-driven between elevations, splash zone, foam, mist | Partial (particle domain + source/drain can make one; no body type) |
| Wetland | Shallow flooded terrain, vegetation, slow water, saturated ground | Missing |
| Canal | Engineered flow, gates, locks, artificial bounds | Missing |

Spline authoring for every body except the ocean. Per control point (interpolated): width, depth, elevation, flow velocity, flow direction, bank height, bank slope, bed roughness, turbulence, sediment, temperature, foam, erosion strength. Tools: terrain snapping, smoothing, resampling, flow reversal, width/depth painting, elevation adjustment, endpoint snapping, automatic downhill routing.

### W2 — Hydrodynamics core [Partial]
- Shallow-water GPU solver for rivers/lakes/floods (mass-conserving), with obstacle rasterisation from colliders: **Partial 2026-12-06** — `FluidShallowWaterComponent` ("Waterscape Shallow Water", actor "Shallow Water (River / Lake / Flood)"): HLL + hydrostatic reconstruction (well-balanced, wet/dry), Manning friction, wall/open edges, inflows (Water Source `flowRate` m³/s) and drains, static Box/Sphere/Capsule colliders raise the bed (rocks, banks, dams), floating bodies drag the water, advected foam (convergence, rapids, eddies). Runs on the GPU (`shaders/waterscape/ShallowWaterStep.comp`, `VulkanShallowWater`); CPU reference `ShallowWaterSolver` for tests; read-back feeds buoyancy/`SampleWater`. Region is still an axis-aligned rectangle drawn as a heightfield mesh (interim).
- **Decision 2026-12-06 (user): rivers, lakes and other non-ocean bodies are spline-driven, and their water is drawn as fluid, not a mesh plane — Hybrid**: the spline defines shape, banks and bed; the shallow-water solver is the cheap bulk flow inside it; GPU particles ride the flow and render through the screen-space particle-fluid surface, with extra particles for splashes, rapids and falls (PBF where 3-D flow matters). The heightfield draw is retired once this lands (W1). **Superseded 2026-12-06:** the user rejected the particle look and handed over the design; running water is the shallow-water mesh with ocean optics (see W1).
- 3-D local fluid (PBF) inside Fluid Simulation Bounds: Partial (GPU PBF domain, collider collision, sources/drains; see STATUS-FLUID items 1–3, 20).
- Physics targets: gravity, hydrostatic pressure, mass and momentum conservation, viscosity, surface tension, turbulence, vorticity, buoyancy (Done for ocean), hydrodynamic drag (Partial: buoyancy drag), displacement, diffusion, capillary action, wave propagation/reflection/diffraction/refraction/breaking, hydraulic jumps, backwater, optional cavitation.
- Obstacle interaction: a rock with water interaction enabled joins the solver's collision representation → upstream pressure build-up, divided flow, side acceleration, downstream wake, recirculation, turbulence, foam. Must also work for moving rigid bodies, vehicles, boats, characters, bridges, dams, destructible geometry.
- Water interaction (surface response): **Partial 2026-12-06** — Waterscape Water Interaction component + automatic for buoyant bodies: ring ripples, waterline foam, Kelvin wake, entry impact rings + foam burst on the ocean (visual, normal-only; no displacement/particles yet).

### W3 — Connectivity and Merge tool [Missing]
Hydraulic connections, not material fades: connected bodies keep identities while exchanging water, momentum and properties (a river entering a lake transfers water, makes local currents, dissipates momentum, carries sediment, can raise the lake level). Inspector "Merge Water Bodies": source, target, connection type, transition distance, flow transfer, blend terrain, preserve source bodies. Tools: Merge, Unmerge, Auto Connect, Split, Join Splines, Flow Transition, Elevation Transition, Water Level Equalization, Confluence, Bifurcation, Overflow Connection, Underground Connection.

### W4 — Simulation tools (viewport-placeable) [Partial]
Water Source (Partial: FluidEmitter), Water Sink / Drain (Partial: FluidDrain), Flow Emitter, Flow Attractor, Vortex Generator, Turbulence Volume, Wave Generator, Pressure Volume, Water Pump, Water Gate, Dam, Spillway, Water Barrier, Porous Barrier, Water Exclusion Volume, Rain Source, Evaporation Volume, Infiltration Volume, Water Interaction Volume, Fluid Simulation Bounds (key: concentrate detail at waterfalls/rapids/dams), Simulation Exclusion Bounds.

### W5 — Terrain integration [Missing]
Riverbed carving, lake basins, shoreline generator, bank sculpting, depth-profile editor, terrain falloff, islands, channel excavation, bed smoothing, terrain conform, sediment deposition, hydraulic and bank erosion, saturation/wetness, floodplains, automatic terrain material painting (sand/mud/gravel). Non-destructive while authoring with a bake option; use Subdivision Bounds for local terrain detail around beds, shores and waterfalls.

### W6 — Water Regions [Missing]
Auto-generated masks from body geometry + simulation: deep, submerged, shallow, shoreline, wet bank, riparian, splash, sediment, high-current, stagnant, tidal, flood, erosion, underwater vegetation. Update on water level, terrain or connectivity change.

### W7 — Aquatic ecosystem [Missing]
Per-body spawn lists (e.g. river rocks on shoreline 0.8/m², reeds in shallows 2.5/m², lilies on low-current surface 0.3/m², underwater grass 4/m²). Rules: density, scale variation, rotation, clustering, min spacing, seed, water depth, slope, current, sediment, moisture, temperature, shoreline distance. Static meshes, foliage, prefabs, particle effects, audio emitters, gameplay objects. Interaction modes: Decorative, Static Obstacle, Dynamic Obstacle, Flexible Vegetation, Floating Object, Anchored Object, Porous Object. Regenerate, freeze, bake, paint, erase, manual override.

### W8 — Ocean and coast [Partial]
Infinite ocean (Done: horizon grid), spectral waves (Done), wind-driven waves (Done), swells (Partial: swell parameters), tides, coastal currents, rip currents, shoaling, surf, run-up, backwash, storm surge, sea foam (Done: whitecaps + contact/interaction foam), sea spray, bathymetry, ocean current volumes. Coastline from terrain elevation, islands, exclusion volumes, shoreline modifiers (no spline).

### W9 — Dynamic water events [Missing]
Flooding, dam release/destruction, waterfall simulation, freezing/melting, rain accumulation, reservoir filling, draining, overflow, changing tides, flash floods, drought, snowmelt, displacement from falling objects. Later: Brutal ADF destruction modifies barriers and triggers real flow.

### W10 — Rendering and optics [Partial]
Fresnel (Done), refraction (Done), wavelength absorption (Done), volumetric scattering (Partial: in-scatter/SSS), dynamic caustics, underwater fog, light shafts, surface foam (Done), subsurface bubbles, mist, spray, wet-surface shading, waterline rendering, sediment turbidity, surface microstructure (Done), underwater distortion, dynamic reflections (Partial: sky/env + SSR on particle water), water shadows. Foam/spray/bubbles/mist go through LumeX, not a separate particle framework. Water materials: `/Engine/Materials/Water/M_Ocean_*`, `M_Lake` (Done 2026-12-06).

### W11 — Gameplay components and XGraph [Partial]
Water Body, Water Spline, Water Surface, Water Volume, Buoyancy (Done), Water Interaction (Partial), Water Resistance, Water Displacement, Water Source (Partial), Water Sink (Partial), Water Flow, Swimming, Watercraft, Water Propulsion, Water Sensor, Water Wetness, Water Audio, Water Ecosystem, Water Connection, Water Erosion. XGraph: depth/velocity/pressure queries, set water level, submerged volume, connectivity, open/close gates, water enter/exit events.

### W12 — Viewport toolbar and debug [Missing]
Contextual toolbar on water-body selection: Select, Spline, Merge, Split, Terrain, Paint, Spawn, Flow, Bounds, Debug. Overlays: depth, flow vectors, velocity, pressure, turbulence, vorticity, erosion, sediment, spawn regions, collision boundaries, simulation resolution, hydraulic connections, simulation cost.

## Suggested order

W0 → W2 (shallow-water core + obstacles) → W1 (body types + splines on top of it) → W3 → W4 → W10/W8 in parallel → W5 → W6 → W7 → W9 → W11/W12 grow with each phase. Every phase lands with: editor capture(s) with Vulkan validation clean, focused tests, and an entry here + in `.agent/STATUS-FLUID.md`.

## References

Epic's Water plugin documentation is a reference for spline authoring, terrain carving, body transitions, buoyancy, underwater rendering and scalability (study architecture only; never copy code): Water System, Water Body Actors, Water Buoyancy Component, Water Debugging and Scalability (dev.epicgames.com). Local UE 5.8 source: `D:/output/UnrealEngine-5.8`.

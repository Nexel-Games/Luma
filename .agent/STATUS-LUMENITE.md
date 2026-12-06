# Lumenite hardware GI status

Active work: real-time path-traced GI/reflections/ReSTIR on top of the DDGI cache
(see `docs/superpowers/plans/2026-12-04-luminite-realtime-pathtracing.md`). Rename
Lumenite -> Luminite is the final task of that plan.

## Verified (2026-12-05, RTX GPU)
- Hardware ray tracing is detected and enabled; the `VulkanLumeniteHardware` backend
  initializes fully (ray pipeline, SBT, DDGI extraction) and reports **active** when a
  scene has mesh geometry and `hardwareAccelerationMode = HardwareRayTracing`.
- Confirmed with an imported Cornell Box scene (7 mesh instances): log reports
  `hardware RT active`, no per-frame fallback, Vulkan validation clean. Capture:
  `build/luminite-t1-cornell.png`.
- Earlier "fell back: no traceable scene geometry" was correct behavior: the stock
  TestProject (FireDemo) is VFX-only (0 mesh instances), so the TLAS was empty.
- Backend resolution + non-RT fallback covered by `Tests/Lumenite/LumeniteTests.cpp`.

## Tooling added
- `Tools/LumaImport`: headless source->.lasset importer (used to import the Cornell OBJ).
- NVIDIA NRD + RTXDI vendored (`ThirdParty/NRD`, `ThirdParty/RTXDI`) behind
  `LUMA_ENABLE_RT_SDKS`; link test green.

## Next
- T2: GBuffer denoiser inputs (viewZ, packed normal-roughness, motion) for NRD.
- T3+: per-pixel final-gather GI + NRD denoise; RT reflections; ReSTIR direct.
- The current Cornell look is baseline DDGI + a point light; crisp color-bleed GI
  arrives with the per-pixel final-gather pass (T3).

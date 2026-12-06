---
title: Material Documentation Coverage
description: Auditable checklist for required material documentation topics.
slug: /materials/coverage
category: Materials
sidebar_position: 36
audience:
  - Documentation Engineers
  - Engine Programmers
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Documentation Coverage

## Current increment

The latest audit found 35 Markdown files, 7,803 total lines and 6,513
nonblank lines under `Documentation/MaterialSystem`. This raw nonblank-line
count is not a claim that the assignment's substantive-line target is met;
17,000 substantive lines remain outstanding.

This table tracks the attachment's requirements. “Started” means evidence and
some documentation exist; it does not mean the requested exhaustive article is
complete.

| Requirement | Status | Evidence / next action |
| --- | --- | --- |
| Overview and lifecycle | Started | `01_Introduction/MaterialSystemOverview.md`; add verified renderer scheduling, screenshots |
| Core architecture | Started | `02_Architecture/MaterialSystemArchitecture.md`; complete shader/resource ownership trace |
| Material Editor guide | Started | `03_MaterialEditor/MaterialEditorGuide.md`; graph and legacy input controls source-traced; interactive capture, full shortcut and UI-test evidence remain |
| Creating materials tutorials | Started | `04_MaterialCreation/CreatingMaterials.md`; graph/legacy paths and the texture token map are source-described; editor interaction remains unverified, and the generic instance callback uses the legacy model |
| All material settings | Started | `05_MaterialProperties/MaterialPropertiesReference.md`; nine graph fields described; compatibility and legacy differences documented |
| Graph architecture | Started | `06_MaterialGraphs/MaterialGraphArchitecture.md`; mutation/storage fixture scope is documented; malformed-asset and serialization cases remain |
| Complete pin types/matrix | Started | `07_Pins/MaterialPinReference.md`; complete 8x8 editor predicate is source-derived; dynamic node pins and node-specific compiler conversions remain |
| Complete node encyclopedia | Started | `08_Nodes/MaterialNodeReference.md`; added exact signatures and numeric edge cases for all 45 Math nodes, coordinate/frame values, scene-buffer decoding and the distinction between eight shader UV slots and the single mesh UV attribute; per-node evidence and examples for the full 102-node catalogue remain |
| Material Output reference | Started | `09_MaterialOutput/MaterialOutputReference.md`; 25 inputs, setting eligibility and per-pass consumption documented; Modulate opacity/refraction caveat is source-derived, combination fixture remains |
| Material domains | Started | `10_MaterialDomains/MaterialDomains.md`; Surface/PostProcess paths documented; interactive tests pending |
| Blend modes | Started | `11_BlendModes/MaterialBlendModes.md`; shader blend equations and pass state source-described; visual comparisons pending |
| Shading models | Started | `12_ShadingModels/MaterialShadingModels.md`; five models and shader branches described; renders pending |
| Texture import and sampling | Started | `13_Textures/MaterialTextures.md`; import setting schema, PSD/max-size behavior, filename-based sRGB selection, runtime mip generation and node sampler boundaries are source-traced; interactive setting behavior and broader resource combinations remain |
| PBR | Started | `14_PBR/PhysicallyBasedRendering.md`; actual GGX path described; controlled renders and equation validation remain |
| Parameters | Started | `15_Parameters/MaterialParameters.md`; name/kind identity, slider metadata, preshader behavior, four graph-instance override round trips and collection revision updates without recompilation are documented; complete UI persistence and runtime matrix remains |
| Material instances | Started | `16_Instances/MaterialInstances.md`; legacy and graph runtime resolution plus leaf-first graph override precedence traced; `[bridge]` tests passed, visual capture pending |
| Functions and reuse | Started | `16_Functions/MaterialFunctions.md`; signature sorting, pin mapping, preview defaults, coercion, diagnostics and depth guard documented; editor save/reopen remains unverified |
| Advanced techniques | Started | `17_Advanced/AdvancedMaterialTechniques.md`; source-grounded constraints described; runnable examples pending |
| Python API | Started | `19_Python/PythonMaterialGeneration.md`; settings, lifecycle and recipes documented; restart/reopen interactive test pending |
| Shader compilation | Started | `20_Compilation/MaterialShaderCompilation.md`; source trace documented; `[compiler]` selection passed, runtime rendering remains unverified |
| Rendering integration | Started | `21_Rendering/MaterialRenderingIntegration.md`; per-instance translucency sorting, one refraction snapshot, sequential post-process copies and fixture scope are now explicit; full runtime/editor verification remains pending |
| Performance optimization | Started | `18_Optimization/MaterialOptimization.md`; compiler work, CPU preshader values, static-switch permutations, shader-cache boundaries and renderer costs are source-described; no benchmark values collected |
| Error catalog | Started | `Appendices/MaterialErrorCatalog.md`; translator, selected shaderc/Vulkan pipeline and import diagnostics are indexed; full editor/runtime inventory remains |
| 25 verified tutorials | Not met | `22_Tutorials/MaterialTutorials.md` now has 25 source-grounded recipes; all 25 still need editor build/save/reopen/render evidence. A prior attempt reached a scene and Content Browser, but the current Debug `LumaEngine` launch displayed a blank window with no editor controls; none is verified. |
| Visual manifest/capture guide | Started | `Visuals/ImageManifest.md`; three SVG diagrams created, settings screenshot pending, more captures needed |
| Research ledger | Started | `MaterialResearchLedger.md`; update after each new source trace |
| Source index | Started | `MaterialSourceIndex.md`; renderer/editor/expression index needs additions |
| Automated coverage utility | Not started | Prefer a manual matrix until extraction inputs stabilize |
| 17,000 substantive lines | Not met | Current documentation must be measured and expanded; do not pad |

## Node coverage table

Registry and output counts below are source-inventoried. Per-node coverage
remains incomplete; the static editor type predicate is documented, but its
full cross-product is not independently test-covered.

| Metric | Current value | Evidence |
| --- | --- | --- |
| Registered material nodes discovered | 102 unique identifiers | `ExpressionRegistryTests.cpp` inventory; source comparison |
| Nodes documented | 102 inventory entries; detailed coverage partial | `MaterialNodeReference.md` |
| Nodes with compiler implementation confirmed | 101 ordinary dispatch entries; MaterialOutput is special | Translator dispatch comparison; `[compiler]` selection passed |
| Material Output input pins documented | 25 | `MaterialOutputReference.md`; registry descriptor |
| Pin types documented | Eight static value types and complete directional editor matrix | `MaterialPinReference.md`; node-specific casts and dynamic pin schemas remain |
| Compatibility matrix cells verified | Partial | `MaterialCompatibilityMatrix.md`; only setting/output rules covered |

## Practical test ledger

Results explicitly labeled “in this documentation pass” were rerun here;
other results are historical implementation-session evidence.

| Test group | Result available | Limitation |
| --- | --- | --- |
| Python material settings | Passed in this documentation increment, 53 assertions in one `[codeeditor][scripting][python][materials]` case | Tests API/schema/command payloads, not interactive asset creation or full editor restart/reopen |
| Graph material v4 persistence | Passed in this documentation increment, 125 assertions across 7 `[material][v4]` cases | Does not prove every node compiles or every serialized asset kind reopens in the editor |
| Texture import and runtime color-space path | Passed in this documentation increment, 308 assertions across 35 `[texture],[import][factory],[bridge]` cases | Checks token inference, PSD/max-size conversion and color/data texture upload; does not prove the import panel's colorSpace/generateMips/filter/address options affect the runtime path |
| Material compiler and expression coverage | Passed in this documentation pass, 2,505 assertions across 31 cases | Only combinations included in the existing test fixtures |
| Material graph model and pin compatibility | Passed in this documentation increment, 54 assertions across 8 `[materialeditors][graphmodel]` cases | Representative directional compatibility and graph-model rules; not the complete type cross-product |
| Graph data model | Passed in this documentation increment, 937 assertions across 16 `[graph]` cases | Covers storage invariants and conversions; not editor compatibility or serialized malformed-graph recovery |
| Registered-node shader source coverage | Passed in this documentation pass, 1,775 assertions in one `[compiler][coverage]` case | Every ordinary node must compile somewhere; this is not exhaustive compatibility across all domains/settings or numeric correctness across the 45 Math nodes |
| Function and collection compilation | Passed in this documentation pass, 59 assertions across 9 cases | Compiler unit tests; not editor UI/save/reopen coverage |
| Material scene bridge | Passed in this documentation pass, 144 assertions across 20 cases (`[bridge]`) | Includes graph instance parameter updates and static-switch sharing; not an interactive visual run |
| Expression schemas and scene-buffer render path | Passed in this documentation pass, 1,495 assertions across 15 cases (`[compiler][expr],[graph][registry],[vulkan][render][postprocess]`) | SceneTexture default ID 0 is attempted in multiple domain variants but only must compile somewhere; ID 8 is render-tested. Other IDs, per-domain rejection assertions and Size/InvSize lack dedicated fixtures |
| Vulkan material rendering | Passed in this documentation increment: 193 assertions across 17 `[vulkan][render]` cases; focused translucency/post-process selection passed 105 assertions across 8 cases | Representative renderer fixtures only; does not satisfy the 25 editor tutorial save/reopen requirement |
| Editor build | Current Debug `LumaEngine` target built successfully in 40 Ninja steps | Launch showed only a blank window and title bar; no editor controls became available |
| Editor interaction attempt | Blocked; material verification pending | Current launch showed no accessible editor controls; no material was opened or saved/reopened/rendered. The window was closed without changing project assets |
| Current documentation links/count | 35 Markdown files; 7,803 lines; 6,513 nonblank lines; 122 relative links checked; 3 SVGs parse and are named in the manifest | The only missing relative target is the documented, pending `Visuals/Screenshots/MAT-PROPERTIES-001.webp` capture |

## Publication gate

Do not publish the collection as complete until every “Not started” or
“Started” item has concrete evidence, test status, and an owner-approved
limitation. The 17,000 substantive-line and 25 verified tutorial targets are
not met. Reconcile all source-sensitive statements against a clean commit.

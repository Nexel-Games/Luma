---
title: Material System Research Ledger
description: Evidence, unresolved questions and follow-up work for material documentation.
slug: /materials/research-ledger
category: Materials
sidebar_position: 34
audience:
  - Engine Programmers
  - Documentation Engineers
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material System Research Ledger

## Investigation provenance

* Branch: `dev`
* HEAD at investigation start: `3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a`
* Worktree: not clean. Material graph, renderer, editor, import and related
  files contain uncommitted modifications. Documentation is based on the
  checked-out source and must be re-reviewed against a clean commit before
  publication.
* Documentation status: first implementation increment. The full requested
  node/property/error inventory and 17,000 substantive-line target are not
  complete.

## Additional findings in the documentation expansion

### MAT-R-009 — Registered node catalogue has 102 unique identifiers

**Subsystem:** Expression registry and compiler  
**Finding:** Registry test inventory contains 102 unique identifiers. Compiler
dispatch has 101 ordinary expression entries; `MaterialOutput` is processed
through `Translator::Finish`.  
**Status:** Source comparison; `[compiler]` selection passed (2,505 assertions,
31 cases), and the focused `[compiler][coverage]` case passed in this
documentation increment (1,775 assertions).  
**Documentation:** Node Reference and Documentation Coverage.  
**Limitation:** The coverage test asserts that ordinary nodes compile in at
least one representative configuration; per-node pin/property/compiler
details and exhaustive domain compatibility remain incomplete.

### MAT-R-010 — Material Output has 25 ordered input pins

**Subsystem:** Graph output translation  
**Finding:** The fixed output descriptor has 25 inputs indexed 0–24.
Translator eligibility depends on domain, blend mode and shading model.
PostProcess uses EmissiveColor only.  
**Status:** Source confirmed; no new execution test.  
**Documentation:** Material Output Reference and Compatibility Matrix.  
**Limitation:** Acceptance by translation does not prove a rendered effect.

### MAT-R-011 — Vulkan implements surface and fullscreen post-process paths

**Subsystem:** Renderer integration  
**Finding:** Opaque/Masked use deferred surface passes; translucent-family
materials use forward passes; PostProcess materials use a fullscreen path,
location filtering and ascending stable priority ordering.  
**Status:** Source confirmed.  
**Documentation:** Domains, Blend Modes and Rendering Integration.  
**Limitation:** Visual behavior and scheduling edge cases were not exercised.

### MAT-R-012 — Material Editor workflow has distinct Apply and Save stages

**Subsystem:** Graph editor  
**Finding:** Apply updates the in-memory material library state; Save applies
then serializes. Graph translation diagnostics and GPU compilation status are
separate.  
**Status:** Source confirmed from graph editor and bridge code.  
**Documentation:** Material Editor Guide.  
**Limitation:** Full interaction/shortcut list and dirty-close UI tests remain.

### MAT-R-013 — Current lighting shader does not consume anisotropy/tangent fields

**Subsystem:** GBuffer and lighting  
**Finding:** Anisotropy and Tangent fields are present in graph output data,
but the inspected lighting shaders do not read them.  
**Status:** Source inspection.  
**Documentation:** Material Output, Shading Models, PBR and Compatibility
Matrix.  
**Limitation:** Findings apply to the inspected renderer files only.

### MAT-R-014 — Texture-set creation remains a legacy fixed-input workflow

**Subsystem:** Content Browser material creation  
**Finding:** The texture-folder generator constructs a legacy `Material` from
role-matched textures; it is not the graph-material creator.  
**Status:** Source confirmed from editor creation path and helper.  
**Documentation:** Creating Materials.  
**Limitation:** The recognized role aliases and current branch behavior are
now documented in Creating Materials; other filename patterns and the wider
texture import configuration remain incomplete.

### MAT-R-015 — Documentation remains incomplete despite broad topic coverage

**Subsystem:** Documentation completeness  
**Finding:** New articles cover editor, creation, settings, domains, blend
modes, shading models, textures, PBR, parameters, functions, advanced
techniques, optimization, Python, compilation, rendering and tutorials. The
node encyclopedia, tutorial verification, visual capture set, error catalogue
and 17,000-line requirement remain outstanding.  
**Status:** In progress.  
**Documentation:** README and Coverage Matrix.  
**Limitation:** Do not advertise this collection as complete.

### MAT-R-016 — Material functions compile inline with scoped bindings

**Subsystem:** Material function graph compilation  
**Finding:** `RegisterFunctions` overrides utility placeholder handlers.
MaterialFunctionCall loads the function through MaterialLibrary and compiles
its selected Function Output in a new scope. Inputs are bound by sorted
signature order. The translator rejects recursion and nesting deeper than 16.
**Source files:** `Engine/Material/Compiler/src/Expressions/Functions.cpp`,
`Engine/Material/Compiler/src/ExpressionCompilers.cpp`,
`Engine/Material/Compiler/src/Translator.cpp`.  
**Implementation status:** Source confirmed; the existing `[compiler][function]`
test selection passed during this documentation pass (59 assertions, 9 cases).  
**Documentation:** Node Reference, Functions, Troubleshooting, Error Catalog.  
**Limitation:** End-to-end function editor authoring/save/reopen and dependent
asset invalidation were not run in this documentation increment.

### MAT-R-017 — Parameter collections feed preshader values

**Subsystem:** Collection parameters and uniform data  
**Finding:** CollectionParameter resolves scalar/vector values through
MaterialLibrary and registers collection keys in the preshader. Updating a
collection value re-evaluates the parameter block without changing the
generated GLSL fingerprint.  
**Source files:** `Engine/Material/Compiler/src/Expressions/Collections.cpp`,
`Engine/Material/Compiler/src/Translator.cpp`,
`Engine/Material/Compiler/src/Preshader.cpp`,
`Engine/Material/include/Luma/Material/MaterialLibrary.h`.  
**Implementation status:** Verified by the focused `[compiler][function]`
test run (59 assertions across 9 cases); no editor/runtime rendering test.  
**Documentation:** Parameters, Node Reference, Compatibility Matrix, Error
Catalog.  
**Limitation:** Multi-material runtime update propagation and editor
collection-authoring workflow were not exercised.

### MAT-R-018 — Translator diagnostics are source-indexed

**Subsystem:** Graph compiler diagnostics  
**Finding:** Literal errors and warnings from `Translator.cpp` and the
expression compiler handlers are now indexed with trigger conditions and
recovery guidance. Numeric width mismatch, function binding, custom GLSL,
scene-buffer restrictions, reroutes and unused output pins are included.  
**Source files:** `Engine/Material/Compiler/src/Translator.cpp` and
`Engine/Material/Compiler/src/Expressions/`.  
**Implementation status:** Source search and comparison; not every diagnostic
was independently induced in a test.  
**Documentation:** Error Catalog, Shader Compilation, Troubleshooting.  
**Limitation:** Shaderc, pass assembly, asset loading, editor UI and Vulkan
runtime diagnostics remain outside this catalog.

### MAT-R-019 — Graph instances resolve in editor and scene bridge

**Subsystem:** Instance inheritance and GPU material updates  
**Finding:** `InstanceParameterModel` resolves a graph instance's root material
and looks up each value from leaf toward parent. `MaterialSceneBridge` uses
the same leaf-first precedence for named overrides, `twoSided` and
`opacityMaskClip`, with a maximum 16-step walk. It maps unresolved roots to
the Default Material handle. Static switches are applied before translation;
ordinary parameters, texture bindings and selected GPU state can update
without changing shader source when the fingerprint remains stable.  
**Source files:** `Editor/MaterialEditors/src/InstanceParameters.cpp`,
`Editor/MaterialBridge/src/MaterialSceneBridge.cpp`,
`Editor/MaterialBridge/src/MaterialGpuCompile.cpp`.  
**Implementation status:** Source confirmed; existing bridge tests cover
vector override updates and shared static-switch shader sets. Targeted
`[bridge]` selection passed in this documentation increment (144 assertions
across 20 cases), including `[bridge][instance]` and `[bridge][compile]`
cases.  
**Documentation:** Material Instances, Compatibility Matrix, Source Index.  
**Limitation:** Invalid serialized kind/name combinations and visual
inheritance previews were not independently exercised.

### MAT-R-020 — Coordinate and scene-buffer nodes expose renderer context

**Subsystem:** Material expression registry, compiler, and Vulkan shader context  
**Finding:** Coordinate built-ins read fields prepared in the vertex/pixel or
frame context. `ObjectBounds` is a local-space half extent; `ActorPosition`
currently aliases the object-position field; `ReflectionVectorWS` uses
`P.worldNormal`, while `PixelNormalWS` reads the post-material pixel normal.
SceneTexture IDs 0–8 select color/depth, G-buffer channels, custom data, or
post-process input; the shader helper repeats scalar-valued buffers across
Float4 components. SceneColor and SceneDepth are restricted to translucent
surface families, while the other scene buffers require PostProcess domain.
VertexInterpolator transfers numeric values from vertex computation to pixel
interpolation and rejects non-float values.  
**Source files:** `Engine/Material/Graph/src/Expressions/TextureCoordinates.cpp`,
`Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`,
`Engine/Material/Compiler/src/Expressions/TextureCoordinates.cpp`,
`Engine/Material/Compiler/src/Expressions/Utility.cpp`,
`Engine/Rendering/Vulkan/shaders/material_params.glsl`,
`Engine/Rendering/Vulkan/shaders/material_pixel.glsl`.  
**Implementation status:** Source traced and focused tests passed in this
documentation increment: 1,495 assertions across 15 cases for
`[compiler][expr],[graph][registry],[vulkan][render][postprocess]`.  
**Documentation:** Node Reference, Source Index, Error Catalog.  
**Limitation:** Attachment layouts and context setup are Vulkan-specific;
test coverage does not render every scene-buffer ID or every material mode.

### MAT-R-021 — Legacy fixed-input panel is a separate editor generation

**Subsystem:** Legacy material editor and instance model  
**Finding:** The fixed-input panel provides its own preview, Material/Instance
Details, parent selection, and indexed input controls. Its settings are limited
to Opaque/Masked blend, Default Lit/Unlit shading, Two Sided and Opacity Mask
Clip; instances can override blend, two-sided and clip, but not shading model.
Input rows expose a different workflow from graph nodes, including texture
channel/tint/scale/invert/UV controls and specialized Normal/Height/Bump
settings. Missing texture references remain visible in editor state even if
resolution uses a fallback.  
**Source files:** `Editor/panels/MaterialEditor/src/MaterialEditor.cpp`,
`Editor/panels/MaterialEditor/src/MaterialEditModel.cpp`,
`Engine/Material/src/MaterialTypes.cpp`.  
**Implementation status:** Source inspected. The available `LumaEditor.exe`
initially launched to Project Browser, where tab input did not switch pages
through the available UI channel. A later open reached a scene and Content
Browser, but a Rig Builder window and live user input prevented reliable
navigation to the legacy material panel; it was not observed or captured.  
**Documentation:** Material Editor Guide, Source Index.  
**Limitation:** These UI controls describe the checked-out legacy panel, not
the graph material editor, and do not establish persistent dock layout.

### MAT-R-022 — Surface output eligibility is conditional, not a graph rewrite

**Subsystem:** Material Output translation and setting compatibility  
**Finding:** `PinUsed` first restricts PostProcess materials to
`EmissiveColor`. For Surface, it always permits `EmissiveColor`,
`WorldPositionOffset`, `PixelDepthOffset`, and connected CustomUV outputs.
Other output inputs depend on blend mode and shading model: `Opacity` is
enabled for translucent-family blends or Subsurface/TwoSidedFoliage;
`OpacityMask` only for Masked; `Refraction` only for translucent-family blends
with a non-`None` refraction method; `SubsurfaceColor` only for
Subsurface/TwoSidedFoliage; `CustomData0/1` only for ClearCoat; and the general
PBR group is disabled for Unlit. A linked but ineligible pin is retained and
reported with `Pin <name> is ignored for <reason>`.  
**Source files:** `Engine/Material/Compiler/src/Translator.cpp`,
`Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`.  
**Implementation status:** Exact predicate traced from source; the
compatibility table is source-confirmed, not an exhaustive combination test.  
**Documentation:** Material Output, Compatibility Matrix, Error Catalog.  
**Limitation:** Translator eligibility is distinct from pass-template and
lighting consumption; accepted inputs such as Anisotropy/Tangent may not
affect the current Vulkan lighting result.

### MAT-R-023 — Texture import fields do not all reach runtime resources

**Subsystem:** Image import, color-space selection, and Vulkan texture upload  
**Finding:** The texture import pipeline defines `importTextures`,
`colorSpace`, `generateMips`, `maxSize`, `filter`, and `address`.
`importTextures` gates texture requests; `maxSize` drives actual decode,
downscale, and PNG re-encoding. PSD files are also always re-encoded as PNG.
The other fields are copied into import settings metadata, but the inspected
factory does not use them to change output pixels or sampler state. The
material scene bridge currently derives the GPU sRGB flag by calling
`IsTextureSRGB(file, nullptr)`, which uses delimiter-separated filename
tokens; the generic `LumaTextureMetadata::isSRGB` override is not supplied on
this path. Vulkan texture upload creates a complete mip chain regardless of
the import `generateMips` field. Resizing HDR/EXR images clips float channels
to `[0,1]` and emits 8-bit PNG.  
**Source files:** `Engine/AssetImport/src/Pipelines/TexturePipeline.cpp`,
`Engine/AssetImport/src/Factories/TextureFactory.cpp`,
`Engine/AssetImport/src/Translators/ImageTranslator.cpp`,
`Engine/Asset/src/ImageDecode.cpp`,
`Engine/Asset/src/TextureColorSpace.cpp`,
`Editor/MaterialBridge/src/MaterialSceneBridge.cpp`,
`Engine/Rendering/Vulkan/src/Vulkan/Textures/VulkanTextureCache.cpp`.  
**Implementation status:** Source traced; `[texture],[import][factory],[bridge]`
passed in this documentation increment (308 assertions across 35 cases).  
**Documentation:** Material Textures, Error Catalog, Source Index.  
**Limitation:** The import panel was not interactively exercised, and the
documented settings behavior applies to the inspected Luma/Vulkan pipeline,
not other importers or renderer backends.

### MAT-R-024 — Translucency sorts instances and samples one refraction snapshot

**Subsystem:** Vulkan forward rendering  
**Finding:** The renderer includes visible instances with a drawable Forward
section, sorts instances back-to-front by stable descending squared distance
from the camera to the transformed mesh-bounds center, then draws each
instance's sections in mesh order. If any included material uses refraction,
the renderer copies light accumulation to Scene Color once before the pass;
all refracting fragments sample that same image rather than earlier
translucent draws. Forward materials depth-test against opaque depth without
writing it.  
**Source files:** `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`,
`Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`,
`Engine/Rendering/Vulkan/shaders/material_forward.frag`,
`Tests/Rendering/MaterialRenderTests.cpp`.  
**Implementation status:** Source confirmed. The combined
`[vulkan][render][translucency],[vulkan][render][postprocess]` selection passed
in this documentation increment (105 assertions across 8 cases), including
the back-to-front overlap and pixel-offset refraction fixtures. The broader
`[vulkan][render]` selection passed 193 assertions across 17 cases.  
**Documentation:** Rendering Integration, Source Index.  
**Limitation:** Per-instance sorting cannot resolve intersecting geometry,
intra-mesh section order, or refraction through preceding translucent layers.

### MAT-R-025 — Post-process passes chain by priority and volume weight

**Subsystem:** Vulkan post-process materials  
**Finding:** The renderer drops non-positive volume weights, caps accepted
weights at one, and stable-sorts by ascending material priority. Each pass
copies the current target to Post Process Input 0 and writes a fullscreen
result that mixes that input's RGB with EmissiveColor by the clamped weight;
alpha is set to one. The next pass reads the preceding pass's result. The
weight travels through the push-constant field named `opacityMaskClip`, not
through the material Opacity output.  
**Source files:** `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`,
`Engine/Rendering/Vulkan/shaders/material_postprocess.frag`,
`Tests/Rendering/MaterialRenderTests.cpp`.  
**Implementation status:** Source confirmed. The combined
`[vulkan][render][translucency],[vulkan][render][postprocess]` selection passed
in this documentation increment (105 assertions across 8 cases), including
image inversion, priority ordering and zero-weight fixtures. The broader
`[vulkan][render]` selection passed 193 assertions across 17 cases.  
**Documentation:** Domains, Rendering Integration, Source Index.  
**Limitation:** Equal-priority ordering and weight clamping above one are
source-derived but not separately covered by the cited fixtures.

### MAT-R-026 — Graph storage tests do not validate material schemas

**Subsystem:** Material graph data model  
**Finding:** The `[graph]` test fixtures cover output-node ownership, monotonic
runtime IDs, link replacement and additional-link storage, node-removal
cleanup, basic invalid-node/self-link rejection, cycle detection, comments,
and lenient `PropertyValue` conversions. They test the plain graph model;
pin direction, pin indices, type compatibility and compiler validity belong
to higher layers.  
**Source files:** `Engine/Material/Graph/src/Graph.cpp`,
`Engine/Material/Graph/include/Luma/MaterialGraph/Graph.h`,
`Tests/Material/GraphTests.cpp`.  
**Implementation status:** Test source inspected; `[graph]` passed in this
documentation increment (937 assertions across 16 cases).  
**Documentation:** Graph Architecture, Source Index.  
**Limitation:** The fixtures do not cover malformed serialized graphs, ID
collision recovery or persistence round trips.

### MAT-R-027 — Shaderc success and Vulkan pipeline success are separate

**Subsystem:** Material GPU compilation and pipeline preparation  
**Finding:** Shaderc failures are returned with the prefix
`shader compile failed:` and the first diagnostic (or log fallback). Vulkan
pipeline creation logs `Failed to create the pipeline of pass <n> for shader
set <hash>`. If preparation of an updated set fails, the material system logs
that it keeps its previous shaders rather than replacing them. The pipeline
error is rate-limited per shader key.  
**Source files:** `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`,
`Editor/MaterialBridge/src/MaterialSceneBridge.cpp`,
`Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`,
`Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialSystem.cpp`.  
**Implementation status:** Source traced; the `[vulkan][render]` selection
passed in this documentation increment, but those fixtures do not force
pipeline-creation failure.  
**Documentation:** Shader Compilation, Error Catalog, Rendering Integration.  
**Limitation:** The device/target combination that triggers pipeline failure
was not captured, so diagnosis guidance is source-derived.

### MAT-R-028 — SceneTexture eligibility exceeds its editor category

**Subsystem:** Scene-buffer expression compatibility  
**Finding:** The SceneTexture node is registered in the Post Process editor
category, while the compiler also allows Surface Translucent/Additive/Modulate
for IDs 0 (SceneColor) and 1 (SceneDepth). All nine IDs are accepted in the
PostProcess domain. Surface Opaque/Masked and other Surface configurations
reject the expression. The SceneColor node has a separate rule: Surface
translucent-family only.  
**Source files:** `Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`,
`Engine/Material/Compiler/src/Expressions/Utility.cpp`,
`Engine/Rendering/Vulkan/shaders/material_params.glsl`,
`Tests/Material/ExpressionCompileTests.cpp`,
`Tests/Rendering/MaterialRenderTests.cpp`.  
**Implementation status:** Source traced. Existing `[compiler][expr]` coverage
compiles SceneTexture output 0 with default ID 0 in PostProcess;
`[compiler][coverage]` attempts the default ID across domain variants but
requires each expression to compile in at least one configuration rather than
asserting success for every domain; `[vulkan][render][postprocess]` fixtures
sample ID 8. The suites do not test all buffer decodes or the auxiliary
Size/InvSize outputs.  
**Documentation:** Compatibility Matrix, Nodes, Textures, Source Index.  
**Limitation:** Surface translucent ID 1 acceptance and per-ID rendered
decoding remain without dedicated fixtures; rejection branches are not
asserted by the broad compilation-coverage test.

### MAT-R-029 — Modulate refraction disables blend without scene sampling

**Subsystem:** Surface output consumption and forward blend paths  
**Finding:** The translator admits Opacity and, when configured, Refraction
for the translucent blend family. Modulate's Vulkan fragment branch is tested
before Refraction and writes material color with alpha 1 without reading
Opacity. Separately, `MaterialGpuCompile` marks every translucent-family
material with a non-None refraction method as `usesRefraction`, and the Vulkan
pipeline disables fixed-function blending for that flag. Thus Modulate with
Refraction set to None multiplies the destination, while a non-None method
disables that multiplication without causing the shader to sample Scene Color.
Translucent uses opacity in premultiplied compositing; Additive scales material
color by opacity, including in the refraction branch. The GBuffer writer also
does not pack Tangent or Anisotropy, and the forward lighting call has no
arguments for them.  
**Source files:** `Engine/Material/Compiler/src/PassAssembly.cpp`,
`Editor/MaterialBridge/src/MaterialGpuCompile.cpp`,
`Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`,
`Engine/Rendering/Vulkan/shaders/material_gbuffer.frag`,
`Engine/Rendering/Vulkan/shaders/material_forward.frag`,
`Engine/Rendering/Vulkan/shaders/material_depth.frag`,
`Engine/Rendering/Vulkan/shaders/material_selection.frag`,
`Engine/Rendering/Vulkan/shaders/material_postprocess.frag`,
`Tests/Rendering/MaterialRenderTests.cpp`.  
**Implementation status:** Source traced. Existing renderer fixtures cover
Translucent, Additive, Modulate, and Translucent refraction separately; they do
not isolate Modulate opacity/refraction combinations.  
**Documentation:** Material Output, Compatibility Matrix, Blend Modes,
Source Index.  
**Limitation:** These are inspected Vulkan behaviors; other backends require
their own trace and tests.

### MAT-R-030 — Math constant folding is selective and finite-only

**Subsystem:** Material expression numeric semantics  
**Finding:** The shared `MapN` path unifies numeric widths and folds constants
only when every result lane is finite. Non-finite results fall through to a
uniform/preshader or shader expression rather than becoming a compile error.
Some operators have preshader mappings; specialized nodes such as Dot and
Append implement their own uniform paths. `Clamp` uses a guarded upper edge in
constant folding but emits raw GLSL `clamp` for runtime inputs. Remap has no
clamp or zero-source-range check; SmoothStep does not validate edge order.
Round uses C++ `std::round` when folded and GLSL `round` in shader code, so
exact half-way values may have different tie behavior.
The broad compiler coverage test proves shaderc acceptance for a node in at
least one configuration, not numeric equivalence across domains or inputs.  
**Source files:** `Engine/Material/Compiler/src/Expressions/Common.cpp`,
`Engine/Material/Compiler/src/Expressions/Math.cpp`,
`Engine/Material/Compiler/src/Translator.cpp`,
`Engine/Material/Graph/src/Expressions/Math.cpp`,
`Tests/Material/ExpressionCompileTests.cpp`,
`Tests/Material/CompileCoverageTests.cpp`.  
**Implementation status:** Source traced. The `[compiler][expr]` selection
passed in this documentation increment; its constant-fold and vector-shaping
cases are representative, not exhaustive.  
**Documentation:** Nodes, Pins, Compilation, Source Index.  
**Limitation:** Runtime exceptional-value behavior is backend/driver dependent
and has not been measured across all generated operations.

### MAT-R-031 — Eight shader UV slots do not mean eight mesh UV attributes

**Subsystem:** Mesh vertex format and material coordinate inputs  
**Finding:** `MaterialParameters` declares eight UV slots, but `MeshVertex`
contains only `uv0`. The surface vertex template places that attribute in
slot 0 and initializes slots 1–7 to zero. Connected `CustomUV0`–`CustomUV7`
outputs replace selected slots before interpolation; disconnected pins do
not override them. The fullscreen PostProcess path initializes all eight
slots from screen UV. Thus `TextureCoordinate.index` selects a shader-context
slot, not a second or later imported mesh UV channel.  
**Source files:** `Engine/Rendering/RHI/include/Luma/RHI/MeshData.h`,
`Engine/Rendering/Vulkan/shaders/material_params.glsl`,
`Engine/Rendering/Vulkan/shaders/material_template.vert`,
`Engine/Material/Compiler/src/PassAssembly.cpp`,
`Engine/Material/Compiler/src/Expressions/TextureCoordinates.cpp`.  
**Implementation status:** Source traced; no dedicated multi-UV mesh fixture
was found in the inspected material tests.  
**Documentation:** Material Textures, Node Reference, Material Output,
Source Index.  
**Limitation:** This describes the current Vulkan surface/post-process
templates and RHI mesh vertex format; other backends or future vertex formats
require separate verification.

### MAT-R-032 — Normal inversion is not preserved by Phase-1 migration

**Subsystem:** Fixed-input normal conversion  
**Finding:** The shared color/scalar migration branch inserts `OneMinus` for
an inverted texture, but `BuildNormal` does not inspect `MaterialInput.invert`.
It does preserve normal strength and optional green-channel flipping. A
legacy Normal input with inversion enabled is therefore converted without
that operation and without an inversion-specific migration note. The nearby
Unlit conversion is a separate compatibility adjustment: because graph Unlit
uses EmissiveColor only, migration adds BaseColor to intensity-scaled
EmissiveColor.  
**Source files:** `Engine/Material/src/MaterialMigrationV4.cpp`,
`Engine/Material/include/Luma/Material/MaterialMigrationV4.h`,
`Tests/Material/MaterialMigrationV4Tests.cpp`.  
**Implementation status:** Source traced and test source inspected. The
existing normal fixture sets strength and flip-green but not invert; a
separate Unlit fixture checks the constant color/emissive sum. Tests were not
rerun during this documentation increment.  
**Documentation:** Material Migration, Source Index.  
**Limitation:** This finding describes current migration code, not every
historical asset's intended inversion semantics; no dedicated regression test
covers normal inversion.

### MAT-R-033 — Material Stats are structural counters, not GPU timings

**Subsystem:** Material compilation and optimization evidence  
**Finding:** The graph editor counts newline characters in the generated
material vertex and pixel bodies and reports parameter/texture-layout sizes.
Those are structural indicators, not a complete pass shader, SPIR-V
instruction, bandwidth or frame-time measurement. The translator compiles
from active Material Output dependencies after a graph-wide cycle scan.
Uniform scalar/vector parameter expressions can be evaluated by the CPU
preshader; static-switch values instead form a permutation key. In Vulkan,
the translucent pass sorts instances back-to-front, and any drawable
refraction material triggers one opaque-scene-color copy for the pass.  
**Source files:** `Editor/MaterialEditors/src/MaterialGraphEditor.cpp`,
`Engine/Material/Compiler/src/Translator.cpp`,
`Engine/Material/Compiler/src/Preshader.cpp`,
`Editor/MaterialBridge/src/MaterialGpuCompile.cpp`,
`Engine/Rendering/ShaderCompiler/src/ShaderCompiler.cpp`,
`Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`.  
**Implementation status:** Source traced. Existing `[compiler][preshader]`
tests check CPU evaluation and static-switch keys; no GPU timing benchmark
was run in this documentation increment.  
**Documentation:** Material Optimization, Source Index.  
**Limitation:** Runtime cost still depends on scene content, device, compiler,
resolution, pass selection and material coverage; no numeric performance
claim is made.

### MAT-R-034 — Content Browser instance creation uses the legacy model

**Subsystem:** Material asset creation and shared-extension loading  
**Finding:** The Content Browser callback invokes `CreateMaterialInstanceAsset`,
which constructs `MaterialInstance` and uses legacy `MaterialLibrary`
`Exists`/`SetInstance`/`Save`, not `GraphMaterialInstance`. The legacy loader
reads `.lmat` with `MaterialSerializer`; that reader accepts a JSON object,
reads legacy settings and optional `inputs`, and does not interpret the graph
payload. Since graph `.lmat` assets share the extension but store `graph`
rather than legacy `inputs`, a graph parent can be treated by this path as a
legacy material with default fixed inputs. The generic creation callback
therefore must not be assumed to create a graph instance. The legacy instance
serializer likewise does not validate graph type/version; when given a graph
v4 instance, it can read compatible name/parent fields but ignores the
graph-format override array and top-level settings overrides.  
**Source files:** `Editor/panels/ContentBrowser/src/ContentBrowser.cpp`,
`Editor/LumaEditor/EditorScreen.cpp`,
`Engine/Material/src/MaterialLibrary.cpp`,
`Engine/Material/src/MaterialSerializer.cpp`,
`Engine/Material/src/MaterialInstanceSerializer.cpp`,
`Engine/Material/src/GraphAssets.cpp`,
`Tests/Editor/ContentBrowserTests.cpp`.  
**Implementation status:** Source traced. The Content Browser tests cover
menu opening and folder creation but do not exercise material-instance
creation or graph-parent loading.  
**Documentation:** Creating Materials, Asset Format, Source Index.  
**Limitation:** No interactive reproduction was available in the current
editor launch; the behavior is derived from the inspected callback and loader.

### MAT-R-035 — Parameter names share bindings by exact name and kind

**Subsystem:** Graph compiler parameter declarations  
**Finding:** The translator compares parameter names as exact strings.
Same-name declarations with different kinds fail with a diagnostic on the
conflicting node. Same-kind scalar/vector declarations share the collected
parameter and preshader slot; the first declaration supplies its metadata and
default. StaticSwitchParameter and StaticBoolParameter both use the static
switch parameter kind, while StaticBool is a compile-time constant. Scalar
slider bounds are copied as editor metadata and are not runtime clamps.  
**Source files:** `Engine/Material/Compiler/src/Translator.cpp`,
`Engine/Material/Compiler/src/Expressions/ConstantsParameters.cpp`,
`Engine/Material/Graph/src/Expressions/ConstantsParameters.cpp`,
`Tests/Material/PreshaderTests.cpp`.  
**Implementation status:** Source traced. The existing preshader tests
explicitly cover different-kind name collision and parameter metadata; they
do not test same-kind nodes with conflicting defaults or case-distinct names.  
**Documentation:** Parameters, Node Reference, Error Catalog, Source Index.  
**Limitation:** UI behavior for duplicate names and slider interaction was
not tested in the editor.

### MAT-R-036 — Collection revisions refresh parameter blocks without recompiling

**Subsystem:** Material parameter collections and scene bridge updates  
**Finding:** `SetCollectionValue` uses exact-name lookup, stores the `.x` lane
for scalar entries or all four lanes for vector entries, and increments the
collection revision on success. A missing collection or name returns false.
The scene bridge detects changed revisions, reevaluates the material
Preshader, and updates the existing material parameter block without
recompiling. If a referenced collection is missing, it takes the material
compile/error path and retains the last good shaders.  
**Source files:** `Engine/Material/src/MaterialLibrary.cpp`,
`Engine/Material/Compiler/src/Preshader.cpp`,
`Editor/MaterialBridge/src/MaterialSceneBridge.cpp`,
`Tests/Material/MaterialAssetsV4Tests.cpp`,
`Tests/Editor/MaterialSceneBridgeTests.cpp`.  
**Implementation status:** Source traced. Existing `[material][v4]` coverage
checks scalar value update/revision and missing-name failure. The
`[bridge][collection]` cases check shared collection reads, a changed scalar
without another material compile, and no repeated update for an unchanged
revision.  
**Documentation:** Parameters, Instances, Optimization, Source Index.  
**Limitation:** The bridge change test covers one updated scalar material;
interactive collection editing, vector refresh, and editor restart/reopen are
not verified.

### MAT-R-037 — Collection revisions are runtime-only and names are scalar-first

**Subsystem:** Parameter collection serialization and lookup  
**Finding:** The graph collection serializer writes only the name, scalar
array and vector array. It does not serialize `revision`; loading constructs a
new collection with the struct's default revision. Compiler lookup and
`SetCollectionValue` compare exact names and search scalars before vectors, so
a duplicate scalar/vector name resolves to the scalar entry.  
**Source files:** `Engine/Material/include/Luma/Material/GraphAssets.h`,
`Engine/Material/src/GraphAssets.cpp`, `Engine/Material/src/MaterialLibrary.cpp`,
`Engine/Material/Compiler/src/Expressions/Collections.cpp`.  
**Implementation status:** Source traced. Existing collection persistence
fixtures cover scalar/vector storage, but do not assert revision reset after
save/reload or duplicate-name behavior.  
**Documentation:** Parameters, Asset Format, Source Index.  
**Limitation:** There is no dedicated test for duplicate cross-kind names or
revision behavior across an editor restart.

### MAT-R-038 — Graph instance helper identity is name-only

**Subsystem:** Graph material instance override helpers  
**Finding:** `Find` compares exact names and returns the first match. `Set`
replaces the first same-name entry without considering kind, or appends if
none exists. `Remove` erases every matching name. The JSON loader accepts
duplicate override entries, so malformed hand-authored files can have
consumer-dependent duplicate behavior; normal setter usage should keep names
unique and kinds consistent with declarations.  
**Source files:** `Engine/Material/src/GraphAssets.cpp`,
`Engine/Material/src/GraphAssets.h`,
`Tests/Material/MaterialAssetsV4Tests.cpp`.  
**Implementation status:** Source traced. Existing tests cover setting,
finding, removing, and round-tripping a single entry per name; duplicate names
and kind replacement are not tested.  
**Documentation:** Material Instances, Asset Format, Source Index.  
**Limitation:** Runtime behavior for duplicate entries loaded directly from
JSON is not covered by a fixture.

## Findings

### MAT-R-001 — Two material data models coexist

**Subsystem:** Material assets and library  
**Finding:** Fixed-input `Material`/`MaterialInstance` and graph-based
`GraphMaterial`/`GraphMaterialInstance` have separate data structures, caches,
serializers, and APIs while sharing file extensions across format generations.  
**Source files:** `Material.h`, `MaterialInstance.h`, `GraphAssets.h`,
`MaterialLibrary.h`, `MaterialLibrary.cpp`, serializers.  
**Verification method:** Direct type/API inspection and asset loader tracing.  
**Implementation status:** Source confirmed.  
**Observed behavior:** `MaterialLibrary` maintains `m_entries` and `m_graph`
separately.  
**Expected behavior:** Callers use the correct family and serializer for the
asset generation.  
**Known limitations:** Extension-only identification is unsafe.  
**Documentation references:** Architecture, Asset Format, Instances.  
**Further investigation:** Audit every editor/renderer caller for family
selection and documented migration boundaries.

### MAT-R-002 — Legacy instance fallback is bounded and user-visible

**Subsystem:** Legacy instance resolution  
**Finding:** Missing parents, cycles, and chains deeper than 16 resolve to the
Default Material and warn once per key.  
**Source files:** `Engine/Material/src/MaterialLibrary.cpp`,
`Tests/Material/MaterialLibraryTests.cpp`.  
**Verification method:** Source inspection; tests named for cycles, missing
parents, and override chains exist.  
**Implementation status:** Verified in existing automated test coverage;
tests were not rerun for this documentation increment.  
**Observed behavior:** Broken chain overrides are discarded when fallback is
selected.  
**Expected behavior:** Report and recover instead of hanging.  
**Known limitations:** This does not prove equivalent graph-instance runtime
resolution behavior.  
**Documentation references:** Material Instances.  
**Further investigation:** Trace graph instance parent consumer and editor validation.

### MAT-R-003 — Graph material v4 persists nine settings

**Subsystem:** Graph serialization  
**Finding:** Graph material JSON writes domain, blend mode, shading model,
two-sided, opacity-mask clip, translucency lighting, refraction, post-process
location, and priority.  
**Source files:** `GraphAssets.h`, `GraphAssets.cpp`,
`MaterialAssetsV4Tests.cpp`.  
**Verification method:** Serializer inspection and existing round-trip tests.  
**Implementation status:** Verified in existing test coverage; current
worktree includes modified round-trip assertions.  
**Observed behavior:** Invalid/missing enum strings default rather than
producing strict validation errors.  
**Known limitations:** This serializer behavior differs from strict Python
validation.  
**Documentation references:** Material Properties, Asset Format.  
**Further investigation:** Decide whether native graph file loading should
report invalid enum values instead of silently defaulting.

### MAT-R-004 — Legacy serializers persist a smaller setting surface

**Subsystem:** Fixed-input serialization  
**Finding:** Legacy material JSON writes blend mode, shading model, two-sided,
and opacity-mask clip. Legacy instance setting overrides are blend mode,
two-sided, and clip.  
**Source files:** `MaterialSerializer.cpp`,
`MaterialInstanceSerializer.cpp`, `MaterialJson.cpp`.  
**Implementation status:** Source confirmed.  
**Known limitations:** The legacy fixed input settings do not include graph
domain, translucency-lighting mode, refraction, or post-process controls.  
**Further investigation:** Generate a version-by-version fixture matrix from
the repository history/release assets.

### MAT-R-005 — Material migration makes graph approximations

**Subsystem:** Asset migration  
**Finding:** `MigrateV3` converts fixed inputs to node chains. Instance
migration cannot express some structural settings as parameter overrides and
reports notes.  
**Source files:** `MaterialMigrationV4.h/.cpp`,
`MaterialMigrationV4Tests.cpp`, `MaterialLibrary.cpp`.  
**Verification method:** Source and targeted tests inspected.  
**Implementation status:** Verified by existing fixtures; not manually
executed during this documentation pass.  
**Known limitations:** Visual equivalence for arbitrary materials is not
established.  
**Further investigation:** Capture before/after renders in isolated fixtures;
map exact old file version discriminators.

### MAT-R-006 — Python generation is editor-side and asynchronous across modules

**Subsystem:** Code Editor bridge  
**Finding:** The committed Code Editor API builds a Python bootstrap that
emits a JSONL material command; the editor callback constructs a graph material
and saves it through `MaterialLibrary`. The Python script process completion
and editor asset save are distinct stages.  
**Source files:** `Editor/CodeEditor/src/ScriptSystem.cpp`,
`Editor/LumaEditor/EditorScreen.cpp`, `docs/PYTHON_MATERIAL_GENERATION.md`,
`Tests/CodeEditor/CodeEditorTests.cpp`.  
**Implementation status:** Verified by targeted tests executed before this
documentation request; exact editor UI flow still needs a source trace.  
**Known limitations:** Save does not compile the graph automatically.  
**Further investigation:** Trace cancellation, malformed command handling,
command-file cleanup, editor main-thread dispatch, and save failure UI.

### MAT-R-007 — Worktree differs from the recorded commit

**Subsystem:** Documentation provenance  
**Finding:** At documentation start, the worktree contained extensive
uncommitted modifications in material graph, renderer, import, editor, and
scene code. The HEAD commit is recorded as a baseline, not a complete snapshot
of all inspected code.  
**Verification method:** `git status --short --untracked-files=no`.  
**Implementation status:** Verified.  
**Known limitation:** Diffs were not all authored as part of this documentation
task and must be preserved.  
**Further investigation:** Rebase or re-audit this material documentation
against the eventual clean commit before public publication.

### MAT-R-008 — Graph instance version history needs fixture verification

**Subsystem:** Serialization/migration  
**Finding:** Current working-tree `GraphAssets.h` declares
`kGraphInstanceVersion = 4`, while migration comments refer to a Phase-1
instance version 1 and some older comments in repository files use other
version labels. The loader migrates graph-instance files whose probed version
is lower than the graph version.  
**Status:** Unverified historical compatibility boundary.  
**Risk:** Shared `.lmatinst` extension may cause older files to be interpreted
by the fixed-input serializer before conversion; exact release fixtures are
needed.  
**Further investigation:** Inspect git history/released assets and test every
known `type`/`version` pair including versions 1, 2, 3, and 4.

## Open investigation questions

| ID | Question | Evidence needed | Status |
| --- | --- | --- | --- |
| MAT-Q-001 | Does every registered node compile in its advertised stages? | Registry vs compiler mapping and test matrix | In progress |
| MAT-Q-002 | What are exact pin types, defaults, and compatibility rules? | Registry descriptors and `Graph::Connect`/editor connection code | In progress |
| MAT-Q-003 | What material instance overrides trigger new shader permutations? | Compiler key and Vulkan resource cache trace | In progress |
| MAT-Q-004 | How do blend modes implement alpha, depth writes, and sorting? | Full generated pass templates and renderer state setup | In progress |
| MAT-Q-005 | What is the actual branch/revision of the current dirty source? | Clean commit containing the modifications | Open |
| MAT-Q-006 | Are all graph-era functions and collections reachable at runtime? | Function calls inline by signature; collection values feed preshader. Verify asset and runtime update paths with focused tests | In progress |
| MAT-Q-007 | Which texture import formats/settings are supported end to end? | Import translators, asset registry, Vulkan texture loading | In progress |
| MAT-Q-008 | Is any shader cache persistent or only in-memory? | Shader compiler and renderer cache lifecycle | In progress |
| MAT-Q-009 | Which diagnostics are user-facing, and what are exact strings? | Translator/expression strings indexed; shaderc, asset, editor and runtime capture remains | Partial |
| MAT-Q-010 | Which Material Editor controls are functional and undoable? | UI callbacks/model/controller and focused UI tests | In progress |

## Change-control note

This is an internal research artifact. Keep source-grounded public statements
in the user guides; keep unresolved risks and engineering recommendations here.
Do not alter engine behavior to satisfy documentation assertions without a
separate implementation task and tests.

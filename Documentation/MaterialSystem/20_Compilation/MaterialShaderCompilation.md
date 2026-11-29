---
title: Material Shader Compilation
description: Graph translation, generated GLSL, shaderc compilation and cache behavior.
slug: /materials/compilation
category: Materials
sidebar_position: 20
audience:
  - Shader Programmers
  - Rendering Engineers
  - Engine Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Shader Compilation

## Compilation stages

Material compilation is a sequence of separate operations:

1. **Graph translation:** `MaterialCompiler::Translator` traverses
   setting-enabled output inputs and emits typed code chunks, helper
   functions, parameters, texture slots, preshader instructions, and
   diagnostics.
2. **Pass assembly:** `PassAssembly` wraps the generated vertex/pixel bodies
   with material defines, common shader includes and pass-specific GLSL
   templates.
3. **GLSL-to-SPIR-V compile:** `ShaderCompiler::Compiler` resolves includes
   and invokes shaderc targeting Vulkan 1.3.
4. **GPU pipeline preparation:** the editor/material bridge creates Vulkan
   shader modules and graphics pipelines for the active render targets.
5. **Resource upload/binding:** parameter blocks, textures, material handles
   and scene descriptors are provided when drawing.

An asset can pass serialization and fail any later stage. A graph can also
translate successfully but fail shaderc due to malformed custom GLSL or a
missing include. Conversely, an unused invalid-looking node can remain
unvisited if it is not reachable from an enabled output pin.

## Graph translation

The translator has a type-dispatched compile function for every ordinary
registered expression. The Material Output node is processed directly by
`Finish`. Translation memoizes node-output evaluation by graph/function scope,
node ID, output pin and shader stage. Recursive dependencies use an in-progress
set to detect self-reference. Before visiting outputs, `Finish` calls
`Graph::FindCycle`; a cycle causes compilation to return errors without
assembling pass sources.

Numeric values are represented by `CodeChunk` values that carry GLSL code,
`ValueType`, frequency and optional constant/preshader metadata. Helpers
perform constant folding and type-width unification where possible. Uniform
expressions can be evaluated by `EvaluatePreshader` into CPU-side parameter
blocks; varying expressions remain shader code.

The translator compiles a connected Normal input first, sets the pixel normal,
then evaluates other used pins. It chooses vertex stage for World Position
Offset and Custom UV outputs, and pixel stage for surface attributes. A
pixel-only descriptor used from a vertex-stage output produces an error.
Unused linked Material Output pins produce warnings rather than compilation
failure.

## Pass generation

Pass selection is currently:

| Settings | Generated passes |
| --- | --- |
| PostProcess domain | PostProcess |
| Surface with Translucent, Additive or Modulate | Forward, SelectionMask |
| Surface with Opaque or Masked | GBuffer, DepthOnly, SelectionMask |

Pass assembly writes GLSL 450 source and emits defines for pass, shader stage,
shading model, blend mode, two-sided state, Pixel Depth Offset and applicable
translucency/refraction settings. The shader template path and pass-specific
fields are documented in [Rendering Integration](../21_Rendering/MaterialRenderingIntegration.md).

## Shader compiler

`ShaderCompiler::CompileRequest` contains source, display name, stage, macro
defines and an optimization flag. The compiler uses a worker thread per
configured worker (minimum one) for asynchronous `Submit`/`Poll`, or
`CompileSync` for synchronous compilation. Each worker owns its own shaderc
compiler instance.

GLSL include resolution checks beside the requesting file and then the
configured shader include directory. Nested includes are resolved
recursively. Include contents, source text, stage, defines, shaderc version,
Vulkan/SPIR-V target and optimization setting contribute to the cache key.
Successful SPIR-V is stored under `<cacheDir>/<16-hex-key>.spv`; malformed or
invalid cache entries are treated as misses. Failed compilations expose the
shaderc log and parsed line/message diagnostics and are not stored as
successful entries.

This is a persistent shader-output cache, not a guarantee that every editor
path shares one cache directory. The material scene bridge selects a project
`Saved/ShaderCache` folder when a game root exists, otherwise a temporary
directory; callers can override the include and cache paths.

## Diagnostics

Translation diagnostics carry node ID, pin index and message. A node ID of
zero identifies a material-level issue; pin `-1` identifies the node rather
than a specific input. The bridge formats node diagnostics with the display
name and message. Shaderc errors include source line data where available.

Common exact translator errors include:

* `Unknown expression '<type>'`
* `Unknown input pin`
* `Missing input '<pin>'`
* `<Display Name> can't be used in the vertex shader (World Position Offset / Custom UVs)`
* `<Display Name> depends on itself`
* `<Display Name> can't be compiled yet`
* `Can't convert this value to a FloatN`
* `Can't convert a FloatN to a FloatM (use Append)`
* `The graph has a cycle: <display name> #<id> -> ...`

Expression-specific diagnostics are indexed in the
[Error Catalog](../Appendices/MaterialErrorCatalog.md). The strings above are
from the current working tree and may change with implementation.

## Failure isolation

Use the stage boundary to identify the right next action:

| Observation | Boundary to inspect |
| --- | --- |
| Settings or nodes missing after reopen | `GraphAssetSerializer` and library load path |
| Compile diagnostic points to a node or pin | Registry descriptor, graph links and translator |
| GLSL syntax/include error | Generated source and shaderc log |
| SPIR-V succeeds but no Vulkan pipeline | `Failed to create the pipeline of pass <n> for shader set <hash>`; check target formats, pipeline state and device validation |
| Pipeline succeeds but material is absent | `MaterialSceneBridge` collection/upload, draw material slot and fallback |
| Only some parameter values update | Preshader layout, parameter overrides and GPU block upload |

When Vulkan pipeline preparation for an updated material fails, the material
system logs `Material <key> keeps its previous shaders: a pipeline of the new
set failed` and retains the prior shader set. The failed pipeline log is
emitted by `VulkanMaterialPipelines`; do not infer that the new graph is
rendering merely because the previous version remains visible.

## Verification

`CompileCoverageTests.cpp` iterates the registered catalogue (excluding the
special output and function boundary nodes), builds representative inputs,
translates across Surface/Opaque, Surface/Masked, Surface/Translucent and
PostProcess domains, and submits generated vertex/fragment source to shaderc.
The existing `[compiler]` selection passed in this documentation increment:
31 test cases and 2,505 assertions. This verifies the combinations exercised
by the fixtures; it does not prove rendered equivalence or every property
value.

## Source references

* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Material/Compiler/src/Expressions/`
* `Engine/Rendering/ShaderCompiler/src/ShaderCompiler.cpp`
* `Engine/Rendering/ShaderCompiler/src/ShaderCache.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Tests/Material/CompileCoverageTests.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialSystem.cpp`

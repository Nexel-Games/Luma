---
title: Material Troubleshooting
description: Diagnose material asset, graph, compiler, shader and renderer failures.
slug: /materials/troubleshooting
category: Materials
sidebar_position: 23
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Troubleshooting

## Start at the last successful boundary

Material generation, persistence, translation, shaderc compilation, Vulkan
pipeline creation and drawing are separate operations. Identify the last
operation that succeeded before changing the graph or rerunning a script.

| Evidence | Likely boundary | First checks |
| --- | --- | --- |
| Python traceback | Python script validation/execution | Read the traceback and confirm setting names, types and API availability. |
| Python succeeded, no asset visible | Native JSONL command handling or asset refresh | Check editor console and Output, verify the project path, refresh the asset browser, check disk path. |
| `.lmat` exists but editor cannot load it | Asset type/version/serializer | Inspect JSON `type` and `version`; extension alone does not identify format. |
| Asset opens but compiler reports a node/pin | Graph translation | Check the node descriptor, pin index/type, required inputs and settings-dependent pins. |
| Compiler succeeds but shaderc fails | Generated GLSL or include | Read shaderc line/error output; inspect Custom node code and include names. |
| SPIR-V exists but pipeline is absent | Vulkan target/pipeline creation | Inspect render-target formats, device validation and the pipeline error log. |
| Pipeline exists but expected surface is missing | Material selection or draw integration | Check mesh section/material slots, visibility, default fallback and `Drawable` state. |
| Texture looks black/white or colour-shifted | Asset path, sRGB/data selection, binding | Check metadata, filename tokens, sampler property and GPU texture slot. |

## Common graph errors

| Diagnostic | Meaning | Resolution |
| --- | --- | --- |
| `Unknown expression '<type>'` | Node type is absent from the current registry. | Replace with a registered node or migrate the asset to the current node schema. |
| `Unknown input pin` | Link references an input index beyond the descriptor. | Recreate the link using the current ordered pin list. |
| `Missing input '<name>'` | A required pin is not linked. | Connect a compatible source. |
| `Can't convert a FloatN to a FloatM (use Append)` | A non-scalar vector is being widened. | Build a new vector explicitly using Append or Make FloatN. |
| `Can't convert this value to a FloatN` | A non-numeric type reached a numeric conversion. | Use a numeric output or texture sampling node. |
| `... can't be used in the vertex shader ...` | Pixel-only expression feeds World Position Offset or Custom UV. | Move it to a pixel-stage output or replace the source. |
| `The graph has a cycle: ...` | Dependencies form a loop. | Remove one or more links so data flows acyclically toward Material Output. |
| `Pin <name> is ignored for <reason>` | A connected output is disabled by material settings. | Select compatible settings or use an enabled output pin. |

The editor prevents many invalid connections, but deserialized files and
programmatically generated graphs can bypass editor validation. Compile after
changing generated or migrated assets.

## Setting-dependent node failures

* Scene Depth is limited to translucent-family Surface materials and
  PostProcess materials.
* Scene Texture accepts Scene Color/Depth in translucent-family Surface
  materials; its GBuffer and post-process input IDs require PostProcess.
* Scene Color requires a translucent-family Surface material.
* Refraction output is used only for translucent-family Surface blend modes
  with a non-`None` refraction method.
* Opacity Mask is only meaningful in Masked blend mode.
* PostProcess uses EmissiveColor as the result; surface attributes are ignored.

See the exact settings-dependent list in the
[Material Output Reference](../09_MaterialOutput/MaterialOutputReference.md).

## Material Function failures

The compiler inlines function outputs and binds each Function Input to the
matching caller pin. If compilation fails, check the exact function asset path,
output index, input type and preview-default setting. Recursive calls and
nesting beyond 16 levels are rejected. Function Input used outside a function
reports `Function Input is only valid inside a Material Function`. See the
[Material Function guide](../16_Functions/MaterialFunctions.md) and
[Error Catalog](../Appendices/MaterialErrorCatalog.md).

## Texture and GPU-resource limitations

* A Texture Sample with no assigned texture reports `<Display Name> has no
  texture`.
* A connected `Tex` pin must evaluate to a texture object; otherwise it
  reports `Tex needs a texture object`.
* Texture Property requires a 2D texture object and reports
  `Texture needs a 2D texture object` for other types.
* The current Vulkan material flush path uses the white image index for cube
  bindings because the texture cache has no cube uploads yet.
* Filename-based sRGB inference is only a fallback. Explicit Luma metadata
  overrides it; inspect both before diagnosing colour space.

## Python and native asset save

Python schema errors raise `TypeError` or `ValueError` in the worker and are
shown in the Code Editor output. If Python reports command success, confirm
that the editor-side command was accepted and `SaveGraphAsset` completed.
Refresh the asset browser only after checking the project asset root and
virtual path mapping.

The graph save path creates parent directories and clears the dirty state
after successful serialization. Serialization does not compile the graph.
When retrying a script, prefer a new output path or explicitly load and update
the existing graph instead of assuming repeated execution is idempotent.

## Material fallback and stale data

The legacy fixed-input `MaterialLibrary::Resolve` detects missing parents,
cycles and chains deeper than 16 and falls back to the default material with
a warning. The graph scene bridge has its own resolver: it walks instance
parents leaf-first for at most 16 steps. An unresolved root or an over-depth
chain returns the Default Material handle and logs
`'<path>' is not a loadable material; using the Default Material`. That
fallback does not repair or rewrite the saved graph instance. The editor's
parameter model is separate again: if it cannot find a root within its bound,
its parameter groups can be empty even though the file itself loaded.

The Vulkan material system can retain prior shaders when new pipeline
preparation fails. A visible old result can therefore be stale rather than
evidence that the new graph compiled. Inspect the material build log and
pipeline error before trusting the preview.

## Remaining diagnostics to catalog

The [Material Error Catalog](../Appendices/MaterialErrorCatalog.md) now records
the literal diagnostics found in the translator and expression handlers.
Exact warning/error strings, trigger conditions, reporting surfaces and
recovery procedures still need separate extraction for serializer, asset
registry, editor, shaderc and Vulkan diagnostics. See the
[Research Ledger](../Appendices/MaterialResearchLedger.md) for the remaining
scope.

## Source references

* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/Expressions/`
* `Engine/Material/src/MaterialLibrary.cpp`
* `Editor/CodeEditor/src/ScriptSystem.cpp`
* `Editor/LumaEditor/EditorScreen.cpp`
* `Editor/MaterialEditors/src/InstanceParameters.cpp`
* `Editor/MaterialBridge/src/MaterialSceneBridge.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/ShaderCompiler/src/ShaderCompiler.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`

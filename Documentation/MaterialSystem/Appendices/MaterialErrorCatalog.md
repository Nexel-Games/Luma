---
title: Material Error Catalog
description: Known compiler, Python API and asset workflow diagnostics with investigation guidance.
slug: /materials/errors
category: Materials
sidebar_position: 39
audience:
  - Developers
  - Technical Artists
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Error Catalog

## Status and handling

This initial catalog includes exact diagnostics already found in the
inspected node/compiler/API, instance bridge and asset-workflow documentation.
It is not a complete engine/editor message inventory. Preserve the wording
from the Code Editor or Material Graph Editor when reporting a failure; do not
silently substitute a success-shaped fallback.

| Diagnostic / symptom | Likely condition | Next step |
| --- | --- | --- |
| `Unknown expression '<type>'` / `Missing node` | The translator cannot resolve the node or registry descriptor | Check asset node type and current registry; remove stale/invalid nodes. |
| `Unknown input pin` | Link targets an invalid fixed input index | Rebuild the graph link from the current descriptor. Dynamic custom/function inputs are treated separately. |
| `Missing input '<name>'` | A required descriptor input is not connected | Connect a compatible source. |
| `Input '<name>' needs a link` | An optional default is not a numeric float and the pin is unconnected | Connect the required texture/bool object/value. |
| `'<expression>' can't be compiled yet` | Descriptor has no compiler implementation | Use an implemented expression or add compiler support. |
| `'<expression>' can't be used in the vertex shader (World Position Offset / Custom UVs)` | A pixel-only expression is reached from a vertex-stage output | Move it to a pixel-stage output or replace it with vertex-compatible data. |
| `'<expression>' depends on itself` / `The graph has a cycle: ...` | Recursive dependency within a graph | Remove a link in the cycle. |
| `'<op>' needs float inputs` / `Needs float inputs` | Numeric math operation received a non-float chunk | Convert the graph to numeric values or sample the texture first. |
| `Can't combine a Float<N> and a Float<M> (use Append or Component Mask to match widths)` | Two vector operands have different widths and neither is scalar | Explicitly mask or append components to make widths agree. Float1 broadcasts; unequal non-scalar widths do not. |
| `Can't convert this value to a FloatN` | A texture/bool/object reached numeric casting | Use a numeric pin or sample the texture object. |
| `Can't convert a FloatN to a FloatM (use Append)` | A non-scalar vector is being widened | Use Append or Make FloatN; widening by implicit zero-fill is not supported. |
| `Truncated a FloatN to a FloatM` | Wider float vector is narrowed | This is a warning; verify dropped trailing channels are intentional. |
| `Append needs float inputs` / `Append result would have more than 4 components` | Append input is not numeric or combined width exceeds Float4 | Use numeric inputs and keep the result at four or fewer components. |
| `Component Mask selects no channels` / `Component Mask selects <c> but the input is a FloatN` | Mask is empty or selects a channel outside the input width | Select at least one existing component. |
| `Parameter '<name>' is already a <kind> parameter (node #<id>)` | Same parameter name is declared with a different parameter kind | Give the parameter a unique name or make its declared types agree. |
| `Scene Depth can only be used in translucent or post-process materials` | SceneDepth used in an unsupported Surface blend configuration | Use PostProcess or Translucent/Additive/Modulate and recompile. |
| `Tex needs a texture object` | TextureSample's connected texture-object input does not evaluate to Texture2D or TextureCube | Check the connected node output type and pin index. |
| `Texture Sample has no texture` | TextureSample has no assigned texture and no valid texture-object connection | Assign a texture or connect a compatible texture object. |
| `Texture needs a 2D texture object` | TextureProperty input is not a Texture2D | Supply a 2D texture object; cube textures are not accepted by this node. |
| `Heightmap Texture needs a 2D texture object` / `Height Map needs a 2D texture object` | A height-based utility received the wrong texture dimension | Connect a Texture2D object to the required input. |
| `Additional output '<entry>' must be Name:Float1..Float4` | Custom node output declaration is missing a name or declares an unsupported type | Use comma-separated `Name:Float1` through `Name:Float4` declarations. |
| `Custom input '<name>' must be a float value` | A named Custom input receives a bool or texture value | Connect a numeric Float1–Float4 input. |
| `Custom has no output <index>` | A graph link asks for a Custom output index not declared by the node | Update the link or declare that additional output. |
| `Vertex Interpolator needs a float value` | A bool/texture value is being sent through a varying to the pixel stage | Interpolate a numeric Float1–Float4 value instead. |
| `No Named Reroute Declaration called '<name>'` | No declaration with the usage node's exact name exists in the current graph scope | Add or rename a declaration in that graph/function scope. |
| `Scene Texture can only read this buffer in post-process materials` | Scene Texture selects a GBuffer ID from an unsupported Surface configuration | Use PostProcess domain, or restrict Surface translucency to SceneColor/SceneDepth IDs. |
| `Scene Color can only be used in translucent materials` | SceneColor is used outside Surface Translucent/Additive/Modulate | Select a supported Surface blend mode or use a compatible PostProcess SceneTexture. |
| `No Material Function selected` | MaterialFunctionCall has no asset path | Select a valid MaterialFunction asset. |
| `Material Function '<path>' was not found` | The function path does not resolve through the library | Verify the asset path, type and load state. |
| `'<path>' has no output <index>` | The call requests an output pin absent from the function signature | Rebuild the link using the function's current ordered outputs. |
| `Input '<name>' needs a Static Bool` / `Texture Cube` / `Texture 2D` | A bound function input has the wrong non-numeric type | Connect the exact declared texture/bool type; numeric float values use numeric casting. |
| `Function Input is only valid inside a Material Function` | A Function Input node is reached in a graph scope without a current function | Place it inside a MaterialFunction graph and call it from a material. |
| `Input '<name>' isn't connected` | A caller input is missing and the Function Input has preview-default disabled | Connect the caller pin or enable the preview default. |
| `'<path>' calls itself` | Direct or indirect function recursion was detected | Remove the recursive call chain. |
| `Material Functions nest more than 16 deep` | Function call nesting exceeds compiler limit | Reduce the call depth. |
| `'<path>' is not a loadable material; using the Default Material` | The graph scene bridge cannot resolve a graph material/instance chain to a loadable root, including a chain beyond its 16-step walk | Verify every parent path and asset type; repair and save the chain. The runtime fallback does not rewrite the saved instance. |
| `No Parameter Collection selected` | CollectionParameter has no collection asset | Select a valid ParameterCollection. |
| `Parameter Collection '<path>' was not found` | The collection asset path does not resolve | Verify path, asset type and library load state. |
| `'<path>' has no parameter '<name>'` | The collection does not contain the requested scalar/vector name | Correct the parameter name or add it to the collection. |
| Material file is not a graph material (v4) | Graph editor could not load the asset as a v4 GraphMaterial | Verify asset family, JSON type/version and editor route; use migration where supported. |
| `TypeError` or `ValueError` during Python generation | Unsupported setting name, value type, enum, or range | Inspect `supported_settings()` and correct the authored value. |
| Asset absent from Asset Browser after script | Python command emission, native save, registry refresh or path resolution failed at a different stage | Check both Code Editor output and editor logs; verify on-disk virtual path and refresh assets. |
| `shader compile failed: <message>` | Generated GLSL failed shaderc compilation in the editor bridge | Preserve the first shaderc diagnostic and generated pass/stage; check the cited GLSL line and included shader files. |
| `Failed to create the pipeline of pass <n> for shader set <hash>` | SPIR-V compiled, but Vulkan rejected a graphics pipeline for the pass and target generation | Check the numeric pass, target formats, raster/depth/blend state and Vulkan validation output; shaderc success does not establish pipeline support. |
| `Material <key> keeps its previous shaders: a pipeline of the new set failed` | The new material pipeline set could not be prepared | The material system retains the previous shader set; inspect the preceding `MaterialPipelines` error and retry after correcting the pipeline failure. |
| `Flat editor material compile failed: <message>` | The legacy fixed-input material compile path failed | Use the nested build diagnostic to distinguish translation from GPU compilation; this message is logged by the legacy editor bridge. |
| `Unsupported image '<filename>'` | The image translator does not recognize the source extension | Use PNG, JPG/JPEG, TGA, BMP, PSD, HDR or EXR, and verify the extension matches the file. |
| `Unsupported image '<ext>'` | The decoder was called directly with an unsupported extension | Use a supported image format or correct the supplied extension. |
| `Cannot read '<filename>'` | The decoder cannot open the source file | Check that the file exists and is readable by the editor process. |
| `Image file is empty` | The decoder received a zero-byte image | Replace the source with a valid image file. |
| `Texture '<name>' has no image data` | The import factory found no bytes in the file or embedded source | Re-export or relink the source image, then retry import. |
| `Could not encode '<filename>'` | PNG re-encoding failed, such as during PSD conversion or max-size resizing | Verify available memory and that the source decoded to a valid image; preserve the importer log. |
| `Could not write '<path>'` | The importer cannot write the temporary or output file | Check destination permissions, free space and file locks. |
| `Could not replace '<path>'` | The importer cannot atomically replace the output with its temporary file | Check destination permissions and file locks; preserve the failed import log. |

## Diagnostic boundaries

* Python validation errors occur before the native editor command.
* Native command errors occur after JSONL handoff.
* Save errors occur in graph asset persistence.
* Translator errors/warnings occur during graph-to-shader translation.
* GPU compiler errors occur after source generation.
* Runtime rendering defects can occur after all prior stages succeed.

The Material Graph Editor Stats panel separates translation diagnostics from
GPU compile output when available. For a full investigation, record the
material settings, graph, selected pass/stage, asset version, exact message
and editor log context.

## Warnings

Warnings do not necessarily stop translation, but they can indicate that the
shader does not use authored data as expected.

| Warning | Trigger | Interpretation |
| --- | --- | --- |
| `Truncated a Float<N> to a Float<M>` | A wider numeric value is cast to a narrower numeric pin | Trailing lanes are dropped; verify the destination width and intended channels. |
| `Pin <name> is ignored for <reason>` | A linked Material Output input is disabled by the domain, blend mode, refraction method or shading model | The link is retained in the graph but does not contribute to this material permutation. Change settings or remove the unused connection. |

`Pin ... is ignored for ...` reason text is setting-specific. Examples include
`the Post Process domain`, `the Opaque blend mode`,
`the Default Lit shading model`, and `a material without a refraction method`.
Exact spelling of names depends on the selected enum.

## Known gaps

The catalog now includes selected literal shaderc and Vulkan pipeline
diagnostics from the material bridge and renderer. It is still not a complete
shaderc, pass-assembly, GPU-pipeline, general asset-loader, or editor-console
inventory. Dynamic diagnostic wording should be checked against current
source before being copied into a bug report. The relevant research question
is MAT-Q-009 in the [Research Ledger](MaterialResearchLedger.md).

## Source references

* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/Expressions/Common.cpp`
* `Engine/Material/Compiler/src/Expressions/Math.cpp`
* `Engine/Material/Compiler/src/Expressions/TextureCoordinates.cpp`
* `Engine/Material/Compiler/src/Expressions/Utility.cpp`
* `Engine/Material/Compiler/src/Expressions/Functions.cpp`
* `Engine/Material/Compiler/src/Expressions/Collections.cpp`
* `Editor/MaterialBridge/src/MaterialSceneBridge.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp`
* `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialSystem.cpp`
* `Engine/Asset/src/ImageDecode.cpp`
* `Engine/AssetImport/src/Translators/ImageTranslator.cpp`
* `Engine/AssetImport/src/Factories/TextureFactory.cpp`
* `Engine/AssetImport/src/Factories/FactoryCommon.cpp`

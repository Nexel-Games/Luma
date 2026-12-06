---
title: Material Source Index
description: Source locations for Luma material data, serialization, migration and tests.
slug: /materials/source-index
category: Materials
sidebar_position: 35
audience:
  - Engine Programmers
  - Documentation Engineers
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Source Index

This index covers source files inspected for the architecture, assets,
settings, graph schema, compiler, renderer, editor and Python documentation
increments. It is not a complete inventory of every material-related source
file. Subsystem expansion is ongoing.

| Repository-relative path | Subsystem | Responsibilities / symbols | Related documentation | Status |
| --- | --- | --- | --- | --- |
| `Engine/AssetImport/src/Pipelines/TexturePipeline.cpp` | Texture import | Import texture settings, request gating and destination planning | Textures, Error Catalog | Inspected |
| `Engine/AssetImport/src/Factories/TextureFactory.cpp` | Texture import | PSD conversion, max-size resize, image writes and import metadata | Textures, Error Catalog | Inspected |
| `Engine/AssetImport/src/Translators/ImageTranslator.cpp` | Image decoding | Supported image extensions and texture-node color-space inference | Textures, Error Catalog | Inspected |
| `Engine/Asset/src/ImageDecode.cpp` | Image decoding | PNG/JPEG/TGA/BMP/PSD/HDR/EXR decoding to RGBA | Textures, Error Catalog | Inspected |
| `Engine/Asset/src/TextureColorSpace.cpp` | Texture metadata | Filename-token sRGB heuristic and explicit metadata override | Textures | Inspected |
| `Engine/Material/include/Luma/Material/Material.h` | Legacy core | `Material`, `MaterialInput`, `MaterialSettings`, fixed defaults | Architecture, Properties | Inspected |
| `Engine/Material/include/Luma/Material/MaterialTypes.h` | Core types | Material parameter and setting enums; parameter key API | Properties, Asset Format | Inspected |
| `Engine/Material/src/MaterialTypes.cpp` | Core defaults | `ParameterKey`, display names, color classification, texture-view selection, default inputs | Architecture, Properties | Inspected |
| `Engine/Material/include/Luma/Material/MaterialInstance.h` | Legacy instances | Parent path, indexed overrides, optional legacy settings | Instances | Inspected |
| `Engine/Material/include/Luma/Material/GraphAssets.h` | Graph assets | Graph material/instance/function/collection data types and versions | Architecture, Asset Format | Inspected; worktree modified |
| `Engine/Material/include/Luma/Material/MaterialLibrary.h` | Asset cache | Fixed and graph APIs, dirty/version interfaces, resolver declarations | Architecture, Instances | Inspected |
| `Engine/Material/src/MaterialLibrary.cpp` | Loading/resolution | Separate fixed/graph APIs, version-based graph migration, parent-chain resolution, texture fallback, save/reload, graph cache | Architecture, Instances, Migration, Asset Format | Inspected; worktree modified |
| `Engine/Material/include/Luma/Material/MaterialSerializer.h` | Legacy serializer API | File read/write API for fixed material | Asset Format | Inspected |
| `Engine/Material/src/MaterialSerializer.cpp` | Legacy material JSON | Legacy settings/input representation and older constants layout | Asset Format, Migration | Inspected |
| `Engine/Material/include/Luma/Material/MaterialInstanceSerializer.h` | Legacy serializer API | File read/write API for fixed instance | Asset Format, Instances | Inspected |
| `Engine/Material/src/MaterialInstanceSerializer.cpp` | Legacy instance JSON | Parent, override settings, indexed input overrides; no graph type/version check | Asset Format, Instances | Inspected |
| `Engine/Material/src/MaterialJson.cpp` | Serialization helpers | Enum names/parsers, input JSON helpers and legacy key conversion | Asset Format | Inspected |
| `Engine/Material/include/Luma/Material/MaterialMigrationV4.h` | Migration API | `MigrateV3`, `MigrateInstanceV1` contract | Migration | Inspected |
| `Engine/Material/src/MaterialMigrationV4.cpp` | Migration implementation | Graph recipe builder, role-specific compatibility adjustments, and fixed-to-graph conversion | Migration | Inspected |
| `Engine/Material/src/GraphAssets.cpp` | Graph persistence | Graph JSON/property tags, settings and collection serialization, exact asset-version checks, graph instance override helpers/arrays; collection revision is omitted | Properties, Parameters, Instances, Asset Format | Inspected; worktree modified |
| `Engine/Material/Graph/include/Luma/MaterialGraph/Graph.h` | Graph representation | Node/link/comment/pin structures | Graph Architecture | Inspected |
| `Engine/Material/Graph/src/Graph.cpp` | Graph behavior | Node/link operations and low-level checks | Graph Architecture, Pins | Inspected |
| `Engine/Material/Graph/include/Luma/MaterialGraph/ExpressionRegistry.h` | Node schema | Expression descriptors, pin/property metadata | Nodes, Pins | Inspected |
| `Engine/Material/Graph/src/ExpressionRegistry.cpp` | Node registration | Registry initialization and catalogue | Nodes, Pins | Inspected |
| `Engine/Material/Compiler/include/Luma/MaterialCompiler/Translator.h` | Compiler interface | `Translator`, `CompileOutput`, `Finish`, diagnostics | Compilation | Inspected |
| `Engine/Material/Compiler/src/Translator.cpp` | Translation | Pin-use rules, graph-to-chunk translation, diagnostics | Output, Domains, Compatibility Matrix, Compilation, Error Catalog | Inspected |
| `Engine/Material/Compiler/src/PassAssembly.cpp` | Pass assembly | `PassesFor`, generated stage source and pass templates | Blend Modes, Rendering | Inspected |
| `Engine/Material/Compiler/src/Expressions/` | Node compilation | Per-node GLSL translation implementations | Nodes, Compilation | Sampled; complete per-node mapping pending |
| `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialSystem.cpp` | Vulkan material resources | Material GPU resource creation/lifetime; retains prior shaders when updated pipeline preparation fails | Rendering, Compilation, Error Catalog | Inspected |
| `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialLayout.cpp` | GPU layout | Material parameter/texture layout | Rendering, Parameters | Inspected |
| `Engine/Rendering/Vulkan/src/Vulkan/Materials/VulkanMaterialPipelines.cpp` | Vulkan pipelines | Material pass pipeline state, blend configuration and pipeline-creation diagnostics | Blend Modes, Rendering, Compilation, Error Catalog | Inspected |
| `Engine/Rendering/Vulkan/src/Vulkan/Textures/VulkanTextureCache.cpp` | Vulkan textures | sRGB/linear views, sampler creation and mip-chain upload | Textures, Optimization | Inspected |
| `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp` | Renderer integration | Surface passes, per-instance translucency sorting, single refraction snapshot, sequential post-process copies | Domains, Blend Modes, Rendering | Inspected; worktree modified |
| `Engine/Rendering/Vulkan/shaders/lighting_common.glsl` | PBR lighting | GGX, Smith, Fresnel and shading-model lighting | Shading Models, PBR | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_forward.frag` | Forward surface | Lit output and blend branches; Modulate precedes and bypasses opacity/refraction use | Material Output, Blend Modes, Rendering | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_gbuffer.frag` | Deferred surface output | Packs BaseColor/model ID, Normal/Roughness, Metallic/Specular/AO, Emissive and model-specific custom data | Material Output, Rendering, PBR | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_depth.frag` | Depth output | Runs pixel material for Masked or nonzero PixelDepthOffset permutations | Material Output, Blend Modes | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_selection.frag` | Selection output | Produces coverage/visibility mask; masked materials clip while translucent coverage is whole-surface | Material Output, Blend Modes | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_postprocess.frag` | Post process | Fullscreen post-process output composition | Domains, Output | Inspected |
| `Engine/Rendering/RHI/include/Luma/RHI/MeshData.h` | Mesh input format | `MeshVertex` attributes, including the single `uv0` coordinate | Textures, Nodes | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_functions.glsl` | Material shader helpers | Fresnel, normals, parallax, transforms and UV helper implementations | Nodes, Textures, PBR | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_params.glsl` | Scene/material parameters | SceneTexture IDs 0–8 decode and attachment sizing, SceneDepth/SceneColor reads, per-pixel and per-object values | Nodes, Textures, Output, Compatibility | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_pixel.glsl` | Pixel-stage context | World/pixel normals, screen UV/position, depth, object bounds and vertex-color setup | Nodes, Compilation | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_frame.glsl` | Frame uniforms | Scene time, delta time, camera position, viewport dimensions and depth conversion | Nodes, Rendering | Inspected |
| `Engine/Rendering/Vulkan/shaders/material_template.vert` | Vertex-stage inputs | Surface UV0 initialization, zero initialization of UV1–7, custom UV replacement, and fullscreen UV initialization for PostProcess | Nodes, Textures, Output | Inspected |
| `Engine/Rendering/ShaderCompiler/src/ShaderCompiler.cpp` | Shader compilation | Stage/configuration/source cache key and recursive include-content hashing | Compilation, Optimization | Inspected |
| `Engine/Rendering/ShaderCompiler/src/ShaderCache.cpp` | SPIR-V cache | On-disk cache load and write behavior for successful compiled shaders | Compilation, Optimization | Inspected |
| `Engine/Material/Graph/src/Expressions/` | Expression descriptors | Node registration, pins and property metadata, including all 45 Math schemas | Nodes, Pins, Textures | Inspected; per-node encyclopedia pending |
| `Engine/Material/Graph/src/ExpressionBuilder.h` | Expression metadata builder | Common descriptor property helpers and sampler enum defaults | Nodes, Textures | Inspected |
| `Engine/Material/Compiler/src/Expressions/Common.cpp` | Compiler helpers | Numeric unification, scalar broadcast, finite constant folding, preshader lookup and vector concatenation | Nodes, Pins, Textures | Inspected |
| `Engine/Material/Compiler/src/Preshader.cpp` | CPU material evaluation | Evaluates uniform expressions and packs parameter and texture values into the material block; resolves collection values on each block evaluation | Parameters, Optimization | Inspected |
| `Engine/Material/Compiler/src/Expressions/Math.cpp` | Math compiler | All 45 Math node handlers, numeric operation semantics and edge behavior | Nodes, Pins | Inspected |
| `Engine/Material/Compiler/src/Expressions/TextureCoordinates.cpp` | Texture/coordinate compiler | Texture sampling, coordinates, scene depth and sampling-stage behavior | Nodes, Textures | Inspected |
| `Engine/Material/Compiler/src/Expressions/Utility.cpp` | Utility compiler | Fresnel, custom GLSL, scene textures and initial function table entries | Nodes, Functions, Troubleshooting | Inspected |
| `Engine/Material/Compiler/src/Expressions/Functions.cpp` | Function compiler | Function signatures, scoped call expansion, input binding and diagnostics | Functions, Troubleshooting | Inspected |
| `Engine/Material/Compiler/src/Expressions/Collections.cpp` | Collection compiler | Resolve exact scalar/vector names (scalar-first), register typed collection reads and report missing paths/names | Parameters, Rendering | Inspected |
| `Engine/Material/Compiler/src/Expressions/Utility.cpp` | Utility diagnostics | Custom output/input errors, scene-buffer restrictions, named reroute failures | Nodes, Error Catalog | Inspected |
| `Engine/Material/Compiler/src/Expressions/Math.cpp` | Math diagnostics | Numeric type validation, width mismatch, mask selection errors | Nodes, Pins, Error Catalog | Inspected |
| `Engine/Material/Compiler/src/Expressions/TextureCoordinates.cpp` | Texture diagnostics | Missing texture assignment, invalid texture object and SceneDepth restrictions | Nodes, Textures, Error Catalog | Inspected |
| `Engine/Material/Compiler/src/Expressions/Common.cpp` | Shared compiler diagnostics | Numeric casts, width unification, Append failures | Nodes, Pins, Error Catalog | Inspected |
| `Editor/MaterialEditors/src/MaterialGraphEditor.cpp` | Graph editor | Settings UI, save/apply, preview, Stats and dirty state | Material Editor, Properties | Inspected |
| `Editor/MaterialEditors/src/MaterialGraphModel.cpp` | Graph model | In-memory material and graph editing state | Material Editor, Graphs | Inspected |
| `Editor/panels/MaterialEditor/src/MaterialEditor.cpp` | Legacy fixed-input editor | Split preview/details UI, legacy settings and input controls, parent picker, preview and save | Material Editor, Instances | Inspected |
| `Editor/panels/MaterialEditor/src/MaterialEditModel.cpp` | Legacy material edit model | Effective values, stored texture paths, indexed overrides, parent validation and save | Material Editor, Instances | Inspected |
| `Editor/MaterialEditors/src/MaterialInstanceEditor.cpp` | Instance editor | Graph parent picker, parameter groups, override/reset controls and preview | Material Instances | Inspected |
| `Editor/MaterialEditors/src/InstanceParameters.cpp` | Instance parameter model | Root lookup, leaf-first override resolution, parent validation and parameter defaults | Material Instances | Inspected |
| `Editor/MaterialBridge/src/MaterialSceneBridge.cpp` | Graph instance runtime resolution | Resolve root graph, parameter/settings overrides, function versions and collection revisions; re-evaluate parameter blocks on collection changes | Instances, Parameters, Rendering | Inspected; bridge tests available |
| `Editor/MaterialBridge/src/MaterialGpuCompile.cpp` | Instance GPU compilation | Static-switch permutations, texture overrides, preshader blocks, GPU settings and `usesRefraction` derivation | Instances, Compilation, Blend Modes | Inspected |
| `Editor/MaterialBridge/src/MaterialGpuCompile.cpp` | Editor compilation bridge | Connects compiler and GPU compile path | Compilation, Rendering | Inspected |
| `Editor/LumaEditor/EditorScreen.cpp` | Editor integration | Python command execution, graph save/refresh, graph/legacy material creation callbacks | Python, Asset Browser, Material Creation | Inspected; worktree modified |
| `Editor/panels/ContentBrowser/src/ContentBrowser.cpp` | Asset Browser | Material, instance, texture-set, and folder creation menu actions | Material Creation, Asset Browser | Inspected; tests cover folder menu, not material creation |
| `Editor/CodeEditor/src/ScriptSystem.cpp` | Python integration | Python bootstrap, `luma.materials`, validation and command emission | Python | Inspected; committed at baseline |
| `Tests/Material/MaterialLibraryTests.cpp` | Tests | Legacy instance chains, fallbacks and versions | Instances | Inspected |
| `Tests/Material/MaterialFromTexturesTests.cpp` | Tests | Filename-token role mapping, packed maps, gloss fallback, DirectX normal flip and ignored/redundant inputs | Material Creation | Inspected |
| `Tests/Editor/ContentBrowserTests.cpp` | Tests | Content Browser menu and folder creation; no material/instance creation fixture | Material Creation, Asset Browser | Inspected |
| `Tests/Material/MaterialAssetsV4Tests.cpp` | Tests | Graph settings persistence and Scalar/Vector/Texture/StaticSwitch instance override round trips | Asset Format, Properties, Parameters | Inspected; worktree modified |
| `Tests/Material/MaterialMigrationV4Tests.cpp` | Tests | Migration fixtures, including settings copy and the Unlit base-color/emissive sum; normal strength/flip is covered but normal inversion is not | Migration | Inspected |
| `Tests/Material/ExpressionRegistryTests.cpp` | Tests | Node descriptor metadata, pixel-only flags, catalogue uniqueness | Nodes, Pins | Inspected |
| `Tests/Material/GraphTests.cpp` | Tests | Output ownership, node IDs, link replacement/additional links, cycle detection, comments and PropertyValue conversions | Graph Architecture | Inspected; `[graph]` selection passed (937 assertions across 16 cases) |
| `Tests/Material/ExpressionCompileTests.cpp` | Tests | Registered expression compilation, output types and frequency; SceneTexture default ID in PostProcess | Nodes, Compilation, Compatibility | Inspected |
| `Tests/Asset/TextureColorSpaceTests.cpp` | Tests | Token-based sRGB inference, metadata precedence and parameter-view selection | Textures | Inspected |
| `Tests/Asset/Import/FactoryTests.cpp` | Tests | PSD-to-PNG and max-size texture import cases | Textures, Error Catalog | Inspected |
| `Tests/Editor/MaterialSceneBridgeTests.cpp` | Tests | Runtime texture color-view selection, collection revision refresh without recompilation and file-change re-upload | Textures, Instances, Parameters | Inspected |
| `Tests/Material/CompilerCoreTests.cpp` | Tests | Stage validation, cycles and compiler output diagnostics | Compilation, Nodes | Inspected |
| `Tests/Material/CompileCoverageTests.cpp` | Tests | Registered expression compilation across Surface/Opaque, Surface/Masked, Surface/Translucent and PostProcess pass variants | Nodes, Compilation, Compatibility | Inspected; `[compiler][coverage]` passed (1,775 assertions) |
| `Tests/Material/FunctionCompileTests.cpp` | Tests | Function signatures, bindings, recursion, previews and collections | Functions, Parameters | Inspected |
| `Tests/Material/PreshaderTests.cpp` | Tests | CPU evaluation of uniform expressions, texture binding slots and static-switch permutation keys | Parameters, Optimization | Inspected |
| `Tests/Rendering/MaterialRenderTests.cpp` | Tests | Vulkan material output, translucency sorting/refraction, SceneTexture PostProcessInput0 and post-process behavior | Rendering, Nodes, Compatibility | Inspected; `[vulkan][render]` passed (193 assertions across 17 cases) |
| `Tests/CodeEditor/CodeEditorTests.cpp` | Tests | Python API settings validation and payload | Python | Inspected; committed at baseline |

## How to use this index

Start from the data model header for a representation, then follow its
serializer, library call site, editor consumer, compiler consumer, renderer
consumer, and tests. A declaration is not evidence that the whole path is
implemented. Add files only after inspection, and identify whether the
documented evidence is source-only or test-backed.

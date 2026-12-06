---
title: Material Optimization
description: Practical cost checks tied to current graph compiler and Vulkan renderer behavior.
slug: /materials/optimization
category: Materials
sidebar_position: 18
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Optimization

## Measure the relevant stage

The Material Graph Editor's Stats panel reports generated pixel/vertex
statement counts, parameter count and texture-slot count. These are useful
structural indicators, not GPU instruction counts, bandwidth estimates or
frame-time measurements. Confirm runtime cost with a representative scene and
GPU profiling tools.

## Reduce unnecessary work

* Remove nodes and texture samples that do not contribute to an output.
* Avoid expensive coordinate or procedural expressions when a baked texture
  is sufficient.
* Keep material parameter and texture counts appropriate to the shader
  layout; unique parameters can affect binding/resource preparation.
* Use Opaque or Masked where visually correct rather than translucent
  blending; translucent surfaces take the forward path and have sorting and
  overdraw considerations.
* Avoid refraction unless needed; the path requires an opaque scene-colour
  copy and explicit sampling/compositing.
* Use the simplest shading model that matches the material.
* Keep World Position Offset computation bounded and validate its cost in
  vertex-heavy scenes.

## Separate shader work from parameter data

The translator starts from Material Output and compiles active output
dependencies into vertex and pixel bodies. A disconnected expression does
not add its normal work to those bodies, although the translator still scans
the graph for cycles before emission. Prefer deleting dead subgraphs for
maintainability, not because every disconnected node necessarily becomes a
runtime instruction.

Scalar and vector parameters, plus supported uniform expressions built from
them, can be evaluated by the CPU preshader into a parameter block. The
`[compiler][preshader]` tests demonstrate a scalar multiply with an empty
pixel body and show an override changing its evaluated block value. For
continuous variation, use ordinary parameter values instead of adding many
static branches.

Static switches are different: their selected values form a permutation key,
and the translator compiles the chosen branch into shader source. Use them
for structural options that justify separate shader variants, not for values
that change frequently. A value change in an ordinary scalar/vector
parameter can update the parameter block without changing that expression's
generated source; changing a static switch can require a different compiled
variant.

TextureSample exposes several outputs from a memoized RGBA sample within its
compilation scope. Connecting RGB and a channel output from the same node is
not equivalent to authoring two independent sample nodes. The texture and
sampler layout still has resource and binding costs; verify the editor's
texture-slot count and profile the actual GPU workload.

## Interpret editor statistics carefully

The Stats panel's vertex and pixel statement values are newline counts of
the translator's generated material bodies. The label describes the base
pass shader; these values are not a SPIR-V instruction count and do not
include a complete accounting of pass templates, shared helper functions,
driver lowering or GPU execution. Parameter and texture-sampler counts are
layout sizes, not time or bandwidth measurements. Compare the same material
settings and build when using these values to find structural changes.

## Batch and resource considerations

Material pipeline variants are selected by material/pass configuration.
Different domains, blend modes and shading models can require different
pipelines. Texture bindings also depend on resource loading and GPU upload.
The current inspected cube-texture flush fallback means cube sampling should
not be assumed functional on that path.

Translucent-family materials use the forward path and are sorted back-to-front
per instance. Intersecting surfaces and intra-mesh section order are not
solved by that sort, and transparent overlap increases fragment work. When
any drawable forward material uses refraction, the renderer copies the
opaque scene color once before the translucency pass; refracting fragments
sample that snapshot rather than the results of earlier translucent draws.
Treat this as a pass-level cost, not one scene copy per material or per
refracting fragment.

## Cache boundaries

The shader compiler cache key includes generated source and recursively
included shader content, with successful SPIR-V cached on disk. This is
separate from Vulkan pipeline caches, material-handle caches, asset caches and
in-memory compilation state. Clearing one cache is not guaranteed to clear
the others.

The shader-cache key also distinguishes shader stage and compilation
configuration. Editing an included material GLSL helper changes the recursive
include hash and invalidates affected shader entries even if the graph is
unchanged. Conversely, changing only a CPU-evaluated parameter value does not
by itself change the generated GLSL source. A cache hit or stable shader key
is not evidence that the final GPU pipeline is valid or that the material
renders correctly.

## Optimization workflow

1. Capture a baseline in a representative scene.
2. Check material Stats and identify unnecessary graph work/resources.
3. Change one structural factor at a time.
4. Recompile, then measure GPU time and visual result.
5. Reopen the project and verify serialized settings/parameters remain intact.
6. Record device, resolution, pass, scene and build configuration with the
   result.

No benchmark numbers are claimed here. The project-specific profiling
workflow, hardware matrix and performance regression thresholds remain to be
documented.

## Source references

* `Editor/MaterialEditors/src/MaterialGraphEditor.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/Preshader.cpp`
* `Editor/MaterialBridge/src/MaterialGpuCompile.cpp`
* `Engine/Rendering/ShaderCompiler/src/ShaderCompiler.cpp`
* `Engine/Rendering/ShaderCompiler/src/ShaderCache.cpp`
* `Engine/Rendering/Vulkan/src/VulkanDeferredRenderer.cpp`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Material/src/`
* `Tests/Material/PreshaderTests.cpp`

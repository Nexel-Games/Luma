---
title: Advanced Material Techniques
description: Source-grounded guidance for refraction, world offset, depth and graph composition.
slug: /materials/advanced
category: Materials
sidebar_position: 17
audience:
  - Developers
  - Technical Artists
  - Rendering Engineers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Advanced Material Techniques

## Refraction and translucent surfaces

Refraction is a setting on the graph material, not a graph node by itself. It
selects the refraction method used by the forward shader. The inspected
renderer copies the opaque scene colour for use by translucent refraction;
therefore refraction does not refract through the final composited output of
all other translucent surfaces.

Use a Translucent-family blend mode and confirm the setting is supported by
the selected shader path. See
[Blend Modes](../11_BlendModes/MaterialBlendModes.md) and
[Material Properties](../05_MaterialProperties/MaterialPropertiesReference.md).
Do not assume that changing Refraction alone makes an Opaque material
translucent.

## Scene Depth and depth offset

Scene Depth expressions read renderer-provided depth data and have
domain/blend restrictions. PixelDepthOffset is translated as an output
effect, but its exact impact depends on the active pass and shader assembly.
Verify that the output pin is enabled and inspect generated diagnostics.
Never interpret a translator acceptance as proof that a pass changes the
depth buffer as expected.

## World Position Offset

WorldPositionOffset is a Material Output input intended to affect vertex
position. It is stage-sensitive: the relevant expression subtree must be
available to the vertex pass. Use inexpensive, deterministic expressions for
large meshes, and verify deformed shadows and depth/selection passes rather
than judging only the visible surface.

## Custom UVs

Custom UV output fields can supply transformed coordinates to downstream
material stages. Which slots are compiled and consumed depends on the
material compiler and generated shader. Connect and test the required custom
UV output explicitly; a populated field in the graph model does not prove a
texture sample uses it.

## Post-process composition

PostProcess uses a fullscreen triangle and reads the current chain input from
Post Process Input 0. EmissiveColor is the result colour, composited against
that input by the post-process volume weight. Location and priority choose
when the effect runs. A post-process graph is not a mesh surface material.

## Graph composition and validation

The editor validates type compatibility and cycles when users create links.
The low-level Graph::Connect path itself checks node existence and
self-links, but not every graph invariant. Python and deserialized graph
construction should therefore validate pins/types/cycles or rely on compiler
diagnostics rather than treating a successful connection call as full graph
validation.

## Source references

* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Engine/Rendering/Vulkan/shaders/material_forward.frag`
* `Engine/Rendering/Vulkan/shaders/material_postprocess.frag`
* `Engine/Material/Graph/`
* `Editor/GraphEditor/`

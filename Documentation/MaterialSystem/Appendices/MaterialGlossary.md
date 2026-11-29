---
title: Material System Glossary
description: Terms used in Luma's material asset, graph, compiler and renderer documentation.
slug: /materials/glossary
category: Materials
sidebar_position: 40
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a"
last_verified: 2026-11-27
---

# Material System Glossary

| Term | Definition |
| --- | --- |
| Asset path | Project-level identifier used by asset libraries and graph references. It is distinct from an operating-system file path. |
| Blend mode | Setting that determines surface pass family and compositing behavior. |
| Chunk | Translator's intermediate representation of a graph value and its emitted shader expression. |
| Compiler diagnostic | Error or warning produced while translating a graph or compiling generated shader code. |
| Domain | Selects the broad material execution context, currently Surface or PostProcess. |
| Expression | A graph node that computes a value, accesses data or provides a material output. |
| Expression descriptor | Registry metadata for an expression's pins, properties, stages and display/category information. |
| Fixed-input material | Earlier `Material` representation with named/fixed inputs rather than a serialized node graph. |
| Graph material | `GraphMaterial` asset containing settings and a node graph. |
| Graph material instance | Graph-era instance asset referencing a graph material and its overrides. |
| GBuffer | Renderer buffers holding surface data for deferred lighting. |
| Link | Directed graph edge connecting one node output pin to another node input pin. |
| Material instance | In the legacy format, a `MaterialInstance` with a parent and fixed-input/settings overrides. |
| Material Output | Terminal graph node whose pins map the graph's computed values into material semantics. |
| Parameter | Named material value exposed for configuration or instance override. |
| Pin | Typed input or output slot on an expression node. |
| Post Process Input 0 | Current image passed into the fullscreen post-process material chain. |
| Shader pass | Generated shader/pipeline role such as GBuffer, forward, depth-only or post-process. |
| Static parameter | Compile-time choice that can affect generated shader permutations, distinct from an ordinary runtime scalar. |
| Translator | Graph compiler component that resolves used expressions, emits shader chunks and diagnostics. |
| Virtual texture/asset path | Engine-facing asset identifier; not necessarily a direct filesystem path. |

Names and runtime semantics are tied to the source snapshot documented in the
[README](../README.md). See the
[Source Index](MaterialSourceIndex.md) for implementation entry points.

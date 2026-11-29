---
title: Luma Engine Material System
description: Source-grounded technical documentation for Luma's material assets, graphs, editor and renderer.
slug: /materials
category: Materials
sidebar_position: 1
audience:
  - Developers
  - Technical Artists
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Luma Engine Material System

This documentation describes the implementation found in the repository
snapshot identified above. It is an engineering reference, not a promise that
every feature commonly found in other engines is present in Luma.

## Status and source baseline

The source baseline is branch `dev`, commit
`3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a`. At the start of this investigation
the worktree was not clean. Several material, graph, renderer, and editor source
files have modifications not represented by that commit. Findings that depend
on such files describe the checked-out working tree and are marked accordingly;
they must not be attributed to the commit alone.

This first documentation increment records verified architecture and
implementation boundaries. It does not claim that the full documentation
initiative, node encyclopedia, or requested 17,000-line target is complete.
Uninvestigated areas are tracked in the research ledger and coverage matrix.

## Navigation

| Topic | Document |
| --- | --- |
| Beginner orientation and lifecycle | [Material System Overview](01_Introduction/MaterialSystemOverview.md) |
| Data model, ownership, loading, saving | [Material System Architecture](02_Architecture/MaterialSystemArchitecture.md) |
| Material Editor workflow | [Material Editor Guide](03_MaterialEditor/MaterialEditorGuide.md) |
| Create graph and texture-generated materials | [Creating Materials](04_MaterialCreation/CreatingMaterials.md) |
| Graph data model and traversal | [Material Graph Architecture](06_MaterialGraphs/MaterialGraphArchitecture.md) |
| Pin types and connections | [Material Pin Reference](07_Pins/MaterialPinReference.md) |
| Registered nodes and compiler coverage | [Material Node Reference](08_Nodes/MaterialNodeReference.md) |
| Material Output pins | [Material Output Reference](09_MaterialOutput/MaterialOutputReference.md) |
| Native material settings | [Material Properties Reference](05_MaterialProperties/MaterialPropertiesReference.md) |
| Domains, blend modes and shading | [Material Domains](10_MaterialDomains/MaterialDomains.md), [Blend Modes](11_BlendModes/MaterialBlendModes.md), [Shading Models](12_ShadingModels/MaterialShadingModels.md) |
| Texture sampling and coordinates | [Material Textures](13_Textures/MaterialTextures.md) |
| BRDF inputs and lighting | [Physically Based Rendering](14_PBR/PhysicallyBasedRendering.md) |
| Named values and reusable graphs | [Parameters](15_Parameters/MaterialParameters.md), [Functions](16_Functions/MaterialFunctions.md) |
| Refraction, depth and graph composition | [Advanced Techniques](17_Advanced/AdvancedMaterialTechniques.md) |
| Performance and measurement | [Material Optimization](18_Optimization/MaterialOptimization.md) |
| Python material generation | [Python Material Generation](19_Python/PythonMaterialGeneration.md) |
| Shader compilation | [Material Shader Compilation](20_Compilation/MaterialShaderCompilation.md) |
| Rendering integration | [Material Rendering Integration](21_Rendering/MaterialRenderingIntegration.md) |
| Starter recipes | [Material Tutorials](22_Tutorials/MaterialTutorials.md) |
| Troubleshooting | [Material Troubleshooting](23_Troubleshooting/MaterialTroubleshooting.md) |
| Current graph-era asset schemas | [Material Asset Format](Appendices/MaterialAssetFormat.md) |
| Legacy-to-graph conversion behavior | [Material Migration Notes](Appendices/MaterialMigration.md) |
| Setting and pass eligibility | [Compatibility Matrix](Appendices/MaterialCompatibilityMatrix.md) |
| Known diagnostics | [Error Catalog](Appendices/MaterialErrorCatalog.md) |
| Terminology | [Glossary](Appendices/MaterialGlossary.md) |
| Earlier Python generator guide | [Python Material Generation](../../docs/PYTHON_MATERIAL_GENERATION.md) |
| Investigation evidence and open questions | [Research Ledger](Appendices/MaterialResearchLedger.md) |
| Source navigation | [Material Source Index](Appendices/MaterialSourceIndex.md) |
| Coverage and known incompleteness | [Documentation Coverage](Appendices/MaterialDocumentationCoverage.md) |
| Planned screenshots and diagrams | [Image Manifest](Visuals/ImageManifest.md) |
| Screenshot collection instructions | [Screenshot Capture Guide](Visuals/ScreenshotCaptureGuide.md) |

## Evidence labels

* **Verified** — the behavior was inspected in source and has a matching
  executable test or successful execution in the inspected checkout.
* **Source confirmed** — the implementation was inspected, but an independent
  execution test was not performed for this documentation pass.
* **Partial** — some of the path exists, but an end-to-end feature is absent or
  has a documented restriction.
* **Experimental** — exposed for testing and not asserted to be stable.
* **Unsupported** — the inspected implementation does not provide the feature
  in the documented path.
* **Unverified** — available evidence is insufficient to state the behavior.

The label applies only to the scope written beside it. A registered enum,
descriptor, editor control, or serializer field is not by itself proof that a
feature reaches the GPU or works end to end.

## Completion status

The collection has expanded to cover the major requested topic areas, but is
still an in-progress source reference. The node article is not yet a complete
per-node encyclopedia, the tutorial file contains starter recipes that have
not been executed end-to-end, visual captures remain pending, and the
requested 17,000 substantive-line target has not been reached. See the
[coverage matrix](Appendices/MaterialDocumentationCoverage.md) for audited
counts and remaining work.

## Important model distinction

The repository contains two material representations:

1. The earlier fixed-input `Material` and `MaterialInstance` model, whose
   inputs are constants or texture-backed recipes.
2. The graph-based `GraphMaterial`, `GraphMaterialInstance`, material
   functions, and parameter collections used by the node-graph editor and
   compiler.

They share `.lmat` and `.lmatinst` extensions across format generations. Asset
extension alone does not identify which representation is in use; the JSON
`version` and `type` fields, library loading path, and migration logic matter.
See [Material Asset Format](Appendices/MaterialAssetFormat.md).

## Visuals

Visual placeholders use unique identifiers. Until a capture exists, a
placeholder is a capture specification, not an image and not evidence that the
pictured behavior has been tested. The central registry is
[Image Manifest](Visuals/ImageManifest.md).

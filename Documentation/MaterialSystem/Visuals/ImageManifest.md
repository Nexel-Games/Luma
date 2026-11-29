---
title: Material Documentation Image Manifest
description: Central registry for planned diagrams, screenshots and material comparisons.
slug: /materials/visuals/manifest
category: Materials
sidebar_position: 37
audience:
  - Documentation Engineers
  - Visual Documentation Contributors
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a"
last_verified: 2026-11-27
---

# Image Manifest

Every `LUMA_VISUAL` block in this documentation set must have one unique
manifest row. The listed images are capture specifications, not completed
screenshots.

| Visual ID | Document | Section | Type | Filename | Description | Status |
| --- | --- | --- | --- | --- | --- | --- |
| MAT-LIFECYCLE-001 | `01_Introduction/MaterialSystemOverview.md` | Lifecycle | Diagram | `Visuals/Diagrams/MAT-LIFECYCLE-001.svg` | Material asset to graph compilation and renderer stages with verification boundaries | Source-derived SVG created; review pending |
| MAT-ARCH-001 | `02_Architecture/MaterialSystemArchitecture.md` | Ownership | Diagram | `Visuals/Diagrams/MAT-ARCH-001.svg` | Legacy and graph-era data types, caches, resolvers and serializers | Source-derived SVG created; review pending |
| MAT-PROPERTIES-001 | `05_MaterialProperties/MaterialPropertiesReference.md` | Settings UI | Screenshot | `Visuals/Screenshots/MAT-PROPERTIES-001.webp` | Surface/Translucent and PostProcess settings panels | Required; spec only |
| MAT-INSTANCE-INHERIT-001 | `16_Instances/MaterialInstances.md` | Parent resolution | Diagram | `Visuals/Diagrams/MAT-INSTANCE-INHERIT-001.svg` | Legacy override precedence and graph leaf-first resolution, depth bound and fallback | Source-derived SVG updated; review pending |

## Registration rules

1. Use a unique `MAT-*` ID; do not reuse retired identifiers.
2. Every visual block must include filename, detailed capture instructions,
   annotations, alt text, caption, documentation location, and capture status.
3. Captures must use isolated or approved project assets. Do not overwrite
   user assets to prepare documentation.
4. Mark an image reviewed only after the file exists and has been checked.
   Keep screenshot captures pending until a real editor screenshot is
   available; source-derived SVGs must be labelled as diagrams, not screenshots.
5. Never fabricate a screenshot. For behavior not verified in the engine, use
   a diagram labelled as a source-derived specification.

## Planned additional categories

The assignment calls for editor screenshots, graphs, parameter and blend
comparisons, error states, material previews, and architecture diagrams. Those
visuals are not yet catalogued. Add them as documents are completed, rather
than inserting vague placeholders in advance.

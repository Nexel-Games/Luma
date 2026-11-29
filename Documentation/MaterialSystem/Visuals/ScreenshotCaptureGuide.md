---
title: Material Documentation Screenshot Capture Guide
description: Repeatable capture requirements for verified Luma material workflows.
slug: /materials/visuals/capture-guide
category: Materials
sidebar_position: 38
audience:
  - Documentation Engineers
  - Visual Documentation Contributors
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a"
last_verified: 2026-11-27
---

# Screenshot Capture Guide

## Before capture

1. Use a disposable documentation project or an approved sample project.
2. Record the editor build, repository commit, graphics backend, display scale,
   and project used for each capture.
3. Do not overwrite materials or other assets in a user project.
4. Confirm the depicted control or result is present in the current build.
5. Prefer deterministic example assets and lighting; record their paths.
6. Capture clean application screenshots. Do not create mock UI or imply that
   an unimplemented feature is functional.

## Capture procedure

For each manifest entry:

1. Read the corresponding `LUMA_VISUAL` block.
2. Follow its required material, project, viewport and selection instructions.
3. Ensure labels and values are legible at the final publication size.
4. Capture the full state before adding annotations.
5. Add only the listed annotations; do not cover diagnostic messages or values.
6. Export to the exact manifest filename and check that the relative Markdown
   image link resolves.
7. Update the manifest status and record capture date, build and reviewer.

## Required metadata

Capture records should contain visual ID, date, branch/commit, editor build
configuration, project, asset path, editor state, viewport configuration,
capture source, annotation list, alt text, reviewer and status. Include GPU and
resolution metadata for visuals used to support rendering or performance
claims.

## Screenshot categories

No capture should be made until the matching workflow is documented and
verified. The planned categories include:

* Material Editor overview, toolbar, graph, details, stats and preview.
* Material Instance Editor and each override kind.
* Content Browser creation/open/assignment workflows.
* Code Editor script, Python output, invalid settings and save diagnostics.
* Representative compile failures and exact error output.
* Texture color-space and normal-map comparison scenes.
* Blend mode and shading-model comparisons.

Use the [Image Manifest](ImageManifest.md) as the current authoritative list.

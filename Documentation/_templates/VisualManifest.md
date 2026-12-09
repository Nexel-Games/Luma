---
title: <Feature> Visual Manifest
description: Central registry for planned diagrams and real screenshots.
slug: /<feature>/visuals/manifest
category: <Category>
sidebar_position: <number>
audience:
  - Documentation Engineers
status: in-progress
engine_version: "current working tree"
last_verified: YYYY-MM-DD
---

# <Feature> Visual Manifest

Mark every uncollected visual as pending. A placeholder is not an image and
not evidence that the pictured behavior works.

| Visual ID | Document | Type | Filename | Capture request | Status |
| --- | --- | --- | --- | --- | --- |
| `<PREFIX>-001` | [<Topic>](../<Folder>/<Page>.md) | Screenshot | `Screenshots/<ID>.png` | Describe the exact state and evidence required. | Required; capture pending |

## Registration rules

1. Use unique IDs and one manifest row per visual.
2. Link the visual from its topic page.
3. Capture real editor/runtime UI; never fabricate screenshots.
4. Record build, environment and actual result before marking reviewed.

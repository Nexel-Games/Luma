---
title: Input System Screenshot Capture Guide
description: Instructions for collecting real Input editor and runtime screenshots.
slug: /input/visuals/capture-guide
category: Input
sidebar_position: 20
audience:
  - Documentation Engineers
  - Visual Documentation Contributors
status: in-progress
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Screenshot Capture Guide

This is a capture plan only. No UI was operated and no screenshot was created
as part of the source-documentation pass.

## Before capture

1. Use a disposable project and an asset without personal paths or unrelated
   user data.
2. Record editor/runtime build, operating system, asset path relative to the
   project and connected hardware.
3. Use readable dimensions and include enough surrounding UI to identify the
   panel and selected item.
4. Save PNGs under `Visuals/Screenshots/`, retaining the manifest ID in each
   filename.
5. Never use a mock, recreated panel or source-code image as proof of working
   UI/runtime behavior.

## Capture cautions

- Editor captures document visible authoring only; they do not prove play-mode
  behavior.
- `IS-ED-03` should show keyboard/mouse listening only under current source.
  A Gamepad picker option is not a connected gamepad.
- `IS-ED-04` is scheme metadata; scene Play does not currently select or apply
  it.
- `IS-SC-01` must not imply that `defaultControlScheme`, `globalMaps` or
  `deviceAssignmentMode` are active runtime settings.
- `IS-PLAY-01` must be a real Play session showing the hardware, asset/map,
  action, player index and observed XGraph result.
- Do not capture a live debugger until the editor exposes the panel and
  initializes its evaluator.

## After capture

Add alt text and a relative image link to the topic page. Update the
[manifest](ScreenshotManifest.md) with date/build and what was actually
verified. If a workflow fails, record the failure and leave its image marked
pending rather than implying success.

---
title: Input System Screenshot Manifest
description: Central registry for planned Input System diagrams and screenshots.
slug: /input/visuals/manifest
category: Input
sidebar_position: 19
audience:
  - Documentation Engineers
  - Visual Documentation Contributors
status: in-progress
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Screenshot Manifest

No screenshots have been captured for this guide. Each entry is a pending
capture specification, not an image or verified workflow.

| Visual ID | Document | Type | Filename | Capture request | Status |
| --- | --- | --- | --- | --- | --- |
| `IS-OVERVIEW-01` | [Overview](../01_Introduction/InputSystemOverview.md) | Diagram | `Diagrams/IS-OVERVIEW-01.svg` | Source-derived lifecycle: asset → scene component → devices → instance → XGraph, with raw input separate. | Pending review; not created |
| `IS-ED-01` | [Editor](../03_InputMappingEditor/InputMappingEditorGuide.md) | Screenshot | `Screenshots/IS-ED-01-input-mapping-editor.png` | Maps/schemes, actions/bindings, properties and save status. | Required; capture pending |
| `IS-ED-02` | [Editor](../03_InputMappingEditor/InputMappingEditorGuide.md) | Screenshot | `Screenshots/IS-ED-02-action-properties.png` | Selected action type/value type and options. | Required; capture pending |
| `IS-ED-03` | [Rebinding](../11_Rebinding/BindingRebinding.md) | Screenshot | `Screenshots/IS-ED-03-binding-rebind.png` | Keyboard/mouse picker and listening/cancel states. | Required; capture pending |
| `IS-ED-04` | [Editor](../03_InputMappingEditor/InputMappingEditorGuide.md) | Screenshot | `Screenshots/IS-ED-04-control-scheme.png` | Scheme name, group and required/optional devices. | Required; authoring-only caption |
| `IS-SC-01` | [Asset Authoring](../04_ActionAssets/InputAssetAuthoring.md) | Screenshot | `Screenshots/IS-SC-01-input-component.png` | Scene Input component with asset/map/player settings. | Required; capture pending |
| `IS-COMP-01` | [Composites](../08_Composites/CompositeReference.md) | Screenshot | `Screenshots/IS-COMP-01-2d-composite.png` | 2D Vector parent and child control paths. | Required; capture pending |
| `IS-PLAY-01` | [Quick Start](../15_Tutorials/InputQuickStart.md) | Screenshot | `Screenshots/IS-PLAY-01-action-in-play.png` | Actual Play session where a `.linput` action reaches an XGraph query. | Required; runtime proof pending |

There is intentionally no debugger screenshot entry: the source helper is not
called by the visible editor draw path.

## Registration rules

1. Use a unique `IS-*` ID; do not reuse retired identifiers.
2. Add every visual to the manifest and link it from its topic.
3. Treat placeholders as specifications, not images or evidence.
4. Capture only real editor/runtime UI; never fabricate a screenshot.
5. Record build, device, project/asset and actual verification result before
   marking a capture reviewed.
6. Follow the [Screenshot Capture Guide](ScreenshotCaptureGuide.md).

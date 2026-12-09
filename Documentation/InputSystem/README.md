---
title: Luma Engine Input System
description: Source-grounded documentation for input assets, editor authoring, runtime evaluation and integration.
slug: /input
category: Input
sidebar_position: 1
audience:
  - Developers
  - Gameplay Programmers
  - Technical Designers
status: in-progress
engine_version: "current working tree; see topic evidence and verification notes"
last_verified: 2026-12-09
---

# Luma Engine Input System

This collection describes the Input System as implemented in the current
repository: `.linput` action assets, devices and controls, the Input Mapping
Editor, action evaluation, scene integration and selected XGraph consumers.
It is a source-grounded engineering guide, not a claim that every authored
field or API is connected to gameplay.

## Status and source baseline

**Overall maturity: Partial.** `.linput` assets are evaluated in Play in
Editor and standalone through `InputSceneSystem`. The integrated device feed
currently samples keyboard and mouse only. Gamepad layouts, picker entries and
template bindings exist, but no gamepad hardware polling is connected to that
feed. Control-scheme selection, context stacking, player/device pairing and
binding-override persistence are lower-level APIs rather than complete
project workflows. No clean-project or packaged-runtime parity walkthrough is
claimed.

The source and focused Input test targets were inspected on 2026-12-09. The
three dedicated CTest targets passed; see the [coverage appendix](Appendices/InputDocumentationCoverage.md)
for exact scope and remaining evidence. A passing unit suite is not an
end-to-end feature sign-off.

## Navigation

| Topic | Document |
| --- | --- |
| Concepts, maturity and lifecycle | [Input System Overview](01_Introduction/InputSystemOverview.md) |
| Modules, data flow and legacy path | [Input System Architecture](02_Architecture/InputSystemArchitecture.md) |
| Visible editor panels and commands | [Input Mapping Editor](03_InputMappingEditor/InputMappingEditorGuide.md) |
| Asset templates and scene component | [Asset Authoring](04_ActionAssets/InputAssetAuthoring.md) |
| Map lifecycle, action state and reading values | [Runtime Input](05_Runtime/RuntimeInput.md) |
| Path syntax, controls and device coverage | [Control Paths and Devices](06_Controls/ControlPathsAndDevices.md) |
| Action types, phases and evaluation order | [Action Evaluation](07_Evaluation/ActionEvaluation.md) |
| Built-in composite reference | [Composites](08_Composites/CompositeReference.md) |
| Built-in processor reference | [Processors](09_Processors/ProcessorReference.md) |
| Built-in interaction reference | [Interactions](10_Interactions/InteractionReference.md) |
| Editor listening and runtime overrides | [Rebinding](11_Rebinding/BindingRebinding.md) |
| Context stack and player APIs | [Contexts and Players](12_ContextsAndPlayers/InputContextsAndPlayers.md) |
| Action lookup from XGraph | [XGraph Input](13_XGraphIntegration/XGraphInput.md) |
| Common failure checks | [Troubleshooting](14_Troubleshooting/InputTroubleshooting.md) |
| Source-grounded first-use sequence | [Quick Start](15_Tutorials/InputQuickStart.md) |
| JSON fields and version handling | [Asset Format](Appendices/InputAssetFormat.md) |
| Source navigation | [Source Index](Appendices/InputSourceIndex.md) |
| Coverage and test evidence | [Documentation Coverage](Appendices/InputDocumentationCoverage.md) |
| Planned screenshots | [Screenshot Manifest](Visuals/ScreenshotManifest.md) |
| Capture instructions | [Screenshot Capture Guide](Visuals/ScreenshotCaptureGuide.md) |

## Evidence labels

- **Verified** — source behavior and a matching test or successful execution
  were checked in this pass.
- **Source confirmed** — implementation was inspected, but no independent
  end-to-end execution was performed for the documented behavior.
- **Partial** — some of the path exists, but an integration boundary or
  documented restriction remains.
- **Unsupported** — the inspected implementation does not provide the feature
  in the documented path.
- **Unverified** — available evidence is insufficient to claim the behavior.

A UI control, serialized property, registered type, template binding or
standalone API is not by itself proof that a feature reaches the scene runtime.

## Important distinction

Two input paths coexist. `InputState` plus `KeyActionMap::Default()` feeds
legacy/raw keyboard and mouse consumers such as the built-in
`ControllerSystem`. The `.linput` path creates an `InputInstance` per scene
player and publishes action values for selected XGraph queries. See
[Architecture](02_Architecture/InputSystemArchitecture.md) and
[Runtime Input](05_Runtime/RuntimeInput.md) before choosing a workflow.

## Visuals

Screenshot placeholders are capture specifications, not images or evidence.
Every planned capture has a unique ID and status in the
[Screenshot Manifest](Visuals/ScreenshotManifest.md). No screenshots have
been captured for this guide.

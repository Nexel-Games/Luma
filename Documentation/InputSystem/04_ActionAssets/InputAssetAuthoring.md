---
title: Input Asset Authoring
description: Input templates, action-asset setup and scene component configuration.
slug: /input/asset-authoring
category: Input
sidebar_position: 4
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Asset Authoring

## Templates

`BuildTemplate` currently provides:

| Template | Maps and actions |
| --- | --- |
| `Empty` | No maps or actions. |
| `BasicPlayer` | `Player`: `Move`, `Look`, `Jump`, `Sprint`, `Crouch`, `Interact`. |
| `Vehicle` | `Vehicle`: `Steering`, `Accelerate`, `Brake`, `Handbrake`, `Exit`. |
| `UI` | `UI`: `Navigate`, `Submit`, `Cancel`, `Point`, `Click`, `Scroll`. |
| `Combined` | `Player`, `Vehicle`, `UI` and `Global` maps. |

Non-empty templates add Keyboard/Mouse (`KBM`) and Gamepad schemes, and include
gamepad binding rows. These demonstrate the asset data model only. The current
scene runtime samples keyboard/mouse, activates one startup map, and does not
automatically enable `Combined`'s `Global` map.

## Create an asset in the editor

Use the editor's **New Input Action Asset** command to create a Basic Player
asset. For other templates, use the relevant asset/template API or create
another asset through a supported authoring path. The editor's visible create
command is not a template picker.

## Add an Input component

Add an Input component to the entity that should own player input and set its
`.linput` reference. The scene system consumes these fields:

| Component field | Runtime use |
| --- | --- |
| `inputAsset` | Resolve and load the asset. |
| `inputEnabled` | Skip component when false. |
| `autoEnableInput` | Enable the configured/default map at Play begin. |
| `defaultActionMap` | If non-empty, enable the named map; an invalid name does not fall back. |
| `playerIndex` | Register this instance in the active-player lookup. |

These are serialized but not applied by the inspected scene system:

- `defaultControlScheme`
- `globalMaps`
- `deviceAssignmentMode`

The action asset's default map is used when `defaultActionMap` is empty. The
first asset map is a final fallback only when the asset has no valid default.
If a non-empty component map name is invalid, no map is enabled.

> **Screenshot pending — IS-SC-01:** capture a scene entity's Input component
> with asset, map and player settings visible. Do not present unused fields as
> active runtime settings.

## Naming and map setup

The active-input facade queries by action name rather than map/action pair.
Prefer unique action names across simultaneously enabled maps. If duplicate
names exist, the first matching enabled map in asset order wins.

Use `KBM` or `Gamepad` groups to organize authored bindings only. The
`InputSceneSystem` does not apply binding-group filtering.

## Related topics

- [Input Mapping Editor](../03_InputMappingEditor/InputMappingEditorGuide.md)
- [Runtime Input](../05_Runtime/RuntimeInput.md)
- [Asset Format](../Appendices/InputAssetFormat.md)

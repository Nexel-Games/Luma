---
title: Input Mapping Editor Guide
description: Source-verified panels, commands and input binding authoring in the editor.
slug: /input/editor
category: Input
sidebar_position: 3
audience:
  - Developers
  - Technical Designers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Mapping Editor Guide

This page describes the checked-in editor UI. It distinguishes visible
authoring controls from helper code that is not currently connected to the
visible editor.

## Open and create assets

The editor can open an existing `.linput` file. Its **New Input Action Asset**
command creates `NewInputActions.linput` (with a numeric suffix if needed)
from the **Basic Player** template, scans the asset registry and opens the new
file. Other templates are available to the template API; the inspected
editor-create command specifically selects Basic Player.

The toolbar provides Save, Undo and Redo and displays saved/unsaved status.
Closing an editor with unsaved changes uses a save confirmation flow.

> **Screenshot pending — IS-ED-01:** capture the editor's maps/schemes,
> actions/bindings, properties and save status in a disposable project.

## Maps and schemes panel

The left panel switches between Maps and Schemes.

Map controls include search, add, selection, a context menu for setting the
default/duplicating/deleting, and drag-reordering. The selected default map is
marked with an asterisk.

The Schemes tab supports creation, selection, search, rename, duplicate and
delete. A scheme has a binding-group name plus required/optional device
entries. These are authoring data; the current scene system does not select a
scheme at runtime.

> **Screenshot pending — IS-ED-04:** capture an authored scheme with its
> binding group and device requirements. Caption it as authoring-only.

## Actions and bindings panel

With a map selected, the center panel searches and creates actions. Action
rows can be collapsed, duplicated and deleted. The visible editor does not
provide an action reorder control in the inspected implementation.

An action can have `Button`, `Value` or `PassThrough` type and `Bool`, `Float`,
`Vector2` or `Vector3` value type. It also exposes **Enabled by Default**,
**Initial State Check**, interaction list and processor list.

The action's plus menu creates a direct binding, a 2D Vector composite or a
Modifier composite. Binding rows support duplicate, copy, paste and delete
through their context menu.

> **Screenshot pending — IS-ED-02:** capture a selected action with its type,
> value type, enabled/initial-state options and feature lists visible.

## Binding properties

Selecting a direct binding or composite part exposes label, binding group,
enabled checkbox, path editing, device filter, searchable control picker,
conflict warning, and binding-level interactions/processors. Invalid or
unknown/incompatible paths display a warning.

The picker creates its choices from temporary Keyboard, Mouse and Gamepad
layout objects. This makes gamepad paths authorable, not connected. The editor
event bridge owns keyboard and mouse devices only; its listen workflow cannot
capture gamepad input in the current implementation.

> **Screenshot pending — IS-ED-03:** capture a keyboard/mouse picker selection
> and the listen/cancel states. Do not portray Gamepad as available live input.

## Disabled or unavailable controls

Several old buttons remain in the source but are guarded off. Do not treat
action reordering or hidden legacy controls as available commands.

`DrawDebugger` and `EnsureRuntime` are implemented as helpers, but the visible
`Draw` path calls only the maps, actions and properties panels. No debugger
toggle was found, and the runtime evaluator is not initialized there. There
is no supported live-action debugger panel to capture.

## Related topics

- [Asset Authoring](../04_ActionAssets/InputAssetAuthoring.md)
- [Controls and Devices](../06_Controls/ControlPathsAndDevices.md)
- [Rebinding](../11_Rebinding/BindingRebinding.md)

---
title: XGraph Input Integration
description: Live action queries and input-node limitations in the current XGraph runtime bindings.
slug: /input/xgraph
category: Input
sidebar_position: 13
audience:
  - Developers
  - Gameplay Programmers
status: partial
engine_version: "current working tree"
last_verified: 2026-12-09
---

# XGraph Input Integration

Selected XGraph nodes read from `Input::ActiveInput()`, which is populated by
`InputSceneSystem` from each scene player's `.linput` asset.

## Action query nodes

- **Get Action Value** reads an action name for the graph's player index and
  returns a runtime value plus `Valid`.
- **Is Action Down** reads the action's pressed state for that player.

`Get Action Value` sets `Valid` based on whether an active player entry
exists. It does not validate the action name or whether a binding resolved.
An unknown action can therefore produce a default value while `Valid` is
true.

The active-input facade takes player index and action name, not map name. It
searches enabled maps in asset order and returns the first matching action.
Duplicate action names across maps are ambiguous. See
[Runtime Input](../05_Runtime/RuntimeInput.md).

## Catalogued but incomplete nodes

The inspected bindings show these limitations:

- **Add Mapping Context** and **Remove Mapping Context** only set graph-state
  variables; they do not enable/disable maps or use `InputContextStack`.
- **Get Action Held Duration** reads a graph-state variable, with no producer
  found in the inspected node source.
- Device-connected, device-disconnected and input-context-changed event nodes
  are registered as no-op bindings.

Do not infer runtime behavior from node presence in the catalog. Consult the
[XGraph guide](../../XGraph/README.md) and its implementation-status tables
for broader node availability.

## Play evidence

> **Screenshot pending — IS-PLAY-01:** capture a real Play session in which an
> action from a `.linput` asset reaches an XGraph query. Record device, map,
> action, player index and observed result. A template or picker entry is not
> runtime evidence.

---
title: Runtime Input
description: InputInstance lifecycle, map activation, values, action phases and runtime lookup.
slug: /input/runtime
category: Input
sidebar_position: 5
audience:
  - Developers
  - Gameplay Programmers
status: partial
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Runtime Input

## Scene lifecycle

`InputSceneSystem` is registered in the editor and standalone runtime. At Play
begin it creates Keyboard and Mouse devices, clears the active-player table,
loads an asset for each eligible Input component, creates an `InputInstance`
and registers that instance under `playerIndex`.

On updates, raw keyboard/mouse state is copied into the device controls and
each instance evaluates. At Play end, active input, instances and cursor
request state are cleared.

Components are skipped when disabled, empty, missing a resolver, unresolved
or unloadable. These skips currently have no explicit per-player diagnostic
from the scene system. Duplicate player indices replace the earlier
`ActiveInput` registry entry with the later one.

## Map and action activation

`InputInstance` provides `EnableMap`, `DisableMap`, `SwitchMap` and
`DisableAllMaps`. Actions default to their authored `enabledByDefault` value;
runtime APIs can change action enablement. Maps and action states belong to
the instance, not the shared asset.

At scene start, `autoEnableInput` determines whether a startup map is enabled.
A non-empty component `defaultActionMap` takes precedence and is looked up by
map name. An invalid non-empty name does not fall back. If the component name
is empty, the asset default map is used, then the first map only when no valid
asset default exists.

## Evaluation order

For each action, the runtime evaluates every binding plan. Binding-level
processors run first; the plan with the greatest processed magnitude wins
(first plan wins a tie). Action-level processors then process that selected
value. If the winning binding has interactions, they are used; otherwise the
action-level interactions apply.

The runtime does not filter the binding plans by control scheme or binding
group. The serialized `InputBinding.enabled` flag is also not checked by the
inspected evaluator.

## Reading an instance

Code that owns an `InputInstance` can use:

- `ReadValue` and typed readers for values.
- `IsPressed`, `WasPressedThisUpdate`, `WasReleasedThisUpdate` and
  `WasPerformedThisUpdate` for state/edges.
- `GetPhase`, `GetDuration`, triggering device/control and active binding
  queries.
- Event subscriptions for action phase changes.

The core API uses explicit map/action names. `Input::ActiveInput()` instead
accepts player index and action name, searches enabled maps in asset order,
and returns the first matching action. Duplicate names across active maps are
ambiguous.

## Standalone and legacy raw input

The action scene system reads the same raw `Input::Runtime()` keyboard/mouse
state as the platform host. It does not replace legacy consumers:
`ControllerSystem` continues to use `InputState` and
`KeyActionMap::Default()`. Some XGraph camera behavior reads the active
`Look` action if a player exists and otherwise falls back to raw mouse delta.

## Related topics

- [Architecture](../02_Architecture/InputSystemArchitecture.md)
- [Action Evaluation](../07_Evaluation/ActionEvaluation.md)
- [XGraph Input](../13_XGraphIntegration/XGraphInput.md)
- [Troubleshooting](../14_Troubleshooting/InputTroubleshooting.md)

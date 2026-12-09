---
title: Input Contexts and Players
description: Context-stack semantics, device assignment and player APIs versus scene integration.
slug: /input/contexts-and-players
category: Input
sidebar_position: 12
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Contexts and Players

These are lower-level runtime APIs. The current scene component integration
does not automatically apply a context stack or pair physical devices.

## Context stack

`InputContextStack` stores context map lists, an `exclusive` flag and a
`priority` field. `EffectiveMaps()` traverses from the top of the stack down,
adds unique map names and stops after including the first exclusive context.
`Apply()` disables all maps on an `InputInstance`, then enables the effective
maps.

The traversal follows stack order; `priority` is stored but does not sort
contexts. `InputSceneSystem` does not instantiate/apply the stack.
`InputComponent.globalMaps` and XGraph's current Add/Remove Mapping Context
nodes do not connect to it.

## Control schemes

Asset-level scheme satisfaction/selection helpers exist and have focused
tests. The scene system does not call them or assign a selected scheme to an
`InputInstance`. Required/optional device metadata and binding groups are not
used to filter the scene runtime.

## Player and device assignment

`InputInstance` can assign/unassign device IDs. If no devices are explicitly
assigned, bindings resolve against all connected devices in its
`DeviceManager`. `PlayerManager` provides API-level independent player
instances and device pairing/join/leave behavior.

`InputSceneSystem` does not use `PlayerManager`, does not automatically pair
hardware and does not consume `deviceAssignmentMode`. Its `playerIndex` is
the key for `ActiveInput`; duplicate indices cause later registration to
replace the earlier active lookup.

## Practical guidance

- Use unique action names across simultaneously enabled maps.
- Do not assume scheme groups filter active bindings.
- Do not assume an authored context changes maps until code applies
  `InputContextStack` or switches maps on the `InputInstance`.
- Do not treat override JSON as automatically persisted player settings.
- Treat hardware pairing as API-level until a project-level workflow exists.

## Related topics

- [Runtime Input](../05_Runtime/RuntimeInput.md)
- [Rebinding](../11_Rebinding/BindingRebinding.md)
- [XGraph Input](../13_XGraphIntegration/XGraphInput.md)

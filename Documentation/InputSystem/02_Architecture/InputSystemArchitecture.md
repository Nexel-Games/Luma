---
title: Input System Architecture
description: Input modules, ownership boundaries, event flow and the two runtime paths.
slug: /input/architecture
category: Input
sidebar_position: 2
audience:
  - Developers
  - Engine Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input System Architecture

## Module boundaries

| Layer | Responsibility |
| --- | --- |
| `LumaInput` | Device/control model, paths, platform event bridge, asset data, evaluation, contexts, players and rebinding APIs. |
| `LumaInputEngine` | Asset type, serializable Input component and `InputSceneSystem`. |
| Input Mapping Editor | `.linput` authoring, control picker and event-based listen-for-input workflow. |
| XGraph integration | Queries the current player's evaluated actions. |

`LumaInput` links Core, Math and Serialization. The heavier Asset and Scene
dependencies are kept in `LumaInputEngine`; editor and renderer dependencies
are not required by the core runtime module.

## Two runtime paths coexist

| Path | Flow | Current consumer examples |
| --- | --- | --- |
| Raw/polled | Window events update `InputState`; callers query keys/buttons or use `KeyActionMap::Default()`. | Built-in `ControllerSystem`, editor movement and raw-input callers. |
| Action asset | Scene component resolves `.linput`; `InputSceneSystem` creates an `InputInstance`, samples keyboard/mouse and publishes actions via `ActiveInput()`. | Selected XGraph action queries. |

The built-in `ControllerSystem` uses the raw path; it does not read the entity's
`.linput` asset. Some XGraph camera code uses the action path when available
and falls back to raw mouse delta otherwise.

## Action-asset lifecycle

At Play begin, the scene system creates keyboard and mouse devices, clears the
active-player table, visits Input components and attempts to resolve/load each
asset. Each successful component gets a separate `InputInstance` and is
registered under its `playerIndex`. At update, current raw input is copied
into device controls and each instance evaluates. At Play end, active input
and cursor request state are cleared.

The scene system skips components with disabled input, empty paths, missing
resolvers, unresolved paths or failed asset loads. Those skips do not produce
an explicit per-player diagnostic in this system. A duplicate player index
causes the later registration to replace the earlier `ActiveInput` entry.

## Ownership

The `.linput` asset is authoring data. The `InputInstance` holds runtime state:
enabled maps/actions, resolved bindings, values, phases, subscriptions,
assigned devices and binding overrides. `InputSceneSystem` owns instances for
the current play session; `InputComponent` stores configuration only.

`InputContextStack` and `PlayerManager` exist as lower-level utilities. The
scene integration does not create/apply a context stack or use
`PlayerManager` for pairing.

## Event and focus handling

The platform bridge normalizes window keyboard/mouse events and maintains
device state; repeated key-down events are ignored, mouse deltas are derived
from pointer positions, and focus loss resets held controls. The hosts also
reset raw `InputState` on focus loss. Original window events are not marked
handled by the input bridge.

Cursor capture is a separate desired-state request. The host applies that
request to its window; it is reset at Play begin/end to avoid stale capture.

## Evidence boundary

The source confirms registration in both editor and standalone hosts and
selected XGraph consumption. Focused tests cover many lower-level APIs, but
there is no integrated `InputSceneSystem` test in `Tests/Input`. See the
[coverage appendix](../Appendices/InputDocumentationCoverage.md).

## Related topics

- [Runtime Input](../05_Runtime/RuntimeInput.md)
- [Controls and Devices](../06_Controls/ControlPathsAndDevices.md)
- [XGraph Input](../13_XGraphIntegration/XGraphInput.md)

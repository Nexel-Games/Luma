---
title: Input Troubleshooting
description: Diagnose unresolved bindings, inactive actions, rebind failures and misleading editor affordances.
slug: /input/troubleshooting
category: Input
sidebar_position: 14
audience:
  - Developers
  - Gameplay Programmers
  - Technical Designers
status: in-progress
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Troubleshooting

## Start at the last successful boundary

Asset serialization, path resolution, device sampling, action evaluation and
XGraph lookup are separate operations. Check each boundary rather than
assuming a visible asset row proves that the runtime received input.

| Symptom | First checks |
| --- | --- |
| Action always returns default | Confirm component enabled, asset path resolves/loads, map name is exact and the map is active. Check action name and path resolution. |
| No player entry in XGraph | Confirm the entity has a valid Input component and asset and that its `playerIndex` matches the graph's lookup. |
| Player exists but action reads default | XGraph `Valid` means player exists, not action exists. Confirm action name, enabled map and connected control. |
| Invalid non-empty `defaultActionMap` | It does not fall back to the asset default; correct the map name or clear the override. |
| Gamepad path is selected but has no effect | The integrated scene system samples keyboard and mouse only; gamepad picker/layout support is authoring-only. |
| Binding marked disabled still evaluates | The inspected `InputInstance` evaluator does not check `InputBinding.enabled`. |
| Rebind does not capture | Use direct binding/composite part, release excluded `escape`, use keyboard/mouse, and complete before the 10-second timeout. |
| Rebind changes authored data | The editor listen operation writes the binding path in the `.linput` asset; it is not a runtime override. |
| Modifier composite returns zero | Editor-created modifier part is named `button`; runtime expects `binding`. |
| Same action name behaves unexpectedly | `ActiveInput` searches enabled maps in asset order; first matching action wins. Make names unique. |
| Input seems to remain held after focus loss | Host and bridge reset held state; verify focus-loss reaches the window event path and re-test the device. |
| Debugger panel cannot be found | The source contains helper code, but the visible editor does not draw the panel or initialize its evaluator. |

## Conflict warnings

The conflict detector compares resolvable identical paths between different
actions in the same map. Empty groups overlap any group; non-empty groups
overlap when equal. Conflicts are warnings, not automatic resolution.

## Evidence limits

The dedicated Input tests passed in this documentation pass, but do not cover
the full scene-to-packaged-game workflow. Gamepad support, a clean-project
editor walkthrough and packaged parity remain unverified. See
[Documentation Coverage](../Appendices/InputDocumentationCoverage.md).

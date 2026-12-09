---
title: Input Interaction Reference
description: Built-in action interactions and their timing parameters.
slug: /input/interactions
category: Input
sidebar_position: 10
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Interaction Reference

Interactions drive an action's phases from processed actuation. Time values
are seconds from the input clock.

| Interaction | Parameters/defaults | Behavior |
| --- | --- | --- |
| `Press` | `behavior="press"`; also `release` or `pressAndRelease` | Perform on the configured press/release edge or edges. |
| `Hold` | `duration=0.4` | Perform after continuous actuation for the duration; release before then cancels. |
| `Tap` | `duration=0.2` | Perform when released within the maximum press duration; a long hold cancels. |
| `SlowTap` | `duration=0.5` | Perform on release after at least the minimum duration. |
| `MultiTap` | `tapCount=2`, `maxTapDuration=0.2`, `maxTapInterval=0.2` | Require the configured number of quick presses within timing windows. |
| `Toggle` | No parameters | Flip a latched Boolean on each press edge. |
| `Repeat` | `initialDelay=0.4`, `interval=0.1` | Perform on press and repeat while held. |

If the winning binding has one or more interactions, that list takes
precedence over the action-level interaction list. If it has none, the action
list is used. Interactions are evaluated in list order.

## Related topics

- [Action Evaluation](../07_Evaluation/ActionEvaluation.md)
- [Processor Reference](../09_Processors/ProcessorReference.md)
- [Rebinding](../11_Rebinding/BindingRebinding.md)

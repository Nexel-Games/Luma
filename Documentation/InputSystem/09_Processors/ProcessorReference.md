---
title: Input Processor Reference
description: Built-in input processors and their parameters/defaults.
slug: /input/processors
category: Input
sidebar_position: 9
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Processor Reference

Processors transform an `InputValue`. A binding's processors run in list order
before binding arbitration; action-level processors run on the selected
binding value afterward.

| Processor | Parameters/defaults | Behavior |
| --- | --- | --- |
| `Scale` | `factor=1.0` | Multiply every component by the factor. |
| `Sensitivity` | `factor=1.0` | Alias of `Scale`. |
| `Invert` | `x`, `y`, `z` | With no flags, invert all axes. If any flag is supplied, unspecified axes default false. |
| `Clamp` | `min=-1`, `max=1` | Clamp each component independently. |
| `Normalize` | None | Cap vector magnitude at 1; retain values below 1. |
| `AxisDeadZone` | `min=0.125`, `max=0.925` | Component-wise zero/rescale/saturate behavior. |
| `StickDeadZone` | `min=0.125`, `max=0.925` | Radial dead zone for vectors; scalar-axis behavior otherwise. |
| `Exponent` | `exponent=2` | Apply `sign(x) * abs(x)^exponent` component-wise. |
| `Quantize` | `step=0.1` | Round each component to the nearest step; non-positive steps leave the value unchanged. |
| `Swizzle` | `order="XYZ"` | Reorder components using axis letters in the order string. |

Unknown processor names currently build as identity functions. A typo may
therefore leave a binding unchanged rather than failing asset load.

The editor can add, select, reorder and remove feature entries and exposes
generic parameter controls. The data model supports number, string and flag
parameters; a dedicated semantic widget is not guaranteed for every built-in
parameter.

## Related topics

- [Action Evaluation](../07_Evaluation/ActionEvaluation.md)
- [Interaction Reference](../10_Interactions/InteractionReference.md)
- [Asset Format](../Appendices/InputAssetFormat.md)

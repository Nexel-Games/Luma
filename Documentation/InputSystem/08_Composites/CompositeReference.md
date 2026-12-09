---
title: Input Composite Reference
description: Built-in composite types, required part names and current editor support.
slug: /input/composites
category: Input
sidebar_position: 8
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Composite Reference

Composites combine several control values into one binding-plan value. Each
composite is stored as a parent binding followed by child part bindings.

| Type | Required parts | Output and behavior |
| --- | --- | --- |
| `1DAxis` | `negative`, `positive` | Float: positive minus negative. When both are active, `whichSideWins` is `neither` by default; `positive` or `negative` can win. |
| `2DVector` | `up`, `down`, `left`, `right` | Vector2: `(right-left, up-down)`. |
| `3DVector` | `up`, `down`, `left`, `right`, `forward`, `backward` | Vector3: `(right-left, up-down, forward-backward)`. |
| `OneModifier` | `modifier`, `binding` | Passes the binding value while the modifier is active; otherwise returns zero. |
| `TwoModifiers` | `modifier1`, `modifier2`, `binding` | Passes the binding value only while both modifiers are active. |

`2DVector` supports `mode=digitalNormalized` (default), `digital` and
`analog`. Only `digitalNormalized` caps a diagonal magnitude above one.
Opposing directions cancel.

## Editor support and known mismatch

The Input Mapping Editor exposes **Add 2D Composite** and
**Add Modifier Composite**. The first generates the expected 2D part names.
The modifier command currently creates `modifier` and `button`, but the
runtime expects `modifier` and `binding`; the resulting modifier composite
does not pass the button value to the evaluator.

The runtime registry also supports `3DVector` and `TwoModifiers`, but the
visible editor has no add command for them. The 1D Axis exists in templates
and data/API paths, but no visible editor plus-menu option was found.

> **Screenshot pending — IS-COMP-01:** capture an authored 2D composite and
> its four child paths. A modifier composite should not be shown as working
> until its part-name mismatch is fixed.

## Related topics

- [Control Paths and Devices](../06_Controls/ControlPathsAndDevices.md)
- [Action Evaluation](../07_Evaluation/ActionEvaluation.md)
- [Input Mapping Editor](../03_InputMappingEditor/InputMappingEditorGuide.md)

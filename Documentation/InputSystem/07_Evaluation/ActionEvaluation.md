---
title: Input Action Evaluation
description: Action types, phases, thresholds, processor order and binding arbitration.
slug: /input/action-evaluation
category: Input
sidebar_position: 7
audience:
  - Developers
  - Gameplay Programmers
status: source-confirmed
engine_version: "current working tree"
last_verified: 2026-12-09
---

# Input Action Evaluation

## Value types and thresholds

Actions use `Bool`, `Float`, `Vector2` or `Vector3` values. Default
`InputSettings` use a button press point of `0.5` and a value active threshold
of `1e-4`.

| Action type | Default behavior |
| --- | --- |
| `Button` | Starts and performs on press edge, remains performed while held, cancels on release. |
| `Value` | Starts when magnitude becomes active and performs while active; cancels when inactive. |
| `PassThrough` | Performs when the processed value changes. Despite the label, the implementation still selects one winning binding by magnitude. |

An already-held Button is suppressed when its map becomes active and
`initialStateCheck` is false (default). Setting it true permits that held
value to be evaluated on activation. Continuous Value/PassThrough inputs read
their current values normally.

## Processor and interaction order

For each action:

1. Evaluate binding plans and apply each binding's processor chain.
2. Select the plan with the greatest processed magnitude; the first plan wins
   an exact tie.
3. Apply action-level processors to the selected value.
4. Use interactions on the winning binding if present; otherwise use the
   action-level interaction list.
5. Commit the action value/phase and dispatch subscribed events.

Control schemes and binding groups do not filter evaluation. The binding
`enabled` field is not checked by the inspected runtime evaluator.

## Phase and edge APIs

The instance tracks `Disabled`, `Waiting`, `Started`, `Performed` and
`Canceled` phases, alongside per-update started/performed/canceled flags.
Polling methods include `WasPressedThisUpdate`, `WasReleasedThisUpdate` and
`WasPerformedThisUpdate`. These are distinct from an event subscription:
polling reads the most recent update state; subscriptions receive emitted
phase events during dispatch.

## Related references

- [Composite Reference](../08_Composites/CompositeReference.md)
- [Processor Reference](../09_Processors/ProcessorReference.md)
- [Interaction Reference](../10_Interactions/InteractionReference.md)
- [Runtime Input](../05_Runtime/RuntimeInput.md)

# LABG node catalog

Only nodes in this file are intended to appear in the normal action palette.
All listed nodes have editor metadata, typed pins, compilation behavior, runtime
evaluation, serialization, and focused automated coverage.

## Playback and reference poses

| Node | Inputs → outputs | Properties | Runtime behavior |
| --- | --- | --- | --- |
| Reference Pose | `→ Pose` | none | Returns the target skeleton bind pose. |
| Sequence Player | `→ Pose` | Clip, Looping, Play Rate | Advances its per-instance clock and samples the clip. Play rate is 0–100. |
| Sequence Evaluator | `Explicit Time → Pose` | Clip, Looping, Explicit Time | Samples exactly at the configured time or connected Float Parameter; it does not advance its own clock. Time must be finite and non-negative. |

`Clip` is required for both sequence nodes. Looping determines whether clip
sampling wraps or clamps. A Sequence Evaluator's Float Parameter connection
overrides the inline Explicit Time.

## Blending

| Node | Inputs → outputs | Properties | Runtime behavior |
| --- | --- | --- | --- |
| Blend Poses | Pose A, Pose B, Alpha → Pose | Alpha (0–1) | Interpolates two supported pose sources. |
| Blend List by Bool | False Pose, True Pose, Active Value → Pose | Boolean Parameter, Default Value, Blend Time | Drives a cross-fade toward False/True using the Boolean input/parameter. Blend Time is 0–60 seconds. |
| Blend Space 1D | X → Pose | Parameter X, Default X, Play Rate, Looping, samples | Sorts samples by X and interpolates adjacent samples, clamping at the ends. |
| Blend Space 2D | X, Y → Pose | Parameter X/Y, defaults, Play Rate, Looping, samples | Uses Delaunay triangles and barycentric weights; values outside the hull project to its boundary. |

Blend Poses and Blend List by Bool currently accept Sequence Player, Sequence
Evaluator, and Reference Pose inputs. This restriction is compiler-enforced;
arbitrary recursive pose composition is a future runtime extension.

Blend Space 1D requires 2–64 unique X samples. Blend Space 2D requires 3–64
unique coordinates that form a non-degenerate area. Blend Space samples share a
normalized phase so clips with different durations remain synchronized.

## State machines

| Node | Inputs → outputs | Properties | Runtime behavior |
| --- | --- | --- | --- |
| State Machine | `→ Pose` | Name, owned graph ID | Evaluates the owned state machine and yields its active pose. |
| Entry | `→ State` | protected | Selects exactly one initial state. |
| Animation State | Entry, Transition N → State | Name, Looping, Play Rate, Always Reset on Entry | Owns a State Pose graph. Each state name must be unique in the machine. |
| Transition | From → To | Duration, Priority, Enabled, Blend Curve, Automatic Rule, Time Remaining | Owns a Boolean Transition Rule graph and blends state poses when that rule is true. |

Transition priority is sorted ascending. Supported blend curves are Linear,
Ease In, Ease Out, Ease In Out, and Cubic. Only one transition can be active
per machine instance today. `Always Reset on Entry` resets the target child
pose instance before entering it.

Automatic transitions may use the source animation's remaining time. A manual
transition rule is still authored as a separate nested graph.

## Transition-rule nodes

| Family | Nodes | Notes |
| --- | --- | --- |
| Parameters | Boolean Parameter, Float Parameter | Getter nodes resolve document variables by stable ID; legacy name-only getters remain readable. |
| Boolean | NOT, AND, OR | Inputs can be connected expressions or inline defaults. |
| Comparison | Float >, >=, <, <=, Nearly Equal | Compare float parameters or timing queries; Nearly Equal uses a small tolerance. |
| State timing | Current State Elapsed Time, Current Animation Time Remaining, Remaining Ratio, Current Animation Is Finished | Query the active state at evaluation time. |
| Result | Can Enter Transition | Boolean output node of each Transition Rule graph. An unconnected result uses its serialized default value. |

Rule graphs reject cycles. A Boolean output must reach Can Enter Transition.

## Graph outputs

`Animation Blueprint Output` is the root graph's final local-pose input.
`Output Animation Pose` is the corresponding output inside a state pose graph.
`Can Enter Transition` is the Boolean output inside a transition rule graph.

## Not implemented nodes

The following categories are deliberately absent from the normal palette:
additive poses, cached/linked poses, blend-by-int/enum, random player,
inertialization, per-bone/layered blending, slots/montages, curves/pose assets,
mirroring, IK, bone controls, secondary motion, physics, root motion, events,
and notifies. See [ROADMAP.md](ROADMAP.md).

# Luma Animation Blueprint Graph (LABG)

LABG is Luma Engine's authored animation-graph format and runtime. A `.labg`
asset can drive a skeletal mesh directly, including per-instance parameters,
pose playback, blending, and state-machine transitions.

This directory is the maintained source of truth for LABG. It records what is
implemented now, how each feature behaves, and the completion requirements for
future work. A node is never documented as available merely because it has a
name or an editor icon.

## Documentation map

- [Architecture](ARCHITECTURE.md) — module ownership, compilation and runtime
  evaluation.
- [Authoring guide](AUTHORING.md) — how to create a working locomotion graph.
- [Node catalog](NODE_CATALOG.md) — every currently implemented node, pins,
  properties, evaluation rules, and validation constraints.
- [Assets and runtime](ASSETS_AND_RUNTIME.md) — `.labg` persistence, variables,
  preview, component use, and diagnostics.
- [Delivery roadmap](ROADMAP.md) — future capabilities and the required gate
  before a node is exposed to users.

## Current production scope

LABG currently supports local-space skeletal poses: Reference Pose, Sequence
Player, Sequence Evaluator, Blend Poses, Blend List by Bool, 1D/2D Blend
Spaces, document variables, nested state machines, transition-rule expressions,
and cross-faded state transitions. Each animated entity has a separate
`AnimationInstance`; parameters and playback clocks never leak between actors
or editor previews.

Not yet implemented: additive poses, cached/linked poses, montages and slots,
notifies, layered per-bone blends, IK/bone controls, physics, root motion,
curve assets, pose assets, and component-space conversion. These are planned,
not hidden placeholders.

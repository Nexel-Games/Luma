# Animation

Luma's skeletal animation path combines imported skeletons and animation clips
with an Animation Blueprint graph (LABG), a runtime animation instance and a
scene/render bridge. The editor preview is useful for iteration, but runtime
behavior and packaged behavior still need to be verified for the target
project.

**Status: Partial.** Skeletal clips, graph compilation, pose playback,
blending, state-machine transitions and runtime evaluation exist. Some
commonly expected animation features are explicitly unsupported; this guide
does not imply feature parity with other engines.

## Basic workflow

1. Import a skeletal model or skeleton asset. Keep the generated skeleton asset
   with the project content.
2. Import clips from a model file. For clips intended to drive an existing
   character, choose that character's existing target skeleton in the import
   settings. See [Animation Import](AnimationImport.md).
3. Create an Animation Blueprint and select its target skeletal mesh/skeleton.
4. In AnimGraph, connect a State Machine node to Animation Blueprint Output.
5. Add states and connect the Entry node to the initial state. Open each
   state's pose graph and connect a Sequence Player (or supported blend node)
   to its state pose output.
6. Add transitions between states and build Boolean transition rules. Create
   document parameters, such as a `Speed` float or `IsMoving` Boolean, and use
   them in blend spaces or transition conditions.
7. Compile and resolve graph diagnostics before previewing. Assign the
   Animation Blueprint to the animated scene component and enable playback.
8. In gameplay, update the instance parameters from the character controller
   or gameplay logic. Test the same scene in Play and in the standalone
   runtime; preview alone does not establish parity.

## Runtime model

Each animated actor has its own `AnimationInstance`. The compiled graph is
shared as immutable data; playback clocks, transition state, blend state and
parameters are per instance. A preview uses a separate instance and does not
share the actor's runtime state.

The animation system evaluates a local skeletal pose and passes it to the
render bridge as a transient pose override. This does not rewrite the source
clip or the skeleton asset.

## Supported graph scope

The maintained [LABG guide](../LABG/README.md) is the authoritative reference
for supported nodes and connection rules. Its current scope includes reference
pose, sequence player/evaluator, pose blending, Bool blend, 1D/2D blend spaces,
variables, nested state machines, transition-rule expressions and cross-faded
state transitions.

LABG currently documents additive poses, cached/linked poses, montages/slots,
notifies, layered per-bone blending, IK/bone controls, physics, root motion,
curve assets, pose assets and component-space conversion as not implemented.
Do not advertise these as supported merely because a related concept exists
elsewhere in the repository. Check the LABG node catalog and roadmap before
using newer graph features.

## Troubleshooting

- **Graph does not compile:** ensure the root reaches Output Pose, every state
  machine has exactly one Entry node, state names are unique, and state pose
  and transition-rule graphs are valid.
- **Clip is rejected:** confirm it loaded and targets a compatible skeleton.
  For a different rig, use the supported retarget/import path rather than
  assuming arbitrary bone-name remapping.
- **Character remains in one state:** check the parameter values at runtime,
  transition direction/rules, and that the correct blueprint is assigned to
  the animated component.
- **Editor preview differs from play:** the preview has isolated runtime
  state; inspect play-mode parameters and verify the character's scene
  component and system registration.
- **Nested state machine used inside a state pose graph:** the compiler/runtime
  rejects this arrangement; use the supported nesting layout described by the
  LABG authoring guide.

For detailed node semantics, persistence and test invocation, use
[LABG Authoring](../LABG/AUTHORING.md),
[LABG Assets and Runtime](../LABG/ASSETS_AND_RUNTIME.md), and
[LABG Node Catalog](../LABG/NODE_CATALOG.md).


# Luma Animation Blueprint Graph architecture

## Existing Luma boundaries

LABG is implemented across the existing `Luma::Scene`, graph editor, and Luma
editor targets. This keeps the feature aligned with the engine's current
dependency direction: scene/runtime types depend on asset, math, and graph data
models, while UI and asset-browser integration remain in editor targets. The
runtime therefore does not acquire Slate or editor dependencies.

| Responsibility | Luma location | LABG implementation |
| --- | --- | --- |
| Skeletal data and animation clips | `Engine/Asset` | `LumaSkeletalMesh.h`, `LumaAnimation.h` |
| Skeleton sampling, bind pose, retargeting | `Engine/Scene` | `AnimationSystem.h/.cpp` |
| LABG public data and per-instance API | `Engine/Scene` | `AnimationGraph.h` |
| Node metadata and built-in catalog | `Engine/Scene` | `AnimationNodeRegistry.cpp` and category registration files |
| Graph compilation and asset validation | `Engine/Scene` | `AnimationGraphCompiler.cpp` |
| Per-instance graph evaluation | `Engine/Scene` | `AnimationInstance.cpp` |
| Pose blending and blend-space algorithms | `Engine/Scene` | `AnimationPoseBlending.cpp`, private declarations in `AnimationGraphInternal.h` |
| Shared graph editing primitives | `Editor/GraphEditor` | Existing material graph canvas and graph model conventions |
| LABG window, graph model, details, preview | `Editor/LumaEditor` | Split editor translation units |
| Focused automated coverage | `Tests` | `Scene/AnimationGraphTests.cpp` |

## Runtime and compilation contract

The compiler resolves clip paths through `AnimationGraphCompileContext`, checks
the source and target skeletons, and retargets clips to the target skeleton
before creating an immutable `CompiledAnimationGraph`. Each animated entity or
preview owns a separate `AnimationInstance`, so parameters, playback clocks,
active states, and transition progress do not leak between instances.

Pose sampling and retargeting reuse `EvaluateSkeletalLocalPose` and
`RetargetAnimationToSkeleton` from the existing scene animation system. The
runtime produces local transforms; the scene bridge applies these as a transient
pose override for rendering. This avoids a second animation sampler or editor-
only pose representation.

The current locomotion catalog includes reference pose, sequence player, pose
blend, 1D and 2D blend spaces, document-level Boolean and float variables,
typed variable getter nodes, Boolean composition, float comparisons, animation
state timing queries, states, transitions, and output pose. Blend Space 1D interpolates adjacent sorted
samples. Blend Space 2D triangulates sample coordinates and computes
barycentric weights, projecting out-of-hull coordinates to the nearest hull
edge. Blend-space samples advance with a shared normalized phase, which keeps
their playback synchronized when clip lengths differ. State transitions use
their configured duration and priority and blend the two state poses.

The registry stores category, keywords, pins, serial version, thread-safety
declaration, icon reference, implementation status, and typed property defaults.
Registration validates uniqueness and property default types before a node can
enter the built-in catalog. Adding a node requires its metadata registration,
compiler behavior, runtime behavior (when it emits a pose), editor details, and
focused tests; metadata does not claim an unimplemented node is functional.

## Extension approach

Keep built-ins grouped by user-facing category in the small registration
translation units. The compiler and runtime dispatch by the node's registered
type contract and remain independent of editor widgets. New editor controls
belong in the LABG editor details/model sources, while reusable graph canvas
behavior belongs in `Editor/GraphEditor` only when it applies to other graph
editors too.

Do not create empty runtime modules or placeholder folders for future features.
If runtime animation grows beyond the existing scene dependency boundary,
extract a dedicated target only with a concrete dependency and ownership plan.
Future montage, IK, physics, notify, and event-graph systems should be added
when their data, runtime semantics, editor workflow, and tests are in scope.

## Scope and known boundaries

This architecture note and the current implementation cover the locomotion and
state-machine phase: editable 1D/2D blend spaces, stable document variables,
composable transition rules, state transitions, synchronized sample evaluation,
and timing/state queries. A state currently owns a restricted pose graph rather than an arbitrary
nested pose subgraph. The later event-graph/catalog phase, montages, IK, physics,
notifies, and root-motion extraction are not represented as implemented nodes.
They must not be surfaced in the picker as working features until each has a
compiler/runtime contract and coverage.

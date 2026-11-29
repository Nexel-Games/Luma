# Luma Animation Blueprint node roadmap (Unreal Engine 5.8 reference)

## Reference boundary

The reference tree reviewed for this roadmap is
`D:\output\UnrealEngine-5.8\Engine\Source`. The primary catalogs are
`Editor\AnimGraph\Public\AnimGraphNode_*.h`,
`Runtime\AnimGraphRuntime\Public\AnimNodes\AnimNode_*.h`,
`Runtime\AnimGraphRuntime\Public\BoneControllers\AnimNode_*.h`, and the
state-machine runtime in
`Runtime\Engine\Classes\Animation\AnimNode_StateMachine.h`.

Luma must reproduce capabilities and authoring semantics in Luma's own
architecture. It must not copy Unreal implementation code, generated code,
private assets, or Unreal-specific reflection/runtime dependencies.

## Unreal node-family inventory and Luma mapping

| Family | Unreal 5.8 nodes and graph constructs reviewed | Important authored/runtime properties | Luma delivery dependency |
| --- | --- | --- | --- |
| State machines | StateMachine, StateResult, TransitionResult, CustomTransitionResult, TransitionPoseEvaluator; Entry, State, Transition, Conduit and Alias graph nodes | initial state, transition priority, crossfade duration, blend option/profile, custom blend graph, automatic remaining-time rule, transition events, max transitions per frame, reset/re-entry behavior | durable nested graphs, compiled rule expressions, active transition stack, event/notifies system |
| Sequence playback | SequencePlayer, SequenceEvaluator, AssetPlayerBase, RandomPlayer | sequence, loop, play rate/basis, start position, explicit time/frame, teleport-to-time, sync group/method/role, relevancy, pose matching | generalized pose-node evaluator and sync-group clock |
| Blend spaces | BlendSpacePlayer, BlendSpaceEvaluator, BlendSpaceGraph, RotationOffsetBlendSpace | X/Y coordinates, play rate, loop, start position, axis scaling, sync settings, per-sample graphs | existing 1D/2D sampler, then asset-backed blend-space editor and sync groups |
| Pose blending | TwoWayBlend, BlendListByBool, BlendListByInt, BlendListByEnum, MultiWayBlend, LayeredBoneBlend, BlendBoneByChannel | alpha source, scale/bias/clamp, per-pose blend time, blend curve/profile, reset-child-on-activation, inertialization, branch filters/blend masks, mesh-space rotation/scale, curve/root-motion policy, LOD threshold | graph-wide recursive pose evaluator, dynamic pins, per-bone masks and curves |
| Additive and transition smoothing | ApplyAdditive, ApplyMeshSpaceAdditive, MakeDynamicAdditive, Inertialization, DeadBlending | additive/base pose, alpha, mesh/local space, inertial blend time/profile, filtered bones and curves | additive pose representation and inertial history buffers |
| Cached and linked poses | SaveCachedPose, UseCachedPose, LinkedAnimGraph, LinkedAnimLayer, LinkedInputPose | cache name, linked class/layer, input poses, instance sharing and reset behavior | evaluation context/cache, graph interfaces and safe recursion controls |
| Reference/space conversion | LocalRefPose, MeshRefPose, IdentityPose, LocalToComponentSpace, ComponentToLocalSpace | pose space and skeleton reference | component-space pose type and conversion pass |
| Slots and montages | Slot | slot/group name, source pose, montage weight and root motion | montage/slot runtime, notify/event dispatch and skeleton slot metadata |
| Curves and pose assets | ModifyCurve, RemoveCurve, CurveSource, PoseByName, PoseBlendNode, PoseDriver | curve names/values, blend/apply mode, pose asset, pose name, source bone/curve, RBF settings | named curve buffer and pose-asset format |
| External pose sources | CopyPoseFromMesh, PoseSnapshot, Mirror | source mesh, attached-parent policy, snapshot name/mode, mirror table | entity-to-entity pose dependency ordering, snapshots and mirror data assets |
| Skeletal controls / IK | TwoBoneIK, FABRIK, CCDIK, SplineIK, LegIK, LookAt, AimOffsetLookAt, HandIKRetargeting | target bones/transforms/spaces, chain/root/tip, precision/iterations, stretch/twist, alpha, LOD threshold | component-space pose, bone-reference validation, control evaluation pass |
| Bone transforms and constraints | ModifyBone, CopyBone, CopyBoneDelta, BoneDrivenController, Constraint, ApplyLimits, RotationMultiplier, ScaleChainLength, ResetRoot, RotateRootBone | bone references, translation/rotation/scale modes and spaces, axes, limits, driving curves, alpha and LOD | skeletal-control foundation and constraint math |
| Secondary motion / physics | AnimDynamics, SpringBone, Trail, RigidBody | bodies/chains, collision, gravity, damping, stiffness, simulation space, iteration counts, LOD | deterministic animation-physics interface and physics-scene safety boundary |
| Utility/advanced | CallFunction, Sync, ObserveBone, Root, CustomProperty | execution phase, exposed properties, synchronization scope, debug observation | explicit thread-safety policy and event/update graph; not a pose-only node |

## Delivery phases

### Phase 1: locomotion and usable state machines

- Document-level Boolean and float variables with stable IDs and defaults.
- Drag variables from **My Blueprint** into compatible graphs to create getters.
- Boolean NOT/AND/OR and float comparison nodes in transition rules.
- Current-state elapsed time, relevant-animation time remaining/ratio, and
  animation-finished transition query nodes.
- Compiled, cycle-checked transition expressions evaluated per animation instance.
- Existing sequence player, reference pose, two-pose blend, 1D/2D blend spaces,
  nested state/state-rule graphs, transition curves, priorities and automatic
  remaining-time transitions.

### Phase 2: core production pose graph

- Replace the current output-pattern compiler with a recursive pose instruction
  graph so arbitrary pose-node composition is supported.
- Blend by bool/int, multi-way blend, sequence evaluator, random player,
  cached poses, additive poses and inertialization.
- Sync groups, normalized markers, dynamic pins, relevant-animation timing
  queries and transition interruption/multiple-active-transition policy.
- Named animation curves and root-motion extraction.

### Phase 3: layered characters and animation systems

- Layered blend per bone, blend masks/profiles, slots and montages.
- Notifies, transition events, graph interfaces, linked graphs/layers and pose
  snapshots.
- Mirror tables, pose assets and curve/pose-driver nodes.

### Phase 4: skeletal controls and physics

- Component-space pose conversion and the shared skeletal-control base.
- Two Bone IK, FABRIK, CCDIK, Look At, bone modification/copy/constraints,
  followed by specialized leg/spline/hand controls.
- Secondary-motion and rigid-body nodes only after deterministic update order,
  collision ownership, threading and LOD behavior are specified and tested.

## Node completion gate

A node is not marked implemented or shown as production-ready until it has all
of the following: registry metadata, typed pins and properties, serialization
migration, compiler validation, runtime evaluation, editor details/drag-drop
behavior, instance isolation, error states, focused automated tests, and a
preview/runtime verification path. Metadata-only placeholders must remain out
of the normal action palette.

# LABG architecture

## Ownership and dependency boundaries

| Responsibility | Location |
| --- | --- |
| Animation clips and skeletal assets | `Engine/Asset` |
| Node metadata and compiled/runtime data | `Engine/Scene/include/Luma/Scene/AnimationGraph.h` |
| Node registration | `Engine/Scene/src/Animation*NodeRegistration.cpp` |
| Graph compiler | `Engine/Scene/src/AnimationGraphCompiler.cpp` |
| Blueprint-document compiler | `Engine/Scene/src/AnimationBlueprintCompiler.cpp` |
| Per-actor evaluation | `Engine/Scene/src/AnimationInstance.cpp` |
| Pose sampling, retargeting and blending | `Engine/Scene/src/AnimationSystem.cpp`, `AnimationPoseBlending.cpp` |
| Document persistence | `Engine/Scene/src/AnimationBlueprintDocument.cpp` |
| Editor graph, Details, preview | `Editor/LumaEditor/AnimationBlueprint*.cpp` |

The runtime deliberately does not depend on Slate/editor code. The editor
authors `AnimationBlueprintDocument`; the compiler turns it into immutable
`CompiledAnimationGraph`; each actor or preview owns an `AnimationInstance`.

## Graph hierarchy

An Animation Blueprint document has one root **AnimGraph**. A State Machine
node owns a **StateMachine** graph. Every Animation State owns a **StatePose**
graph, and every Transition owns a **TransitionRule** graph.

```text
AnimGraph
  └─ State Machine
       ├─ Entry → State (initial state)
       ├─ State → Transition → State
       │    └─ Transition Rule (Boolean result)
       └─ State
            └─ State Pose (final local-space pose)
```

State input pin 0 is reserved for **Entry**. Incoming transitions attach to
`Transition 1`, `Transition 2`, and so on. This keeps the initial connection
separate from return or multi-source transitions.

## Compilation and runtime

Compilation validates graph ownership, pins, assets, skeleton compatibility,
finite numeric values, state-name uniqueness, Entry wiring, transition
endpoints, and transition-rule cycles. Animation clips are retargeted to the
target skeleton during compilation.

At runtime, an instance evaluates local transforms only. State machines retain
their active state and at most one active cross-fade. Eligible transitions are
checked in ascending priority order. Source and target state poses continue to
evaluate during a cross-fade; the configured blend curve determines the
weight. State pose graphs are independent child instances that inherit the
parent's current Boolean and float parameter values.

All pose nodes produce local-space poses. Component-space nodes, skeletal
controls, curve buffers, root motion, and physics are intentionally outside the
current contract.

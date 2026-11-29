# LABG State Machine Framework: Architecture and Reference Notes

## Existing Luma foundations

The Animation Blueprint editor already uses the shared `GraphEditor::GraphEditorWidget`, `IGraphModel`, controller, undo stack, Slate DockSpace and content browser. LABG graph nodes come from `AnimationNodeRegistry`; graph JSON is read and written with the Material Graph serializer. Existing runtime code compiles sequence players, blend poses, 1D/2D blend spaces, boolean/float parameters and a flat state/transition graph into `CompiledAnimationGraph`. `AnimationInstance` owns playback, transition and parameter state per instance and performs the existing pose evaluation/crossfade.

The previous `.labg` file shape is one raw MaterialGraph JSON object. It has no graph ownership records, persistent subgraph IDs, graph-kind schemas, or graph navigation history. The graph widget had no model callback for double-clicking a node. State and transition nodes in that legacy graph are therefore flat runtime nodes, not nested graph definitions.

## Unreal Engine 5.8 findings

- `UAnimationStateMachineGraph`, `UAnimationStateGraph`, and `UAnimationTransitionGraph` are separate graph types. A state machine graph owns an Entry node; state and transition graph objects own their own result nodes.
- `UAnimGraphNode_StateMachine` is the AnimGraph-facing node. Its editor graph is separate from the baked runtime machine data.
- `FAnimNode_StateMachine` maintains active state and active transition arrays per animation instance. Transition entries carry elapsed time, blend duration/weight, source and target state IDs, blend option/profile and notify references. Rule nodes are initialized and queried from the animation instance proxy.
- Unreal's compiler bakes graph-authored state and transition relationships into runtime state/transition tables. Runtime evaluation does not walk editor graph widgets or graph presentation objects.

Reference files inspected under `D:\output\UnrealEngine-5.8`:

- `Engine/Source/Editor/AnimGraph/Public/AnimationStateMachineGraph.h`
- `Engine/Source/Editor/AnimGraph/Private/AnimationStateMachineGraph.cpp`
- `Engine/Source/Editor/AnimGraph/Private/AnimationStateGraph.cpp`
- `Engine/Source/Editor/AnimGraph/Private/AnimationTransitionGraph.cpp`
- `Engine/Source/Runtime/Engine/Classes/Animation/AnimNode_StateMachine.h`
- `Engine/Source/Runtime/Engine/Private/Animation/AnimNode_StateMachine.cpp`

## Adaptation decisions

Luma keeps its existing graph widget, graph data, serialization library, compiler, animation parameter maps and per-character `AnimationInstance`. The new `AnimationBlueprintDocument` owns a versioned collection of graph records. Each record has a stable graph ID, parent graph ID, owner node ID, graph kind and saved view transform. Legacy raw graph files migrate to a root document on load. State machine, state pose and transition rule graphs are created as durable children and are part of full-document undo snapshots. The editor uses model double-click navigation and breadcrumbs inside the existing LABG workspace.

The document compiler now resolves the root state-machine node, entry state, each state's owned pose graph, and transition-owned boolean rule graph into runtime definitions. `AnimationInstance` creates a child animation instance for each state's pose graph, keeps playback state per character, evaluates transition rules, and blends source/target poses using the selected curve and priority order. State pose and transition result nodes retain the shared graph's designated output-node identity through serialization, including legacy raw-graph loading. The editor provides nested graph navigation, breadcrumbs, per-graph view persistence, complete document undo snapshots, and thumbnail-backed animation clip pickers for state clips, sequence players, and Blend Space samples.

This is a working foundation, not the full advanced feature set in the pasted spec. Transition rules compile document-level Boolean/float variable getters, Boolean NOT/AND/OR, and float comparisons into per-instance rule expressions. Variables have stable serialized IDs and can be dragged from My Blueprint into compatible graphs. Runtime evaluation still supports one active transition at a time. Nested state machines, aliases/conduits, notify events, custom blend graphs and per-bone profiles are not implemented yet. The animation clip picker is shared by every currently registered LABG property that consumes an animation clip; future clip-consuming node types must use the same property editor rather than a path text field.

# Authoring a LABG animation blueprint

## Create a locomotion state machine

1. Create an Animation Blueprint asset and assign its target skeletal mesh/
   skeleton in the editor.
2. In **AnimGraph**, add a **State Machine** and connect its `Pose` output to
   Animation Blueprint Output.
3. Double-click the state machine. Drag animation clips into the graph to make
   states automatically, or add states manually and double-click each state to
   build its State Pose graph.
4. Connect **Entry** to exactly one state's `Entry` input.
5. Drag from a state's `State` output to another state's available
   `Transition N` input. LABG creates the Transition and opens its rule graph.
6. In the transition graph, create variables in **My Blueprint**, drag getters
   into the graph, build a Boolean expression, and connect it to **Can Enter
   Transition**.
7. Compile. A valid root graph must reach Output Pose and a valid machine must
   have Entry, unique state names, valid state-pose graphs, and valid rule
   graphs.

For idle/walk, use `Speed > 0.01` for Idle → Walk and `Speed < 0.01` for Walk
→ Idle. Give the reverse transition its own `Transition 1` pin on Idle.

## Variables

Variables are document-level and have stable IDs, names, types, and defaults.
Supported authored types are Boolean, Integer, and Float. Current graph getters
and runtime controls use Boolean and Float. Rename/default edits update getter
references. A variable cannot be removed while a graph node references it.

At runtime set values on the actor's `AnimationInstance`, for example
`SetBooleanParameter("IsMoving", true)` or `SetFloatParameter("Speed", 250)`.
The Character Controller integration writes movement values such as `Speed` and
`IsMoving` while playing.

## Preview and diagnostics

The preview owns a separate instance. It is useful for checking pose playback,
state changes, and blend spaces, but it does not share runtime actor state.
Compiler errors name the invalid node where possible. Fix the graph rather than
adding bypass connections: LABG treats invalid graph wiring as a compile error.

## Common connection rules

- A pose output connects only to a pose input/output.
- Float Parameter connects to Blend Space axes or Sequence Evaluator time.
- Boolean Parameter connects to Blend List by Bool or a transition-rule Boolean
  expression.
- Entry only connects to a state `Entry` input.
- A Transition output connects to a state `Transition N` input.

## Asset behavior

Animation clips are resolved at compile time and must be compatible with the
target skeleton. Changing a clip, blend-space sample, graph property, or nested
graph invalidates the compiled preview until recompilation.

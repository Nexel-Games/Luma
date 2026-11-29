# LABG assets, persistence, and runtime

## `.labg` document format

Animation Blueprint assets serialize as `LumaAnimationBlueprint` documents.
The document stores its version, root graph ID, next graph/variable IDs,
document variables, and graph records. A graph record includes its stable ID,
parent ID, owner node ID, graph kind, name, saved zoom/pan, and serialized
graph payload.

The loader accepts legacy version-zero raw Material Graph JSON and migrates it
to a root Animation Blueprint document. It also normalizes legacy transition
destination links onto distinct state `Transition N` pins, preserving state
Entry as pin zero.

## Validation rules

- There is one valid root AnimGraph.
- Graph IDs and variable IDs are non-zero and unique.
- A State Machine owns exactly one Entry node.
- Owned graphs reference a valid parent and owner node.
- Variable names start with a letter/underscore, contain only letters, digits,
  underscores, and are at most 64 characters.
- State-machine state names are unique.
- Numeric playback, blend and coordinate values must be finite and within each
  node's documented bounds.
- Clips must load and retarget to the target skeleton.

## Instance isolation

`AnimationInstance::Initialize` receives an immutable compiled graph and owns
all mutable data: playback clocks, state activation, transition elapsed time,
blend-space phase, Bool Blend weight, and parameter maps. Do not share one
instance across independently animated actors.

The scene bridge applies the resulting local skeletal pose as a transient
rendering override. It does not modify the source animation asset.

## Integration checklist

1. Add/assign an Animation Blueprint asset to an animated actor/component.
2. Enable playback on that component.
3. Ensure its target skeletal mesh supplies the expected skeleton.
4. Set parameters from game code or the Character Controller every update.
5. Recompile after editing the document; inspect the compiler diagnostic before
   entering Play-in-Editor.

## Test coverage

Focused tests live in `Tests/Scene/AnimationGraphTests.cpp` and cover registry
metadata, 1D/2D blending, sequence evaluation, Bool blend smoothing, nested
state machine compilation/evaluation, transition rules, document ownership,
variable persistence, and validation errors. Run:

```powershell
.\build\bin\Development\LumaTests.exe "[scene][animation]"
```

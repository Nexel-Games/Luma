# LABG change log

Record user-visible, compiler, runtime, serialization, and documentation
changes here whenever LABG work lands. Update the node catalog and relevant
guide in the same change; this log is the concise historical index, not a
replacement for those specifications.

## 2026-11-27 — core pose authoring expansion

- State-machine states now reserve `Entry` and expose distinct `Transition N`
  inputs for incoming transitions. Legacy transition links are normalized when
  a document is loaded.
- Added **Sequence Evaluator**: samples a clip at an explicit property time or
  Float Parameter time, without advancing its own playback clock.
- Added **Blend List by Bool**: cross-fades between False/True poses using a
  Boolean Parameter, default value, and authored blend time.
- Added focused animation graph tests for Sequence Evaluator and Bool Blend;
  the `[scene][animation]` suite passed after rebuilding.

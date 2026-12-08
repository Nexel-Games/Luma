# ABP_ThirdPersonLocomotion — authoring spec

Build this in the **Animation Blueprint editor** on the machine (not hand-authored:
a `.labg` must pass the LABG validator and the compiler diagnostic). Target
skeleton = your hero character's skeleton. Node names below match the LABG catalog
(`Documentation/LABG/NODE_CATALOG.md`).

## Parameters (document variables)
- `Speed` — **Float**. Ground speed in m/s. Set by the Character Controller.
- `IsMoving` — **Bool**. True when moving. Set by the Character Controller.

> Keep these names identical to `CharacterController.speedParameter` /
> `movingParameter` in `ThirdPerson.lscene` (default `Speed` / `IsMoving`).

## Option A — Blend Space 1D (recommended first; simplest, smooth)
Root AnimGraph:
```
[Blend Space 1D]  Parameter X = Speed
    samples:  X=0.0  -> Idle clip
              X=1.6  -> Walk clip
              X=3.5  -> Run  clip   (match X to each clip's real root speed)
        │ Pose
        ▼
[Animation Blueprint Output]
```
- Requires 2–64 unique X samples. Looping ON. This alone gives Idle→Walk→Run
  cross-blending driven purely by `Speed`. Start here — it is the fastest path to a
  visibly working animated character.

## Option B — State Machine (Unreal-style; use once A works)
Root AnimGraph: `[State Machine] → [Animation Blueprint Output]`.

Inside the State Machine:
```
[Entry] → Idle
Idle  (state pose: Sequence Player = Idle clip, Looping)
Moving(state pose: Blend Space 1D on Speed = Walk/Run,  or Walk Sequence Player)

Transitions:
  Idle  → Moving   rule: IsMoving == true            (Duration 0.15, Linear)
  Moving→ Idle     rule: IsMoving == false            (Duration 0.20, Linear)
```
- Each state pose graph ends in `Output Animation Pose`.
- Each transition rule graph: `[Bool Parameter: IsMoving]` → (optionally a NOT for
  the Moving→Idle edge) → `Can Enter Transition`.
- State names unique; exactly one `Entry`.

## Add jump/turn later
- Jump: a `Jump` Bool param + a Jump state (Sequence Player, non-looping) with
  transitions on grounded/falling (XGraph `is_grounded` / `is_falling` can feed it).
- Turn-in-place/strafe: move to **Blend Space 2D** (X = right/left, Y = forward).

## Verify
- Compiler diagnostic clean before Play (one valid root AnimGraph; unique non-zero
  IDs; State Machine has exactly one Entry; clips load and retarget to the target
  skeleton — see `Documentation/LABG/ASSETS_AND_RUNTIME.md`).
- `LumaTests.exe "[scene][animation]"` green.

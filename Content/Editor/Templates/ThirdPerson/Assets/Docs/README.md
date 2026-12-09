# Third Person — playable level scaffold

A ready-to-open level for a **third-person, animated character**. Open
`ThirdPerson.lscene` in the editor, fill the two asset placeholders, press Play.

## Files
- **`ThirdPerson.lscene`** — the level: sky, directional light, ground plane, a
  `PlayerCharacter` (skeletal mesh + Animation Blueprint + Character Controller),
  and a primary third-person camera. Loads as-is (placeholder character draws a
  cube until you set its mesh).
- **`ABP_ThirdPersonLocomotion.spec.md`** — how to build the locomotion Animation
  Blueprint in-editor.

## Fill the two placeholders (on the `PlayerCharacter` entity)
1. `MeshRenderer.mesh` → virtual path of the hero skeletal mesh you imported
   (e.g. `/Game/Characters/Hero/SK_Hero`). Extra parts → `additionalSkeletalMeshes`.
2. `AnimationBlueprint.blueprint` → virtual path of the ABP you author from the
   spec. Keep the Character Controller's `Speed`/`IsMoving` names matching the ABP.

## Import workflow (one skeleton, the rest animation-only)
Import **one** character with **skeleton + mesh** (auto-writes its `.lrig`), then
import every other locomotion clip **animation-only** (no skeleton, no mesh) — they
retarget onto the hero's Luma rig at compile time. Full steps, the current
capability audit, and the remaining runtime gaps (standalone-ABP system, real
follow camera) are in **`Task-Dos/THIRD_PERSON_PLAYABLE_LEVEL.md`**.

> Authored in a cloud session that can't build; verify in a machine session.
> Today this gives a character that **moves and animates in the editor**; a true
> spring-arm follow camera is the documented next step (Gap 2).

# Implementation Log

A running record of features built, for the documentation agent to turn into
official `documentation/` pages. Not the official docs. Newest first.

## Start Position actor (player spawn point)
- `StartPositionComponent` (Engine/Scene): `characterMesh`, `animationBlueprint`,
  `controllerGraph`, `inputAsset`, `defaultActionMap`, `moveSpeed`, `spawnOnPlay`.
  Registered as a built-in component ("Gameplay" category) and a built-in entity
  template ("Place Actors > Gameplay > Start Position", icon Skeleton).
- `StartPositionSpawnSystem` (Engine.StartPositionSpawn, order -100 so it runs
  before input/anim/physics OnPlayBegin): at play start it spawns a
  "PlayerCharacter" entity at each Start Position's transform, built as serialized
  component data (Transform, skeletal MeshRenderer, AnimationBlueprint, physics
  CharacterController, Input, XGraph) instantiated through the component registry
  — so Scene stays decoupled from the Input/XGraph modules that own some of them.
  The authored scene holds no placed character.
- Inspector drawer uses the AssetPicker for all four asset slots + an action-map
  dropdown.
- Design: one controller XGraph drives everything (movement/camera/jump/anim),
  organised with comment blocks (authoring convention, not enforced in code).

## Character Controller physics (capsule + gravity)
Commits `0484352d`, `a04165e4`.
- `CharacterControllerComponent` (Engine/Scene) gained an opt-in capsule:
  `usePhysics`, `capsuleHeight`, `capsuleRadius`, `capsuleOffset` (Vec3),
  `stepOffset`, `slopeLimitDeg`, `jumpSpeed`, `airControl`, plus transient
  `desiredMove`, `jumpRequested`, `grounded`, `physicsGoverned`.
- When a physics system is active, CRXSH's `PhysicsSceneSystem` adopts the
  component as a `KinematicCharacterController` (capsule): gravity, grounding,
  step-up, slope limit, wall sliding. It marks `physicsGoverned` so the simple
  mover (`Engine.CharacterController` in SceneSystems.cpp) stops integrating
  position and only supplies camera-relative input + facing. No physics system →
  old transform mover (no collision), so existing scenes are unchanged.
- Capsule Offset lifts the capsule relative to the entity (mesh origins are at
  the feet). Capsule spawns at `transform + offset`; transform tracks
  `capsule - offset`.
- Needs a collider on the ground (RigidBody or any collider component) for the
  capsule to stand on.

## Editor-wide asset picker + inspector dropdowns
Commits `30959ca9`, `a59fffe5`.
- New reusable Slate control `Slate::AssetPicker` (Engine/UI/Slate): thumbnail +
  searchable name-only dropdown (per-item thumbnails/icons) + Browse + Clear +
  drag-drop onto the thumbnail. Owns no data; caller supplies current value,
  candidate list and callbacks (`AssetPickerDesc`).
- Inspector adopts it for Animation Blueprint, XGraph and Input Actions via a
  shared `DrawAssetField` helper. Input component gained a custom drawer:
  Default Action Map is a dropdown of the `.linput`'s maps; Device Assignment is
  Auto/Manual. New panel hooks `listInputAssets`, `listActionMaps` (populated in
  EditorScreen).
- Character Controller drawer shows the capsule/gravity/offset fields.

## Mouse capture for play mode
Commit `34dd1ea9`.
- `Input::DesiredCursor()` (Engine/Input): a process-wide desired cursor the host
  applies to its window. The XGraph nodes `Set Cursor Visible` / `Set Input Mode`
  write it (hiding the cursor captures it for mouse-look). Reset on play
  start/stop by the InputSceneSystem.
- Editor: one pointer-lock decision per frame (shared with spin-box scrubbing);
  capture engages only while playing + focused and releases on Esc, so editing is
  never trapped. Standalone runtime captures whenever the running graph asks.

## XGraph Action Value connections
Commit `5bd45a1a`.
- The connection validator now lets an `ActionValue` output drive numeric / bool
  / vector inputs (it carries a concrete value at runtime), so a controller graph
  can wire a Move action straight into Add Movement Input.

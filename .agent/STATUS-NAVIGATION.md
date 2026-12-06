# STATUS — Navigation (Phase 01)

## Active task

Implement the `LumaNavigation` dependency behind the eight XGraph nodes in the
subsystem roadmap. The existing XGraph registry is authoritative for node
signatures.

## Completed foundation

- Added `Engine/Navigation`: deterministic X/Z grid generation from build bounds
  and obstacle volumes, agent-radius clearance, A* paths (including no diagonal
  corner cutting), nearest-point projection, reachable random samples and area
  cost scaling.
- Added initial bindings for all eight navigation nodes in
  `Engine/XGraph/src/Nodes/NavigationNodes.cpp`. A failed/unbuilt nav data set
  returns a real failure result; it does not synthesize a straight path.
- Tests in `Tests/Navigation/NavigationServiceTests.cpp` cover obstacle routing,
  unreachable goals, projection and deterministic sampling.
- `Scene` now owns a `NavigationWorld`; the XGraph bindings resolve navigation
  from `ExecutionContext::GetScene()` instead of a mutable process-global.
  Scene clones therefore begin with distinct derived navigation state.
- Added serializable, reflected and Add-Component-registered controls for Nav
  Mesh Bounds Volume, Navigation Modifier, Navigation Obstacle, Navigation
  Agent and Path Following. These establish the editor/scene contract; runtime
  geometry collection and follower execution are still pending.
- Added `BuildNavigation(Scene&)` and the `Engine.Navigation` scene system.
  At Play start it merges placed Nav Mesh Bounds Volumes, collects explicit
  Navigation Obstacles and excluding Modifiers in world space (including scale),
  then builds the scene-owned derived data. Play end clears it.
- Added `RequestNavigationMove` / `CancelNavigationMove` and `Engine.PathFollowing`.
  It calculates a real path from the scene service, advances waypoints and feeds
  normalized direction into the existing CharacterController system; no actor
  teleport path exists. Arrival, unreachable and stuck states update the native
  NavigationAgent runtime state.
- Added the CRXSH `NavigationGeometry` scene bridge. On Play start it rebuilds
  scene-owned navigation with static/kinematic Box, Sphere and Capsule collider
  blockers in world space (including non-uniform scale), ignores trigger and
  dynamic bodies, and does not turn broad thin box floors into walls.
- Added real navigation debug data export and a viewport Show > Navigation
  toggle. `DrawNavigationDebug` sends the actual generated cells through the
  existing depth-tested DebugDraw renderer (green walkable; red blocked).
- Added `NavigationLink` authoring. Links are collected into the generated
  data set and become directed or bidirectional A* edges, so paths can cross
  otherwise-separated walkable regions with an explicit traversal cost.

## Verification

- `Scripts/Build.ps1 -Target LumaTests -Configuration Development` completed
  after the navigation additions.
- `Scripts/Build.ps1 -Config Development` linked successfully after the editor
  released `LumaNavigation.dll`.
- `build/bin/Development/LumaTests.exe "[navigation]"`: 16 assertions in 3
  test cases passed (including scene isolation).
- `build/bin/Development/LumaTests.exe "[scene][components]"`: 151 assertions
  in 8 test cases passed.
- The navigation-generation source compiled and `LumaScene.dll` linked. A later
  full relink stopped because a newly reopened editor locked `LumaXGraph.dll`,
  `LumaCodeEditor.dll`, and several editor panels. The new scene-generation test
  therefore has not executed yet.
- `build/bin/Development/LumaTests.exe "[navigation]"`: 27 assertions in 5
  test cases passed. This includes Play-world isolation, scene build from placed
  volumes/obstacles and a path-following character arriving through the existing
  CharacterController. The test requests movement only after PIE starts, which
  confirms that transient path state is not leaked from authoring into runtime.
- `build/bin/Development/LumaTests.exe "[xgraph][bindings][navigation]"`: 35
  assertions passed. This invokes all eight Phase 01 navigation bindings against
  an `ApiContext` scene: rebuild, find path, path length/points, project,
  random reachable point, reachability and area cost. The broader `[navigation]`
  suite now passes 62 assertions in 6 cases.
- `LumaCRXSHIntegrationTests.exe "[crxsh][integration][navigation]"`: 5
  assertions passed; a static box collider blocks a path in the cloned Play
  world through the normal process-wide component/system registration route.
- Added the missing CRXSH `PhysicsWorld::applyForceAtWorldPoint` API required
  by existing PhysicsSceneSystem source; CRXSH, CRXSHEngine, XGraph and LumaTests
  linked successfully after it was implemented.
- `build/bin/Development/LumaTests.exe "[navigation]"`: 68 assertions in 7
  test cases passed, including the new separated-region navigation-link path.
- `build/bin/Development/LumaTests.exe "[scene][components]"`: 156 assertions
  in 8 test cases passed after registering the Navigation Link component.
- A repository-wrapper `LumaEditor` target build compiled and relinked the
  editor executable (timestamp 16:36). Its final Content/Editor copy step was
  still active at the checkpoint, so no clean process exit or visual launch is
  claimed yet.

## Not complete

This is not yet a complete Phase 01 subsystem. The service is scene-owned and
has bounds, obstacle, CRXSH blocker, link, XGraph, debug-overlay and
path-following integration. Multi-elevation generation, asynchronous rebuilds,
cost-area rasterization, local avoidance and visual play-mode validation remain.

## Next action

Finish dynamic rebuild scheduling without dropping CRXSH external blockers,
then add true multi-elevation surface generation and local crowd avoidance.
Launch the editor after its copy step exits to validate the Show > Navigation
overlay visually.

## Current build blocker

The repository-wrapper LumaEditor build has relinked the executable but is
currently held in its final `cmake -E copy_directory Content/Editor` step.
Wait for that process to exit before launching it; visual overlay validation is
still outstanding.

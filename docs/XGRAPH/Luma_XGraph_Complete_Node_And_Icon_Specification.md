# Luma Engine — XGraph Complete Icon & Node Specification

**Design proposal v1.0 | 2026-12-01 | Target: Luma Engine native XGraph visual scripting**

**Inventory:** 702 defined nodes across 42 categories and 292 reusable icon IDs across 9 groups. Each node has a purpose, typed input/output pins, node-specific inspector settings, graph context, release phase, and stable suggested node/icon IDs.

> **Important:** This is a recommended XGraph scope and implementation contract, not a statement that every listed feature already exists in Luma Engine. “All nodes” is inherently extensible: reflection and plugins will generate additional callable nodes as the engine grows. The catalog covers a broad engine baseline, including Luma-specific subsystem integration; it does not purport to enumerate every possible custom or third-party function.

## 1. Package contents

The deliverables are `Luma_XGraph_Complete_Node_And_Icon_Specification.md` (human-readable), `Luma_XGraph_Node_Registry.json` (machine-readable proposal registry), and `Luma_XGraph_Icon_Manifest.csv` (asset creation queue). No actual vector artwork is included; these documents specify the icons that should be drawn.

### XGraph asset and graph types

| Asset / graph | Purpose | Valid node families |
|---|---|---|
| XGraph Class | Actor, object, pawn and world gameplay | Events, functions, flow, engine APIs |
| XGraph Component | Reusable actor behaviors | Component events, member access, owner-safe actions |
| Level XGraph | Map-specific events and logic | Level/world events, actor/world operations |
| XGraph Interface | Contracts and function signatures | Interface declarations only, no instance state |
| XGraph Function Library | Reusable pure and impure functions | Function entry/return and valid call nodes |
| XGraph Macro Library | Reusable inline graph fragments | Macro entry/exit, local flow and supported values |
| Animation XGraph | Runtime animation plus pose compiler | Animation API and pose/state graph nodes by subgraph |
| UI Canvas Widget Graph | Widget lifecycle and interactions | UI event callbacks, UI-safe data and operations |
| Editor Utility Graph | Content tools and automation | Editor-only APIs with undo and file permissions |
| State Machine Subgraph | Gameplay/animation state transitions | State, transition, entry/exit and guarded logic |
| Domain graph adapters | Materials, Luma VFX, CRXSH, Water, Landscape, Lumenite | Dedicated bridge nodes; domain-native kernels stay in their own graph |

**File extension:** retain the existing Luma asset format if one exists; a potential `.lxgraph` class extension is a proposal, not an assigned requirement.

## 2. Core node contract and common properties

### Node kinds

| Code | Rules |
|---|---|
| `E / event` | No incoming Exec; exposes `Triggered:Exec` and typed event outputs. |
| `A / action` | Implicit `In:Exec` → `Then:Exec` unless explicit Exec outputs replace `Then`; must validate real action success. |
| `P / pure` | No Exec pins; no state mutation. May be reevaluated by optimizer. World queries remain potentially expensive. |
| `F / flow` | Use exactly the explicit execution pin schema in that row. Routing nodes decide downstream control. |
| `D / latent` | Has incoming `In:Exec`, asynchronous completion/failed/cancel branches; ownership and cancellation are mandatory. |
| `G / graph intrinsic` | Compiler-specified special form for function entry/return, macros, pose evaluation or state machines. |

**Pin notation:** `Param:Type` is a typed pin; `T`, `K`, `V`, `U` are constrained generics; `T?` is optional, `Array<T>`/`Set<T>`/`Map<K,V>` are containers, `Dynamic` represents selected signature-generated pins, `Exec` is an execution pin, and `—` indicates none. Named branches in the output column are execution outputs if typed `Exec`. All default values/labels must be validated against the native reflection metadata before registration.

**Common instance fields (inherited by every node):**

| Field | Type / default | Intended behavior |
|---|---|---|
| `nodeId` | `UUID` | Stable graph-instance ID |
| `nodeTypeId` | `Namespaced String` | Stable type registry ID |
| `schemaVersion` | `Int32=1` | Serialized node schema migration |
| `displayTitle` | `Localized Text` | Caption shown on graph |
| `iconId` | `IconRef` | Icon atlas lookup |
| `categoryPath` | `String` | Palette organization |
| `position` | `Vector2` | Graph-space location |
| `size` | `Vector2/Auto` | Graph visual bounds |
| `comment` | `String=empty` | Node comment and tooltip |
| `tint` | `ThemeColor` | Optional override with contrast control |
| `enabled` | `Bool=true` | Supported debug bypass policy |
| `compactMode` | `Bool=false` | Compact graph presentation |
| `breakpoint` | `Optional Breakpoint` | Debug expression and enabled flag |
| `advancedPinsVisible` | `Bool=false` | Optional pin visibility |
| `ownerGraphId` | `GraphId` | Owning graph identity |
| `creationSchemaHash` | `Hash` | Detect stale pin metadata |
| `pins` | `Array<PinDefinition>` | Per-pin metadata and default values |
| `properties` | `Map<String,TypedValue>` | Per-node fields listed in catalog |

### Pin metadata required for every node

`pinId`, `name`, `direction`, `typeId`, `containerKind`, `defaultValue`, `displayOrder`, `isExec`, `isConst`, `isReference`, `isAdvanced`, `isHidden`, `allowMultipleLinks`, `tooltip`, `connectedLinkIds`, `schemaVersion`, and wildcard `typeConstraints`. Inputs link from producer outputs; Exec links only to Exec. Use unique stable pin IDs rather than indexes, particularly for switch cases, macro parameters and sequence outputs.

### Inspector widget types

| Type | Recommended editor | Validation |
|---|---|---|
| Bool | Checkbox | Explicit true/false |
| Int32, Int64, Float, Double | Numeric field and slider | Min/max, precision, overflow, finite values |
| Seconds, Hz, Degrees, Radians | Numeric with unit label | Central engine unit policy |
| String, Name, Text | Text input or localization key picker | Length, duplicate names, localization keys |
| Enum, Flags | Dropdown / checklist | Current enum version |
| Vector2/3/4 | Axis numeric field set | Component validation |
| Rotator, Quat, Transform | Transform/rotation controls | Coordinate space and quaternion normalization |
| Color, LinearColor | Color picker (HDR for linear) | sRGB/linear conversion |
| AssetRef, SoftAssetRef | Content browser selector | Correct asset class and missing assets |
| ClassRef, InterfaceRef | Type picker | Class inheritance/interface implementation |
| PinSchema, StructRef | Typed member/pin editor | Unique stable IDs and compatible defaults |
| Array, Set, Map | Reorderable typed collection editor | Unique map keys and generic constraints |
| DelegateRef, FunctionRef | Callable picker | Exact callable signature |
| CurveRef, SplineRef, Bounds3 | Asset picker / domain control | Supported context and sampling space |

### Compiler and runtime invariants

- Execute all graph mutations through registered native function bindings shared with C++ and Lua, plus approved Python editor-tool bindings; avoid duplicating the engine API logic inside XGraph nodes.
- Reject mismatched type wires, unsafe casts, unbound API names, missing assets, unauthorized RPC, illegal editor-only nodes at runtime, stateful operations in pure graphs, and latent operations where suspension is forbidden.
- A pure node must be side-effect-free. Random nodes in this catalog require an explicit input `RandomStream` and return updated stream state; do **not** add a global random fallback while retaining `P` purity. Time and world read nodes need explicitly documented snapshot/re-evaluation behavior.
- A container-modifying `P` node returns a **new container value**. If the game variable should change, connect its output into `Set Variable`; do not silently mutate the input collection.
- Nodes returning `Applied`, `Success`, `Found`, `Valid`, `Queued` or a failure branch must propagate the actual native backend result. API calls without a live implementation must be disabled via capability flags with actionable compiler errors.
- Each latent task requires owner-lifetime handling, failure/cancellation semantics, teardown policy, and game-thread vs worker-thread affinity. Physics and render API calls should enqueue work to the correct engine phase; no unsynchronized direct access.
- An animation `Pose` connection is legal only in pose/state evaluation graph contexts; particle GPU kernels and shader graph values are not general XGraph control-flow types.
- All units (including world units per meter, handedness, angle convention, physics SI units and color encoding) must be declared in the core native type registry, not guessed from another engine.

## 3. Icon manifest — complete production list

The following 292 **reusable** icon IDs provide coverage of editor assets, tabs, commands, pin types, graph node families and status overlays. Do not create a separate picture for every node. Specialized overlays distinguish high-importance flow and event nodes while the remaining nodes reuse semantic family art.

**Recommended source:** 24×24 transparent vector SVG with a canonical `viewBox`, theme-colorized strokes (roughly 1.5–2 px at 24 px), and exports at 16/20/24/32/48/64 px. File mapping: `xg/foo` → `Content/Editor/Icons/XGraph/foo.svg`. Icons should be newly authored instead of copying a vendor’s graphic assets.

### Brand / assets (16 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/xgraph_editor` | Xgraph editor — brand / assets |
| `xg/xgraph_asset` | Xgraph asset — brand / assets |
| `xg/xgraph_class` | Xgraph class — brand / assets |
| `xg/xgraph_interface` | Xgraph interface — brand / assets |
| `xg/xgraph_macro_library` | Xgraph macro library — brand / assets |
| `xg/xgraph_function_library` | Xgraph function library — brand / assets |
| `xg/xgraph_component` | Xgraph component — brand / assets |
| `xg/xgraph_level` | Xgraph level — brand / assets |
| `xg/xgraph_animation` | Xgraph animation — brand / assets |
| `xg/xgraph_widget` | Xgraph widget — brand / assets |
| `xg/xgraph_data` | Xgraph data — brand / assets |
| `xg/xgraph_template` | Xgraph template — brand / assets |
| `xg/xgraph_override` | Xgraph override — brand / assets |
| `xg/xgraph_native` | Xgraph native — brand / assets |
| `xg/xgraph_generated` | Xgraph generated — brand / assets |
| `xg/xgraph_asset_missing` | Xgraph asset missing — brand / assets |

### Workspace / panels (18 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/graph` | Graph — workspace / panels |
| `xg/components` | Components — workspace / panels |
| `xg/graphs` | Graphs — workspace / panels |
| `xg/details` | Details — workspace / panels |
| `xg/defaults` | Defaults — workspace / panels |
| `xg/palette` | Palette — workspace / panels |
| `xg/my_blueprint` | My blueprint — workspace / panels |
| `xg/compiler_results` | Compiler results — workspace / panels |
| `xg/find_results` | Find results — workspace / panels |
| `xg/bookmarks` | Bookmarks — workspace / panels |
| `xg/debugger` | Debugger — workspace / panels |
| `xg/call_stack` | Call stack — workspace / panels |
| `xg/watch_window` | Watch window — workspace / panels |
| `xg/profiler` | Profiler — workspace / panels |
| `xg/breakpoints` | Breakpoints — workspace / panels |
| `xg/references` | References — workspace / panels |
| `xg/interface_browser` | Interface browser — workspace / panels |
| `xg/documentation` | Documentation — workspace / panels |

### File / runtime toolbar (22 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/new` | New — file / runtime toolbar |
| `xg/open` | Open — file / runtime toolbar |
| `xg/save` | Save — file / runtime toolbar |
| `xg/save_all` | Save all — file / runtime toolbar |
| `xg/browse` | Browse — file / runtime toolbar |
| `xg/refresh` | Refresh — file / runtime toolbar |
| `xg/compile` | Compile — file / runtime toolbar |
| `xg/compile_success` | Compile success — file / runtime toolbar |
| `xg/compile_warning` | Compile warning — file / runtime toolbar |
| `xg/compile_error` | Compile error — file / runtime toolbar |
| `xg/compile_pending` | Compile pending — file / runtime toolbar |
| `xg/play` | Play — file / runtime toolbar |
| `xg/pause` | Pause — file / runtime toolbar |
| `xg/stop` | Stop — file / runtime toolbar |
| `xg/simulate` | Simulate — file / runtime toolbar |
| `xg/step_into` | Step into — file / runtime toolbar |
| `xg/step_over` | Step over — file / runtime toolbar |
| `xg/step_out` | Step out — file / runtime toolbar |
| `xg/step_frame` | Step frame — file / runtime toolbar |
| `xg/reset` | Reset — file / runtime toolbar |
| `xg/rebuild` | Rebuild — file / runtime toolbar |
| `xg/hot_reload` | Hot reload — file / runtime toolbar |

### Graph navigation / authoring (48 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/home_frame_all` | Home frame all — graph navigation / authoring |
| `xg/frame_selection` | Frame selection — graph navigation / authoring |
| `xg/zoom_in` | Zoom in — graph navigation / authoring |
| `xg/zoom_out` | Zoom out — graph navigation / authoring |
| `xg/zoom_to_fit` | Zoom to fit — graph navigation / authoring |
| `xg/back` | Back — graph navigation / authoring |
| `xg/forward` | Forward — graph navigation / authoring |
| `xg/bookmark_add` | Bookmark add — graph navigation / authoring |
| `xg/bookmark_next` | Bookmark next — graph navigation / authoring |
| `xg/bookmark_previous` | Bookmark previous — graph navigation / authoring |
| `xg/search` | Search — graph navigation / authoring |
| `xg/find_references` | Find references — graph navigation / authoring |
| `xg/add_node` | Add node — graph navigation / authoring |
| `xg/add_comment` | Add comment — graph navigation / authoring |
| `xg/add_reroute` | Add reroute — graph navigation / authoring |
| `xg/duplicate` | Duplicate — graph navigation / authoring |
| `xg/cut` | Cut — graph navigation / authoring |
| `xg/copy` | Copy — graph navigation / authoring |
| `xg/paste` | Paste — graph navigation / authoring |
| `xg/delete` | Delete — graph navigation / authoring |
| `xg/rename` | Rename — graph navigation / authoring |
| `xg/align_left` | Align left — graph navigation / authoring |
| `xg/align_center` | Align center — graph navigation / authoring |
| `xg/align_right` | Align right — graph navigation / authoring |
| `xg/align_top` | Align top — graph navigation / authoring |
| `xg/align_middle` | Align middle — graph navigation / authoring |
| `xg/align_bottom` | Align bottom — graph navigation / authoring |
| `xg/distribute_horizontal` | Distribute horizontal — graph navigation / authoring |
| `xg/distribute_vertical` | Distribute vertical — graph navigation / authoring |
| `xg/straighten_wires` | Straighten wires — graph navigation / authoring |
| `xg/collapse_nodes` | Collapse nodes — graph navigation / authoring |
| `xg/expand_nodes` | Expand nodes — graph navigation / authoring |
| `xg/convert_to_macro` | Convert to macro — graph navigation / authoring |
| `xg/convert_to_function` | Convert to function — graph navigation / authoring |
| `xg/promote_to_variable` | Promote to variable — graph navigation / authoring |
| `xg/split_struct_pin` | Split struct pin — graph navigation / authoring |
| `xg/recombine_struct_pin` | Recombine struct pin — graph navigation / authoring |
| `xg/hide_unconnected_pins` | Hide unconnected pins — graph navigation / authoring |
| `xg/show_all_pins` | Show all pins — graph navigation / authoring |
| `xg/add_pin` | Add pin — graph navigation / authoring |
| `xg/remove_pin` | Remove pin — graph navigation / authoring |
| `xg/pin_default` | Pin default — graph navigation / authoring |
| `xg/node_favorite` | Node favorite — graph navigation / authoring |
| `xg/node_deprecated` | Node deprecated — graph navigation / authoring |
| `xg/node_experimental` | Node experimental — graph navigation / authoring |
| `xg/node_pure` | Node pure — graph navigation / authoring |
| `xg/node_async_badge` | Node async badge — graph navigation / authoring |
| `xg/node_authority` | Node authority — graph navigation / authoring |

### Pin types / wiring (47 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/pin_exec` | Pin exec — pin types / wiring |
| `xg/pin_bool` | Pin bool — pin types / wiring |
| `xg/pin_int32` | Pin int32 — pin types / wiring |
| `xg/pin_int64` | Pin int64 — pin types / wiring |
| `xg/pin_float` | Pin float — pin types / wiring |
| `xg/pin_double` | Pin double — pin types / wiring |
| `xg/pin_string` | Pin string — pin types / wiring |
| `xg/pin_name` | Pin name — pin types / wiring |
| `xg/pin_text` | Pin text — pin types / wiring |
| `xg/pin_enum` | Pin enum — pin types / wiring |
| `xg/pin_byte` | Pin byte — pin types / wiring |
| `xg/pin_vector2` | Pin vector2 — pin types / wiring |
| `xg/pin_vector3` | Pin vector3 — pin types / wiring |
| `xg/pin_vector4` | Pin vector4 — pin types / wiring |
| `xg/pin_rotator` | Pin rotator — pin types / wiring |
| `xg/pin_quaternion` | Pin quaternion — pin types / wiring |
| `xg/pin_transform` | Pin transform — pin types / wiring |
| `xg/pin_color` | Pin color — pin types / wiring |
| `xg/pin_linear_color` | Pin linear color — pin types / wiring |
| `xg/pin_object` | Pin object — pin types / wiring |
| `xg/pin_actor` | Pin actor — pin types / wiring |
| `xg/pin_component` | Pin component — pin types / wiring |
| `xg/pin_class` | Pin class — pin types / wiring |
| `xg/pin_interface` | Pin interface — pin types / wiring |
| `xg/pin_asset` | Pin asset — pin types / wiring |
| `xg/pin_struct` | Pin struct — pin types / wiring |
| `xg/pin_array` | Pin array — pin types / wiring |
| `xg/pin_set` | Pin set — pin types / wiring |
| `xg/pin_map` | Pin map — pin types / wiring |
| `xg/pin_optional` | Pin optional — pin types / wiring |
| `xg/pin_variant` | Pin variant — pin types / wiring |
| `xg/pin_wildcard` | Pin wildcard — pin types / wiring |
| `xg/pin_soft_ref` | Pin soft ref — pin types / wiring |
| `xg/pin_delegate` | Pin delegate — pin types / wiring |
| `xg/pin_tag` | Pin tag — pin types / wiring |
| `xg/pin_handle` | Pin handle — pin types / wiring |
| `xg/pin_pose` | Pin pose — pin types / wiring |
| `xg/pin_texture` | Pin texture — pin types / wiring |
| `xg/pin_material` | Pin material — pin types / wiring |
| `xg/pin_curve` | Pin curve — pin types / wiring |
| `xg/pin_spline` | Pin spline — pin types / wiring |
| `xg/pin_sound` | Pin sound — pin types / wiring |
| `xg/pin_data` | Pin data — pin types / wiring |
| `xg/pin_error` | Pin error — pin types / wiring |
| `xg/pin_connected` | Pin connected — pin types / wiring |
| `xg/pin_disconnected` | Pin disconnected — pin types / wiring |
| `xg/pin_break_link` | Pin break link — pin types / wiring |

### Node families (51 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/node_event` | Node event — node families |
| `xg/node_flow` | Node flow — node families |
| `xg/node_function` | Node function — node families |
| `xg/node_macro` | Node macro — node families |
| `xg/node_variable_get` | Node variable get — node families |
| `xg/node_variable_set` | Node variable set — node families |
| `xg/node_constant` | Node constant — node families |
| `xg/node_math` | Node math — node families |
| `xg/node_comparison` | Node comparison — node families |
| `xg/node_logic` | Node logic — node families |
| `xg/node_conversion` | Node conversion — node families |
| `xg/node_string` | Node string — node families |
| `xg/node_collection` | Node collection — node families |
| `xg/node_struct` | Node struct — node families |
| `xg/node_object` | Node object — node families |
| `xg/node_actor` | Node actor — node families |
| `xg/node_component` | Node component — node families |
| `xg/node_transform` | Node transform — node families |
| `xg/node_input` | Node input — node families |
| `xg/node_character` | Node character — node families |
| `xg/node_camera` | Node camera — node families |
| `xg/node_physics` | Node physics — node families |
| `xg/node_collision` | Node collision — node families |
| `xg/node_ai` | Node ai — node families |
| `xg/node_navigation` | Node navigation — node families |
| `xg/node_animation` | Node animation — node families |
| `xg/node_material` | Node material — node families |
| `xg/node_render` | Node render — node families |
| `xg/node_lighting` | Node lighting — node families |
| `xg/node_vfx` | Node vfx — node families |
| `xg/node_audio` | Node audio — node families |
| `xg/node_ui` | Node ui — node families |
| `xg/node_network` | Node network — node families |
| `xg/node_save` | Node save — node families |
| `xg/node_asset` | Node asset — node families |
| `xg/node_world` | Node world — node families |
| `xg/node_time` | Node time — node families |
| `xg/node_random` | Node random — node families |
| `xg/node_debug` | Node debug — node families |
| `xg/node_editor` | Node editor — node families |
| `xg/node_script` | Node script — node families |
| `xg/node_water` | Node water — node families |
| `xg/node_landscape` | Node landscape — node families |
| `xg/node_procedural` | Node procedural — node families |
| `xg/node_tag` | Node tag — node families |
| `xg/node_gameplay` | Node gameplay — node families |
| `xg/node_cinematic` | Node cinematic — node families |
| `xg/node_data` | Node data — node families |
| `xg/node_async` | Node async — node families |
| `xg/node_state` | Node state — node families |
| `xg/node_geometry` | Node geometry — node families |

### Signatures / overlays (41 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/event_begin_play` | Event begin play — signatures / overlays |
| `xg/event_tick` | Event tick — signatures / overlays |
| `xg/event_end_play` | Event end play — signatures / overlays |
| `xg/event_overlap` | Event overlap — signatures / overlays |
| `xg/event_hit` | Event hit — signatures / overlays |
| `xg/event_input_action` | Event input action — signatures / overlays |
| `xg/event_custom` | Event custom — signatures / overlays |
| `xg/branch` | Branch — signatures / overlays |
| `xg/sequence` | Sequence — signatures / overlays |
| `xg/switch` | Switch — signatures / overlays |
| `xg/for_loop` | For loop — signatures / overlays |
| `xg/foreach_loop` | Foreach loop — signatures / overlays |
| `xg/while_loop` | While loop — signatures / overlays |
| `xg/do_once` | Do once — signatures / overlays |
| `xg/gate` | Gate — signatures / overlays |
| `xg/delay` | Delay — signatures / overlays |
| `xg/timeline` | Timeline — signatures / overlays |
| `xg/select` | Select — signatures / overlays |
| `xg/reroute` | Reroute — signatures / overlays |
| `xg/comment` | Comment — signatures / overlays |
| `xg/function_entry` | Function entry — signatures / overlays |
| `xg/function_return` | Function return — signatures / overlays |
| `xg/macro_entry` | Macro entry — signatures / overlays |
| `xg/macro_exit` | Macro exit — signatures / overlays |
| `xg/interface_message` | Interface message — signatures / overlays |
| `xg/cast` | Cast — signatures / overlays |
| `xg/validity_check` | Validity check — signatures / overlays |
| `xg/async_completed` | Async completed — signatures / overlays |
| `xg/async_failed` | Async failed — signatures / overlays |
| `xg/warning_badge` | Warning badge — signatures / overlays |
| `xg/error_badge` | Error badge — signatures / overlays |
| `xg/breakpoint` | Breakpoint — signatures / overlays |
| `xg/breakpoint_disabled` | Breakpoint disabled — signatures / overlays |
| `xg/execution_pulse` | Execution pulse — signatures / overlays |
| `xg/network_server` | Network server — signatures / overlays |
| `xg/network_client` | Network client — signatures / overlays |
| `xg/network_multicast` | Network multicast — signatures / overlays |
| `xg/thread_main` | Thread main — signatures / overlays |
| `xg/thread_worker` | Thread worker — signatures / overlays |
| `xg/sync_lock` | Sync lock — signatures / overlays |
| `xg/missing_binding` | Missing binding — signatures / overlays |

### Members / graph states (26 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/var_local` | Var local — members / graph states |
| `xg/var_member` | Var member — members / graph states |
| `xg/var_static` | Var static — members / graph states |
| `xg/var_constant` | Var constant — members / graph states |
| `xg/var_readonly` | Var readonly — members / graph states |
| `xg/var_private` | Var private — members / graph states |
| `xg/var_protected` | Var protected — members / graph states |
| `xg/var_public` | Var public — members / graph states |
| `xg/var_replication` | Var replication — members / graph states |
| `xg/var_transient` | Var transient — members / graph states |
| `xg/var_savegame` | Var savegame — members / graph states |
| `xg/var_exposed` | Var exposed — members / graph states |
| `xg/var_watch` | Var watch — members / graph states |
| `xg/func_public` | Func public — members / graph states |
| `xg/func_private` | Func private — members / graph states |
| `xg/func_override` | Func override — members / graph states |
| `xg/func_pure` | Func pure — members / graph states |
| `xg/func_latent` | Func latent — members / graph states |
| `xg/func_rpc` | Func rpc — members / graph states |
| `xg/dispatcher` | Dispatcher — members / graph states |
| `xg/interface` | Interface — members / graph states |
| `xg/state_entry` | State entry — members / graph states |
| `xg/state_exit` | State exit — members / graph states |
| `xg/state_transition` | State transition — members / graph states |
| `xg/state_any` | State any — members / graph states |
| `xg/state_final` | State final — members / graph states |

### Validation / statuses (23 icons)

| Exact icon ID / filename stem | Description |
|---|---|
| `xg/status_info` | Status info — validation / statuses |
| `xg/status_warning` | Status warning — validation / statuses |
| `xg/status_error` | Status error — validation / statuses |
| `xg/status_success` | Status success — validation / statuses |
| `xg/status_unavailable` | Status unavailable — validation / statuses |
| `xg/status_deprecated` | Status deprecated — validation / statuses |
| `xg/status_experimental` | Status experimental — validation / statuses |
| `xg/status_readonly` | Status readonly — validation / statuses |
| `xg/status_dirty` | Status dirty — validation / statuses |
| `xg/status_locked` | Status locked — validation / statuses |
| `xg/status_offline` | Status offline — validation / statuses |
| `xg/status_compile_blocked` | Status compile blocked — validation / statuses |
| `xg/status_pin_type_mismatch` | Status pin type mismatch — validation / statuses |
| `xg/status_cycle` | Status cycle — validation / statuses |
| `xg/status_unreachable` | Status unreachable — validation / statuses |
| `xg/status_dead_node` | Status dead node — validation / statuses |
| `xg/status_missing_asset` | Status missing asset — validation / statuses |
| `xg/status_missing_type` | Status missing type — validation / statuses |
| `xg/status_permission` | Status permission — validation / statuses |
| `xg/status_thread_violation` | Status thread violation — validation / statuses |
| `xg/status_nondeterministic` | Status nondeterministic — validation / statuses |
| `xg/status_reentrancy` | Status reentrancy — validation / statuses |
| `xg/status_breaking_change` | Status breaking change — validation / statuses |

**Dynamic state overlays:** `warning_badge`, `error_badge`, `breakpoint`, `node_async`, `network_server`, `network_client`, `node_authority` and `missing_binding` compose over family glyphs; do not hand-paint every combination. Graph color and pin shape must provide redundant cues for accessibility. Implement hover, active, disabled and selected theme variants in style tokens.

## 4. Master node catalog

**How to read:** Every row identifies node purpose, typed input pins, typed output pins and **node-specific inspector settings**. Common properties from Section 2 apply to every row. The JSON registry includes its stable `nodeTypeId`, the exact `iconId` and graph/phase metadata. `A` and `D` nodes include incoming Exec connections under the contract above. `F`/`G` nodes follow their explicit signatures.

### 4.1 Lifecycle and engine events (23 nodes)

**Family icon:** `xg/node_event` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Begin Play** (`E`) | Initializes an instance | `—` | `Triggered:Exec` | `RunOnce:Bool=true` |
| **End Play** (`E`) | Signals teardown | `—` | `Triggered:Exec; Reason:EndReason` | `FireOnDestroy:Bool=true` |
| **Tick** (`E`) | Triggers every enabled update | `—` | `Triggered:Exec; DeltaSeconds:Float` | `TickGroup:Enum=PostPhysics; Interval:Seconds=0; RunWhenPaused:Bool=false` |
| **Fixed Tick** (`E`) | Runs fixed-step update | `—` | `Triggered:Exec; FixedDelta:Float; Step:Int64` | `Frequency:Hz=60; MaxCatchUp:Int32=4` |
| **Begin Overlap** (`E`) | Detects overlap enter | `—` | `Triggered:Exec; Other:ActorRef; Component:ComponentRef` | `Source:ComponentRef; IncludeTriggers:Bool=true` |
| **End Overlap** (`E`) | Detects overlap exit | `—` | `Triggered:Exec; Other:ActorRef` | `Source:ComponentRef` |
| **Hit** (`E`) | Handles physics contact | `—` | `Triggered:Exec; Hit:HitResult` | `Source:ComponentRef; MinImpulse:Float=0` |
| **Spawned Actor** (`E`) | Receives actor spawn | `—` | `Triggered:Exec; Actor:ActorRef` | `ClassFilter:ClassRef?` |
| **Destroyed Actor** (`E`) | Receives actor destruction | `—` | `Triggered:Exec; Actor:ActorRef` | `ClassFilter:ClassRef?` |
| **Possessed** (`E`) | Pawn controller assigned | `—` | `Triggered:Exec; Controller:ControllerRef` | `AuthorityOnly:Bool=true` |
| **Unpossessed** (`E`) | Pawn controller detached | `—` | `Triggered:Exec; Controller:ControllerRef` | `AuthorityOnly:Bool=true` |
| **World Ready** (`E`) | World starts gameplay | `—` | `Triggered:Exec; World:WorldRef` | `WorldFilter:AssetRef?` |
| **Level Loaded** (`E`) | Streamed level active | `—` | `Triggered:Exec; Level:LevelRef` | `LevelFilter:AssetRef?` |
| **Level Unloaded** (`E`) | Streamed level removed | `—` | `Triggered:Exec; Level:LevelRef` | `LevelFilter:AssetRef?` |
| **Component Activated** (`E`) | Component activation signal | `—` | `Triggered:Exec; Component:ComponentRef` | `Source:ComponentRef` |
| **Component Deactivated** (`E`) | Component deactivation signal | `—` | `Triggered:Exec; Component:ComponentRef` | `Source:ComponentRef` |
| **Application Focus Changed** (`E`) | OS input focus update | `—` | `Triggered:Exec; Focused:Bool` | `EditorPreview:Bool=false` |
| **Game Pause Changed** (`E`) | Simulation pause event | `—` | `Triggered:Exec; Paused:Bool` | `—` |
| **Custom Event** (`E`) | User-defined event entry | `—` | `Triggered:Exec; Args:Dynamic` | `EventName:Name; Parameters:PinSchema; Access:Public/Private` |
| **Receive Dispatcher** (`E`) | Invokes bound event handler | `—` | `Triggered:Exec; Payload:Dynamic` | `Dispatcher:DelegateRef; AutoUnbind:Bool=true` |
| **Interface Event** (`E`) | Implements interface entry | `—` | `Triggered:Exec; Args:Dynamic` | `Interface:InterfaceRef; Function:Name` |
| **Property Changed** (`E`) | Observes a property change | `—` | `Triggered:Exec; Old:T; New:T` | `Member:PropertyPath; NotifyOnly:Bool=true` |
| **Timer Fired** (`E`) | Named timer callback | `—` | `Triggered:Exec; Handle:TimerHandle` | `TimerName:Name` |

### 4.2 Flow and execution (22 nodes)

**Family icon:** `xg/node_flow` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Branch** (`F`) | Routes conditional execution | `In:Exec; Condition:Bool` | `True:Exec; False:Exec` | `Default:Bool=false` |
| **Sequence** (`F`) | Runs ordered outputs | `In:Exec` | `Then[N]:Exec` | `Count:Int32=2; MaxCount:Int32=32` |
| **Switch Integer** (`F`) | Dispatches integer cases | `In:Exec; Value:Int32` | `Case[N]:Exec; Default:Exec` | `Cases:IntList; IncludeDefault:Bool=true` |
| **Switch String** (`F`) | Dispatches string cases | `In:Exec; Value:String` | `Case[N]:Exec; Default:Exec` | `Cases:StringList; CaseSensitive:Bool=true` |
| **Switch Enum** (`F`) | Dispatches enum cases | `In:Exec; Value:Enum` | `Case[N]:Exec; Default:Exec` | `EnumType:TypeRef; IncludeDefault:Bool=true` |
| **Switch Gameplay Tag** (`F`) | Matches tags | `In:Exec; Tag:GameplayTag` | `Case[N]:Exec; Default:Exec` | `Tags:TagList; MatchParents:Bool=false` |
| **Select** (`P`) | Selects a pure typed output | `Index:Int32; Options:T[N]` | `Value:T` | `ElementType:TypeRef; Count:Int32=2` |
| **Select Bool** (`P`) | Chooses boolean-dependent value | `Condition:Bool; A:T; B:T` | `Value:T` | `Type:TypeRef` |
| **For Loop** (`F`) | Iterates over a range | `In:Exec; First:Int32; Last:Int32` | `Body:Exec; Index:Int32; Completed:Exec` | `Step:Int32=1; MaxIterations:Int32=100000` |
| **For Each** (`F`) | Iterates a typed array | `In:Exec; Items:Array<T>` | `Body:Exec; Item:T; Index:Int32; Completed:Exec` | `Mutation:Snapshot` |
| **For Each With Break** (`F`) | Iterates until scoped break | `In:Exec; Items:Array<T>; Break:Exec` | `Body:Exec; Item:T; Index:Int32; Completed:Exec` | `Mutation:Snapshot` |
| **While Loop** (`F`) | Repeats conditionally | `In:Exec; Condition:Bool` | `Body:Exec; Completed:Exec` | `MaxIterations:Int32=100000` |
| **Do Once** (`F`) | Allows first invocation | `In:Exec; Reset:Exec` | `Completed:Exec` | `StartClosed:Bool=false` |
| **Do N** (`F`) | Limits invocation count | `In:Exec; Reset:Exec; Limit:Int32` | `Completed:Exec; Count:Int32` | `Limit:Int32=1` |
| **Gate** (`F`) | Allows flow when open | `Enter:Exec; Open:Exec; Close:Exec; Toggle:Exec` | `Exit:Exec` | `StartOpen:Bool=true` |
| **Flip Flop** (`F`) | Alternates outputs | `In:Exec` | `A:Exec; B:Exec; IsA:Bool` | `StartWithA:Bool=true` |
| **Multi Gate** (`F`) | Cycles through execution outputs | `In:Exec; Reset:Exec` | `Out[N]:Exec` | `Count:Int32=2; Random:Bool=false; Loop:Bool=false` |
| **Once Per Frame** (`F`) | Suppresses repeat activations per frame | `In:Exec` | `Then:Exec` | `Scope:Instance/Graph` |
| **Is Valid Flow** (`F`) | Branches based on object handle | `In:Exec; Target:ObjectRef` | `Valid:Exec; Invalid:Exec` | `PendingDestroyInvalid:Bool=true` |
| **Try Cast Flow** (`F`) | Safe object type cast | `In:Exec; Object:ObjectRef` | `Success:Exec; Failed:Exec; Typed:T?` | `Class:ClassRef` |
| **Early Return** (`F`) | Terminates current function | `In:Exec; Values:Dynamic` | `—` | `ReturnSchema:PinSchema` |
| **Execution Barrier** (`F`) | Joins ordered flow inputs | `In[N]:Exec` | `Completed:Exec` | `Count:Int32=2; Reset:AfterFire` |

### 4.3 Functions, macros and signals (15 nodes)

**Family icon:** `xg/node_function` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Function Entry** (`G`) | Creates entry pins | `—` | `Then:Exec; Parameters:Dynamic` | `Name:Name; Visibility:Public/Protected/Private; Inputs:PinSchema` |
| **Function Return** (`G`) | Returns typed outputs | `In:Exec; Values:Dynamic` | `—` | `Outputs:PinSchema` |
| **Call Function** (`A`) | Invokes graph/native function | `In:Exec; Target:ObjectRef?; Args:Dynamic` | `Then:Exec; Returns:Dynamic` | `Function:FunctionId; Dispatch:Virtual/Static` |
| **Pure Function Call** (`P`) | Evaluates pure callable | `Target:ObjectRef?; Args:Dynamic` | `Result:Dynamic` | `Function:FunctionId; Cache:PerEvaluation` |
| **Macro Entry** (`G`) | Defines macro input ports | `—` | `Ports:Dynamic` | `Inputs:PinSchema` |
| **Macro Exit** (`G`) | Defines macro output ports | `Ports:Dynamic` | `—` | `Outputs:PinSchema` |
| **Call Macro** (`G`) | Expands reusable macro | `Ports:Dynamic` | `Ports:Dynamic` | `Graph:GraphId; Expansion:CompileTime` |
| **Collapsed Graph** (`G`) | Collapses local subgraph | `Ports:Dynamic` | `Ports:Dynamic` | `Graph:GraphId; Collapsed:Bool=true` |
| **Call Parent Function** (`A`) | Executes superclass implementation | `In:Exec; Args:Dynamic` | `Then:Exec; Returns:Dynamic` | `Function:FunctionId` |
| **Call Interface** (`A`) | Sends typed interface message | `In:Exec; Target:ObjectRef; Args:Dynamic` | `Then:Exec; Implemented:Bool; Result:Dynamic` | `Interface:InterfaceRef; Method:Name` |
| **Bind Dispatcher** (`A`) | Registers delegate subscriber | `In:Exec; Dispatcher:DelegateRef; Handler:DelegateRef` | `Then:Exec; Handle:SubscriptionHandle` | `Unique:Bool=true` |
| **Unbind Dispatcher** (`A`) | Removes subscription | `In:Exec; Handle:SubscriptionHandle` | `Then:Exec; Removed:Bool` | `RemoveAll:Bool=false` |
| **Broadcast Dispatcher** (`A`) | Emits delegate signal | `In:Exec; Dispatcher:DelegateRef; Args:Dynamic` | `Then:Exec` | `Delivery:Sync` |
| **Make Delegate** (`P`) | Produces typed delegate | `Target:ObjectRef; Function:FunctionRef` | `Delegate:DelegateRef` | `Signature:DelegateType` |
| **Invoke Delegate** (`A`) | Calls bound delegate | `In:Exec; Delegate:DelegateRef; Args:Dynamic` | `Then:Exec; Called:Bool` | `IgnoreUnbound:Bool=true` |

### 4.4 Variables, literals and type operations (28 nodes)

**Family icon:** `xg/node_variable_get` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Get Variable** (`P`) | Reads member, local or world variable | `Target:ObjectRef?` | `Value:T` | `Symbol:SymbolId; Scope:Local/Instance/Class/World` |
| **Set Variable** (`A`) | Writes member, local or world variable | `Value:T; Target:ObjectRef?` | `Assigned:T` | `Symbol:SymbolId; Scope:Local/Instance/Class/World; Notify:Bool=true` |
| **Get Class Default** (`P`) | Reads class default value | `Class:ClassRef` | `Value:T` | `Member:PropertyPath` |
| **Literal Bool** (`P`) | Boolean constant | `—` | `Value:Bool` | `Value:Bool=false` |
| **Literal Int** (`P`) | Signed integer constant | `—` | `Value:Int64` | `Value:Int64=0; Width:Int32/Int64` |
| **Literal Float** (`P`) | Floating-point constant | `—` | `Value:Double` | `Value:Double=0; Precision:Float/Double` |
| **Literal String** (`P`) | Raw string constant | `—` | `Value:String` | `Text:String=''; Multiline:Bool=false` |
| **Literal Name** (`P`) | Interned name constant | `—` | `Value:Name` | `Value:Name=None` |
| **Literal Text** (`P`) | Localized text constant | `—` | `Value:Text` | `Namespace:String; Key:String; Source:String` |
| **Literal Vector2** (`P`) | 2D numeric tuple | `—` | `Value:Vector2` | `X:Double=0; Y:Double=0` |
| **Literal Vector3** (`P`) | 3D numeric tuple | `—` | `Value:Vector3` | `X:Double=0; Y:Double=0; Z:Double=0` |
| **Literal Vector4** (`P`) | 4D numeric tuple | `—` | `Value:Vector4` | `X:Double=0; Y:Double=0; Z:Double=0; W:Double=0` |
| **Literal Rotator** (`P`) | Euler orientation constant | `—` | `Value:Rotator` | `Pitch:Degrees=0; Yaw:Degrees=0; Roll:Degrees=0` |
| **Literal Quaternion** (`P`) | Quaternion orientation | `—` | `Value:Quat` | `X:Double=0; Y:Double=0; Z:Double=0; W:Double=1` |
| **Literal Transform** (`P`) | Translation, orientation, scale | `—` | `Value:Transform` | `Translation:Vector3; Rotation:Quat; Scale:Vector3=(1,1,1)` |
| **Literal Color** (`P`) | RGBA color constant | `—` | `Value:Color` | `R:Byte=255; G:Byte=255; B:Byte=255; A:Byte=255` |
| **Literal Linear Color** (`P`) | HDR linear color constant | `—` | `Value:LinearColor` | `R:Float=1; G:Float=1; B:Float=1; A:Float=1` |
| **Literal Gameplay Tag** (`P`) | Tag asset/key constant | `—` | `Value:GameplayTag` | `Tag:GameplayTag` |
| **Get Self** (`P`) | Returns owning object | `—` | `Self:ObjectRef` | `—` |
| **Get World** (`P`) | Gets world context | `Context:ObjectRef?` | `World:WorldRef` | `Preview:Bool=false` |
| **Get Owner** (`P`) | Gets component or actor owner | `Object:ObjectRef` | `Owner:ActorRef?` | `—` |
| **Get Object Class** (`P`) | Runtime type information | `Object:ObjectRef` | `Class:ClassRef` | `—` |
| **Is Valid** (`P`) | Checks liveness of a reference | `Object:ObjectRef?` | `Valid:Bool` | `PendingDestroyInvalid:Bool=true` |
| **Cast Object** (`P`) | Safely obtains typed reference | `Object:ObjectRef` | `Cast:T?; Success:Bool` | `Class:ClassRef` |
| **Implements Interface** (`P`) | Checks interface contract | `Object:ObjectRef; Interface:InterfaceRef` | `HasInterface:Bool` | `—` |
| **Class Is Child Of** (`P`) | Tests class derivation | `Child:ClassRef; Parent:ClassRef` | `Result:Bool` | `—` |
| **Make Optional** (`P`) | Constructs optional value | `Value:T` | `Optional:Optional<T>` | `HasValue:Bool=true` |
| **Unwrap Optional** (`P`) | Safely reads optional value | `Value:Optional<T>; Fallback:T` | `Output:T; HasValue:Bool` | `—` |

### 4.5 Boolean, comparison and conversions (22 nodes)

**Family icon:** `xg/node_logic` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Boolean AND** (`P`) | Logical conjunction | `A:Bool; B:Bool` | `Result:Bool` | `—` |
| **Boolean OR** (`P`) | Logical disjunction | `A:Bool; B:Bool` | `Result:Bool` | `—` |
| **Boolean NOT** (`P`) | Logical inversion | `A:Bool` | `Result:Bool` | `—` |
| **Boolean XOR** (`P`) | Exclusive OR | `A:Bool; B:Bool` | `Result:Bool` | `—` |
| **Equal** (`P`) | Compares same-type values | `A:T; B:T` | `Equal:Bool` | `Mode:Exact/Semantic` |
| **Not Equal** (`P`) | Tests inequality | `A:T; B:T` | `Different:Bool` | `Mode:Exact/Semantic` |
| **Less Than** (`P`) | Numeric comparison | `A:Number; B:Number` | `Result:Bool` | `—` |
| **Less Equal** (`P`) | Inclusive numeric comparison | `A:Number; B:Number` | `Result:Bool` | `—` |
| **Greater Than** (`P`) | Numeric comparison | `A:Number; B:Number` | `Result:Bool` | `—` |
| **Greater Equal** (`P`) | Inclusive numeric comparison | `A:Number; B:Number` | `Result:Bool` | `—` |
| **In Range** (`P`) | Tests inclusive numeric bounds | `Value:Number; Min:Number; Max:Number` | `Result:Bool` | `IncludeMin:Bool=true; IncludeMax:Bool=true` |
| **Nearly Equal** (`P`) | Floating-point equality with tolerance | `A:Double; B:Double; Tolerance:Double` | `Equal:Bool` | `RelativeTolerance:Double=0` |
| **Clamp** (`P`) | Restricts numeric value | `Value:Number; Min:Number; Max:Number` | `Result:Number` | `SwapBounds:Bool=false` |
| **Convert Numeric** (`P`) | Converts number with explicit policy | `Value:Number` | `Converted:Number; Overflow:Bool` | `Target:NumericType; Rounding:Truncate/Round; Overflow:Error/Clamp` |
| **Value To String** (`P`) | Converts supported typed value | `Value:Any` | `Text:String` | `Format:FormatSpec` |
| **Parse Number** (`P`) | Parses numeric text | `Text:String` | `Value:Double; Success:Bool` | `Locale:Invariant` |
| **String To Name** (`P`) | Interns text key | `Text:String` | `Name:Name` | `Normalize:Bool=true` |
| **Name To String** (`P`) | Expands interned name | `Name:Name` | `Text:String` | `—` |
| **String To Text** (`P`) | Converts to localized text object | `Text:String` | `Value:Text` | `Namespace:String; Key:String` |
| **Text To String** (`P`) | Flattens display text | `Text:Text` | `Value:String` | `Culture:Current` |
| **Enum To String** (`P`) | Gets enum display label | `Value:Enum` | `Text:String` | `DisplayName:Bool=true` |
| **Int To Enum** (`P`) | Converts ordinal safely | `Value:Int32` | `Enum:Enum; Valid:Bool` | `EnumType:TypeRef` |

### 4.6 Scalar math and trigonometry (37 nodes)

**Family icon:** `xg/node_math` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Add** (`P`) | Adds numbers | `A:Number; B:Number` | `Value:Number` | `NumericType:Auto` |
| **Subtract** (`P`) | Subtracts numbers | `A:Number; B:Number` | `Value:Number` | `NumericType:Auto` |
| **Multiply** (`P`) | Multiplies numbers | `A:Number; B:Number` | `Value:Number` | `NumericType:Auto` |
| **Divide** (`P`) | Divides numeric operands | `A:Number; B:Number` | `Value:Number; Valid:Bool` | `ZeroPolicy:Error/Default` |
| **Modulo** (`P`) | Integer remainder | `A:Int64; B:Int64` | `Value:Int64; Valid:Bool` | `ZeroPolicy:Error` |
| **Power** (`P`) | Exponentiation | `Base:Double; Exponent:Double` | `Value:Double` | `InvalidDomain:Error/NaN` |
| **Square Root** (`P`) | Square root | `Value:Double` | `Result:Double; Valid:Bool` | `NegativePolicy:Error` |
| **Inverse Square Root** (`P`) | Inverse of root | `Value:Double` | `Result:Double; Valid:Bool` | `ZeroPolicy:Error` |
| **Absolute** (`P`) | Unsigned magnitude | `Value:Number` | `Result:Number` | `OverflowPolicy:Error` |
| **Negate** (`P`) | Changes numeric sign | `Value:Number` | `Result:Number` | `OverflowPolicy:Error` |
| **Sign** (`P`) | Returns negative, zero or positive sign | `Value:Number` | `Result:Int32` | `ZeroTolerance:Double=0` |
| **Min** (`P`) | Selects smaller value | `A:Number; B:Number` | `Result:Number` | `—` |
| **Max** (`P`) | Selects greater value | `A:Number; B:Number` | `Result:Number` | `—` |
| **Round** (`P`) | Rounds to whole number | `Value:Double` | `Result:Int64` | `Midpoint:ToEven/AwayFromZero` |
| **Floor** (`P`) | Rounds down | `Value:Double` | `Result:Int64` | `—` |
| **Ceil** (`P`) | Rounds up | `Value:Double` | `Result:Int64` | `—` |
| **Truncate** (`P`) | Removes fractional portion | `Value:Double` | `Result:Int64` | `—` |
| **Fraction** (`P`) | Fractional portion | `Value:Double` | `Result:Double` | `NegativeMode:PositiveFraction` |
| **Lerp** (`P`) | Linear interpolation | `A:Double; B:Double; Alpha:Float` | `Result:Double` | `ClampAlpha:Bool=true` |
| **Inverse Lerp** (`P`) | Computes interval fraction | `A:Double; B:Double; Value:Double` | `Alpha:Float; Valid:Bool` | `ClampResult:Bool=true` |
| **Remap Range** (`P`) | Maps between ranges | `Value:Double; InMin:Double; InMax:Double; OutMin:Double; OutMax:Double` | `Result:Double` | `Clamp:Bool=false` |
| **Smoothstep** (`P`) | Cubic easing between edges | `Low:Double; High:Double; Value:Double` | `Result:Double` | `—` |
| **Smootherstep** (`P`) | Quintic easing between edges | `Low:Double; High:Double; Value:Double` | `Result:Double` | `—` |
| **Sin** (`P`) | Sine | `Angle:Double` | `Value:Double` | `AngleUnit:Radians` |
| **Cos** (`P`) | Cosine | `Angle:Double` | `Value:Double` | `AngleUnit:Radians` |
| **Tan** (`P`) | Tangent | `Angle:Double` | `Value:Double` | `AngleUnit:Radians` |
| **Asin** (`P`) | Inverse sine | `Value:Double` | `Angle:Double; Valid:Bool` | `Unit:Radians` |
| **Acos** (`P`) | Inverse cosine | `Value:Double` | `Angle:Double; Valid:Bool` | `Unit:Radians` |
| **Atan** (`P`) | Inverse tangent | `Value:Double` | `Angle:Double` | `Unit:Radians` |
| **Atan2** (`P`) | Quadrant-aware inverse tangent | `Y:Double; X:Double` | `Angle:Double` | `Unit:Radians` |
| **Degrees To Radians** (`P`) | Angle conversion | `Value:Double` | `Result:Double` | `—` |
| **Radians To Degrees** (`P`) | Angle conversion | `Value:Double` | `Result:Double` | `—` |
| **Exp** (`P`) | Exponential function | `Value:Double` | `Result:Double` | `Overflow:IEEE` |
| **Log** (`P`) | Natural logarithm | `Value:Double` | `Result:Double; Valid:Bool` | `InvalidDomain:Error` |
| **Log10** (`P`) | Base-ten logarithm | `Value:Double` | `Result:Double; Valid:Bool` | `InvalidDomain:Error` |
| **Wrap** (`P`) | Wraps value to numeric interval | `Value:Double; Min:Double; Max:Double` | `Result:Double` | `MaxExclusive:Bool=true` |
| **Float Is Finite** (`P`) | Validates finite floating point | `Value:Double` | `Finite:Bool` | `—` |

### 4.7 Vectors, rotations and transforms (32 nodes)

**Family icon:** `xg/node_transform` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Make Vector3** (`P`) | Creates XYZ vector | `X:Double; Y:Double; Z:Double` | `Value:Vector3` | `—` |
| **Break Vector3** (`P`) | Extracts XYZ components | `Value:Vector3` | `X:Double; Y:Double; Z:Double` | `—` |
| **Vector Add** (`P`) | Adds two vectors | `A:Vector3; B:Vector3` | `Result:Vector3` | `—` |
| **Vector Subtract** (`P`) | Subtracts two vectors | `A:Vector3; B:Vector3` | `Result:Vector3` | `—` |
| **Vector Scale** (`P`) | Multiplies vector by scalar | `Vector:Vector3; Scalar:Double` | `Result:Vector3` | `—` |
| **Vector Divide** (`P`) | Divides vector by scalar | `Vector:Vector3; Scalar:Double` | `Result:Vector3; Valid:Bool` | `ZeroPolicy:Error` |
| **Vector Dot** (`P`) | Computes dot product | `A:Vector3; B:Vector3` | `Result:Double` | `—` |
| **Vector Cross** (`P`) | Computes perpendicular vector | `A:Vector3; B:Vector3` | `Result:Vector3` | `Handedness:EngineDefault` |
| **Vector Length** (`P`) | Computes magnitude | `Value:Vector3` | `Length:Double` | `—` |
| **Vector Length Squared** (`P`) | Avoids square root | `Value:Vector3` | `Value:Double` | `—` |
| **Vector Distance** (`P`) | Measures distance | `A:Vector3; B:Vector3` | `Distance:Double` | `—` |
| **Normalize Vector** (`P`) | Produces unit direction | `Value:Vector3` | `Unit:Vector3; Valid:Bool` | `Tolerance:Double=1e-8` |
| **Vector Project** (`P`) | Projects vector onto another | `A:Vector3; B:Vector3` | `Result:Vector3; Valid:Bool` | `—` |
| **Vector Reflect** (`P`) | Reflects by surface normal | `Direction:Vector3; Normal:Vector3` | `Result:Vector3` | `NormalizeNormal:Bool=true` |
| **Vector Lerp** (`P`) | Interpolates vectors | `A:Vector3; B:Vector3; Alpha:Float` | `Result:Vector3` | `ClampAlpha:Bool=true` |
| **Vector Rotate Axis** (`P`) | Rotates about an axis | `Value:Vector3; Axis:Vector3; Angle:Degrees` | `Result:Vector3` | `—` |
| **Make Rotator** (`P`) | Creates Euler rotation | `Pitch:Degrees; Yaw:Degrees; Roll:Degrees` | `Rotation:Rotator` | `Order:EngineDefault` |
| **Break Rotator** (`P`) | Extracts angles | `Rotation:Rotator` | `Pitch:Degrees; Yaw:Degrees; Roll:Degrees` | `Order:EngineDefault` |
| **Rotator To Quaternion** (`P`) | Converts Euler rotation | `Rotation:Rotator` | `Quat:Quat` | `Order:EngineDefault` |
| **Quaternion To Rotator** (`P`) | Converts normalized quaternion | `Quat:Quat` | `Rotation:Rotator` | `Order:EngineDefault` |
| **Quaternion Multiply** (`P`) | Composes orientations | `A:Quat; B:Quat` | `Result:Quat` | `Order:ApplyBThenA` |
| **Quaternion Inverse** (`P`) | Inverts orientation | `Value:Quat` | `Result:Quat` | `Normalize:Bool=true` |
| **Quaternion Slerp** (`P`) | Spherical rotation interpolation | `A:Quat; B:Quat; Alpha:Float` | `Result:Quat` | `ShortestPath:Bool=true` |
| **Look Rotation** (`P`) | Points object toward vector | `Forward:Vector3; Up:Vector3` | `Rotation:Quat; Valid:Bool` | `ForwardAxis:EngineDefault` |
| **Make Transform** (`P`) | Combines TRS | `Position:Vector3; Rotation:Quat; Scale:Vector3` | `Value:Transform` | `—` |
| **Break Transform** (`P`) | Extracts TRS | `Value:Transform` | `Position:Vector3; Rotation:Quat; Scale:Vector3` | `—` |
| **Compose Transforms** (`P`) | Applies child transform in parent space | `Parent:Transform; Child:Transform` | `World:Transform` | `Order:ParentThenChild` |
| **Inverse Transform** (`P`) | Inverts transform | `Value:Transform` | `Inverse:Transform; Valid:Bool` | `ZeroScale:Error` |
| **Transform Position** (`P`) | Converts local to world point | `Transform:Transform; Position:Vector3` | `Result:Vector3` | `IncludeScale:Bool=true` |
| **Transform Direction** (`P`) | Rotates local direction | `Transform:Transform; Direction:Vector3` | `Result:Vector3` | `IncludeScale:Bool=false` |
| **Inverse Transform Position** (`P`) | Converts world to local point | `Transform:Transform; World:Vector3` | `Local:Vector3` | `—` |
| **Relative Transform** (`P`) | Computes local from world pair | `ChildWorld:Transform; ParentWorld:Transform` | `Relative:Transform` | `—` |

### 4.8 Random, noise, curves and easing (16 nodes)

**Family icon:** `xg/node_random` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Random Integer** (`P`) | Random number from range | `Min:Int32; Max:Int32; Stream:RandomStream` | `Value:Int32; Next:RandomStream` | `InclusiveMax:Bool=true; Algorithm:PCG32` |
| **Random Float** (`P`) | Random floating-point sample | `Min:Float; Max:Float; Stream:RandomStream` | `Value:Float; Next:RandomStream` | `Algorithm:PCG32` |
| **Random Bool** (`P`) | Probabilistic true/false | `Chance:Float; Stream:RandomStream` | `Value:Bool; Next:RandomStream` | `Chance:Float=0.5` |
| **Random Unit Vector** (`P`) | Samples uniform direction | `Stream:RandomStream` | `Direction:Vector3; Next:RandomStream` | `Distribution:UniformSphere` |
| **Random Point In Sphere** (`P`) | Samples 3D region | `Center:Vector3; Radius:Double; Stream:RandomStream` | `Point:Vector3; Next:RandomStream` | `Distribution:UniformVolume` |
| **Make Random Stream** (`P`) | Creates seed-controlled state | `Seed:Int64` | `Stream:RandomStream` | `Algorithm:PCG32; Version:Int32=1` |
| **Split Random Stream** (`P`) | Deterministic stream fork | `Stream:RandomStream; Salt:Int64` | `Fork:RandomStream` | `—` |
| **Weighted Random Choice** (`P`) | Samples weighted values | `Items:Array<T>; Weights:Array<Float>; Stream:RandomStream` | `Value:T?; Index:Int32; Next:RandomStream` | `InvalidWeights:Error` |
| **Perlin Noise 2D** (`P`) | Samples coherent noise | `XY:Vector2; Seed:Int64` | `Value:Float` | `Frequency:Float=1; Octaves:Int32=1; Persistence:Float=0.5` |
| **Simplex Noise 3D** (`P`) | Samples coherent 3D noise | `Position:Vector3; Seed:Int64` | `Value:Float` | `Frequency:Float=1; Octaves:Int32=1` |
| **Voronoi Noise 2D** (`P`) | Samples cellular noise | `XY:Vector2; Seed:Int64` | `Distance:Float; CellId:Int64` | `Metric:Euclidean` |
| **Fractal Brownian Motion** (`P`) | Combines multiple noise octaves | `Position:Vector3; Seed:Int64` | `Value:Float` | `Octaves:Int32=5; Gain:Float=0.5; Lacunarity:Float=2` |
| **Sample Float Curve** (`P`) | Evaluates scalar curve | `Curve:CurveRef; Time:Float` | `Value:Float` | `Extrapolation:Clamp` |
| **Sample Vector Curve** (`P`) | Evaluates vector curve | `Curve:CurveRef; Time:Float` | `Value:Vector3` | `Extrapolation:Clamp` |
| **Sample Gradient** (`P`) | Evaluates color ramp | `Gradient:GradientRef; Alpha:Float` | `Color:LinearColor` | `ClampAlpha:Bool=true` |
| **Ease** (`P`) | Applies easing function | `Alpha:Float; Exponent:Float` | `Value:Float` | `Mode:Linear/Quad/Cubic/Elastic/Bounce; Clamp:Bool=true` |

### 4.9 Text, localization and formatting (18 nodes)

**Family icon:** `xg/node_string` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Append Strings** (`P`) | Concatenates strings | `A:String; B:String` | `Result:String` | `—` |
| **Join Strings** (`P`) | Joins string array | `Parts:Array<String>; Separator:String` | `Text:String` | `—` |
| **String Length** (`P`) | Counts Unicode scalar values | `Text:String` | `Length:Int32` | `IndexUnit:UnicodeScalar` |
| **Substring** (`P`) | Extracts text segment | `Text:String; Start:Int32; Length:Int32` | `Result:String; Valid:Bool` | `OutOfRange:Clamp` |
| **Find Substring** (`P`) | Searches text | `Text:String; Query:String` | `Index:Int32; Found:Bool` | `CaseSensitive:Bool=true` |
| **Replace Substring** (`P`) | Performs text replacement | `Text:String; Search:String; Replacement:String` | `Result:String` | `All:Bool=true; CaseSensitive:Bool=true` |
| **Split String** (`P`) | Splits into parts | `Text:String; Separator:String` | `Parts:Array<String>` | `KeepEmpty:Bool=false` |
| **Trim String** (`P`) | Removes surrounding whitespace | `Text:String` | `Result:String` | `Mode:Both` |
| **Uppercase** (`P`) | Converts letter case | `Text:String` | `Result:String` | `Culture:Invariant` |
| **Lowercase** (`P`) | Converts letter case | `Text:String` | `Result:String` | `Culture:Invariant` |
| **Starts With** (`P`) | Tests prefix | `Text:String; Prefix:String` | `Result:Bool` | `CaseSensitive:Bool=true` |
| **Ends With** (`P`) | Tests suffix | `Text:String; Suffix:String` | `Result:Bool` | `CaseSensitive:Bool=true` |
| **Contains** (`P`) | Tests substring | `Text:String; Query:String` | `Result:Bool` | `CaseSensitive:Bool=true` |
| **Format String** (`P`) | Named or positional template | `Template:String; Args:Dynamic` | `Text:String; Valid:Bool` | `Args:PinSchema; MissingArg:Error` |
| **Format Number** (`P`) | Localized numeric string | `Value:Double` | `Text:Text` | `Culture:Current; MinDecimals:Int32=0; MaxDecimals:Int32=2` |
| **Format Date Time** (`P`) | Localized date/time | `Timestamp:DateTime` | `Text:Text` | `Culture:Current; Pattern:String` |
| **Compare Strings** (`P`) | Lexicographic comparison | `A:String; B:String` | `Order:Int32` | `CaseSensitive:Bool=true; Culture:Invariant` |
| **Hash String** (`P`) | Noncryptographic stable hash | `Value:String` | `Hash:UInt64` | `Algorithm:XXH3; Version:Int32=1` |

### 4.10 Arrays, sets, maps and structs (35 nodes)

**Family icon:** `xg/node_collection` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Make Array** (`P`) | Creates typed array | `Items:T[N]` | `Array:Array<T>` | `ElementType:TypeRef; Count:Int32=2` |
| **Array Get** (`P`) | Safe indexed read | `Array:Array<T>; Index:Int32` | `Item:T?; Found:Bool` | `Bounds:Checked` |
| **Array Set** (`P`) | Returns copy with replaced item | `Array:Array<T>; Index:Int32; Item:T` | `Updated:Array<T>; Success:Bool` | `Resize:Bool=false` |
| **Array Add** (`P`) | Returns array with appended item | `Array:Array<T>; Item:T` | `Updated:Array<T>; Index:Int32` | `Unique:Bool=false` |
| **Array Insert** (`P`) | Inserts item at index | `Array:Array<T>; Index:Int32; Item:T` | `Updated:Array<T>; Success:Bool` | `Bounds:Checked` |
| **Array Remove At** (`P`) | Removes indexed element | `Array:Array<T>; Index:Int32` | `Updated:Array<T>; Removed:Bool` | `PreserveOrder:Bool=true` |
| **Array Remove Item** (`P`) | Removes matching item | `Array:Array<T>; Item:T` | `Updated:Array<T>; RemovedCount:Int32` | `RemoveAll:Bool=false` |
| **Array Length** (`P`) | Returns array size | `Array:Array<T>` | `Length:Int32` | `—` |
| **Array Is Empty** (`P`) | Tests array emptiness | `Array:Array<T>` | `Empty:Bool` | `—` |
| **Array Contains** (`P`) | Tests element membership | `Array:Array<T>; Item:T` | `Contains:Bool` | `Equality:Default` |
| **Array Find** (`P`) | Finds first matching item | `Array:Array<T>; Item:T` | `Index:Int32; Found:Bool` | `—` |
| **Array Clear** (`P`) | Produces empty array | `Array:Array<T>` | `Empty:Array<T>` | `ReserveCapacity:Int32=0` |
| **Array Slice** (`P`) | Extracts array subrange | `Array:Array<T>; First:Int32; Count:Int32` | `Slice:Array<T>` | `OutOfBounds:Clamp` |
| **Array Reverse** (`P`) | Reverses array | `Array:Array<T>` | `Reversed:Array<T>` | `—` |
| **Array Sort** (`P`) | Returns sorted array | `Array:Array<T>; Comparator:DelegateRef?` | `Sorted:Array<T>` | `Stable:Bool=true; Order:Ascending` |
| **Array Filter** (`P`) | Retains elements by predicate | `Array:Array<T>; Predicate:DelegateRef` | `Filtered:Array<T>` | `MaxElements:Int32=100000` |
| **Array Map** (`P`) | Transforms each element | `Array:Array<T>; Mapper:DelegateRef` | `Result:Array<U>` | `PreserveOrder:Bool=true` |
| **Array Reduce** (`P`) | Folds elements to scalar | `Array:Array<T>; Seed:U; Reducer:DelegateRef` | `Result:U` | `—` |
| **Make Set** (`P`) | Creates typed set | `Items:T[N]` | `Set:Set<T>` | `ElementType:TypeRef` |
| **Set Add** (`P`) | Returns set with inserted item | `Set:Set<T>; Item:T` | `Updated:Set<T>; Added:Bool` | `—` |
| **Set Remove** (`P`) | Returns set without item | `Set:Set<T>; Item:T` | `Updated:Set<T>; Removed:Bool` | `—` |
| **Set Contains** (`P`) | Tests set membership | `Set:Set<T>; Item:T` | `Contains:Bool` | `—` |
| **Set Union** (`P`) | Computes union | `A:Set<T>; B:Set<T>` | `Result:Set<T>` | `—` |
| **Set Intersection** (`P`) | Computes intersection | `A:Set<T>; B:Set<T>` | `Result:Set<T>` | `—` |
| **Make Map** (`P`) | Creates key/value map | `Pairs:(K,V)[N]` | `Map:Map<K,V>` | `KeyType:TypeRef; ValueType:TypeRef` |
| **Map Get** (`P`) | Safe value lookup | `Map:Map<K,V>; Key:K` | `Value:V?; Found:Bool` | `MissingKey:Optional` |
| **Map Set** (`P`) | Returns map with updated key | `Map:Map<K,V>; Key:K; Value:V` | `Updated:Map<K,V>; Replaced:Bool` | `—` |
| **Map Remove** (`P`) | Returns map with key removed | `Map:Map<K,V>; Key:K` | `Updated:Map<K,V>; Removed:Bool` | `—` |
| **Map Contains Key** (`P`) | Checks key | `Map:Map<K,V>; Key:K` | `HasKey:Bool` | `—` |
| **Map Keys** (`P`) | Enumerates keys | `Map:Map<K,V>` | `Keys:Array<K>` | `Ordering:Unspecified/Insertion` |
| **Map Values** (`P`) | Enumerates values | `Map:Map<K,V>` | `Values:Array<V>` | `Ordering:Unspecified/Insertion` |
| **Make Struct** (`P`) | Composes typed struct | `Fields:Dynamic` | `Value:T` | `StructType:StructRef` |
| **Break Struct** (`P`) | Extracts struct members | `Value:T` | `Fields:Dynamic` | `StructType:StructRef` |
| **Set Struct Members** (`P`) | Returns struct with changed fields | `Value:T; Changed:Dynamic` | `Updated:T` | `StructType:StructRef` |
| **Equal Struct** (`P`) | Fieldwise equality | `A:T; B:T` | `Equal:Bool` | `Mode:Fieldwise` |

### 4.11 Time, timers, latent tasks (18 nodes)

**Family icon:** `xg/node_time` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Delay** (`D`) | Resumes after elapsed duration | `Duration:Seconds` | `Completed:Exec; Cancelled:Exec` | `Clock:Game/Unscaled/Real; CancelOnDestroy:Bool=true` |
| **Next Frame** (`D`) | Defers to following frame | `—` | `Completed:Exec` | `Phase:Update` |
| **Set Timer** (`A`) | Schedules callback | `Duration:Seconds; Callback:DelegateRef` | `Started:Exec; Handle:TimerHandle` | `Loop:Bool=false; PauseWithWorld:Bool=true` |
| **Clear Timer** (`A`) | Cancels timer | `Handle:TimerHandle` | `Completed:Exec; WasActive:Bool` | `—` |
| **Pause Timer** (`A`) | Pauses timer | `Handle:TimerHandle` | `Completed:Exec` | `—` |
| **Resume Timer** (`A`) | Resumes timer | `Handle:TimerHandle` | `Completed:Exec` | `—` |
| **Get Game Time** (`P`) | Reads game clock | `—` | `Seconds:Double` | `TimeDomain:Game` |
| **Get Real Time** (`P`) | Reads monotonic clock | `—` | `Seconds:Double` | `TimeDomain:Monotonic` |
| **Get Delta Time** (`P`) | Reads frame elapsed duration | `—` | `Delta:Float` | `TimeDomain:Game/Unscaled` |
| **Get Time Dilation** (`P`) | Gets world clock multiplier | `World:WorldRef` | `Scale:Float` | `—` |
| **Set Global Time Dilation** (`A`) | Changes world time scale | `Scale:Float` | `Completed:Exec` | `MinimumScale:Float=0` |
| **Timeline** (`D`) | Runs keyframed tracks | `Play:Exec; Reverse:Exec; Stop:Exec; Seek:Float` | `Update:Exec; Finished:Exec; Tracks:Dynamic` | `Timeline:TimelineRef; Loop:Bool=false; Speed:Float=1` |
| **Wait Until** (`D`) | Suspends until predicate | `Condition:DelegateRef` | `Completed:Exec; TimedOut:Exec` | `Poll:Seconds=0; Timeout:Seconds=-1` |
| **Wait For Event** (`D`) | Suspends until signal | `Delegate:DelegateRef` | `Fired:Exec; TimedOut:Exec; Args:Dynamic` | `Timeout:Seconds=-1; Unbind:Bool=true` |
| **Start Async Task** (`A`) | Schedules safe task | `Task:TaskRef; Args:Dynamic` | `Started:Exec; Failed:Exec; Handle:TaskHandle` | `Executor:Worker/Main; Priority:Normal` |
| **Await Task** (`D`) | Awaits task without blocking | `Handle:TaskHandle` | `Completed:Exec; Failed:Exec; Result:Dynamic` | `Timeout:Seconds=-1; Cancellation:CancelToken?` |
| **Cancel Task** (`A`) | Requests cancellation | `Handle:TaskHandle` | `Cancelled:Exec; NotFound:Exec` | `WaitAcknowledgement:Bool=false` |
| **Parallel Tasks** (`D`) | Joins several child tasks | `Tasks:Array<TaskRef>` | `Completed:Exec; Failed:Exec; Results:Array<Any>` | `Join:All/Any; Failure:FailFast/Collect` |

### 4.12 Actors, objects and components (27 nodes)

**Family icon:** `xg/node_actor` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Spawn Actor** (`A`) | Creates a world actor | `Class:ClassRef<Actor>; Transform:Transform; Owner:ActorRef?` | `Actor:ActorRef?; Success:Bool` | `Collision:Try/Always/Adjust; Replicate:ClassDefault; Deferred:Bool=false` |
| **Finish Deferred Spawn** (`A`) | Completes delayed construction | `Actor:ActorRef; Transform:Transform` | `Actor:ActorRef; Success:Bool` | `RunConstruction:Bool=true` |
| **Destroy Actor** (`A`) | Destroys actor safely | `Actor:ActorRef` | `Destroyed:Bool` | `AuthorityRequired:Bool=true` |
| **Get Actor Location** (`P`) | Reads world location | `Actor:ActorRef` | `Position:Vector3` | `—` |
| **Set Actor Location** (`A`) | Moves actor to point | `Actor:ActorRef; Position:Vector3` | `Moved:Bool; Hit:HitResult?` | `Sweep:Bool=false; TeleportPhysics:Bool=false` |
| **Get Actor Rotation** (`P`) | Reads orientation | `Actor:ActorRef` | `Rotation:Quat` | `—` |
| **Set Actor Rotation** (`A`) | Writes orientation | `Actor:ActorRef; Rotation:Quat` | `Applied:Bool` | `TeleportPhysics:Bool=false` |
| **Get Actor Transform** (`P`) | Reads world TRS | `Actor:ActorRef` | `Transform:Transform` | `—` |
| **Set Actor Transform** (`A`) | Writes world TRS | `Actor:ActorRef; Transform:Transform` | `Applied:Bool; Hit:HitResult?` | `Sweep:Bool=false` |
| **Add Actor World Offset** (`A`) | Moves relative to world | `Actor:ActorRef; Delta:Vector3` | `Moved:Bool` | `Sweep:Bool=false` |
| **Add Actor Local Rotation** (`A`) | Rotates in local space | `Actor:ActorRef; Delta:Quat` | `Applied:Bool` | `—` |
| **Attach Actor** (`A`) | Parents actor to scene component | `Child:ActorRef; Parent:SceneComponentRef; Socket:Name` | `Attached:Bool` | `PositionRule:KeepWorld/KeepRelative/Snap; RotationRule:KeepWorld/KeepRelative/Snap; ScaleRule:KeepWorld/KeepRelative/Snap` |
| **Detach Actor** (`A`) | Removes parent attachment | `Actor:ActorRef` | `Detached:Bool` | `KeepWorld:Bool=true` |
| **Set Owner** (`A`) | Assigns actor owner | `Actor:ActorRef; Owner:ActorRef?` | `Applied:Bool` | `—` |
| **Set Actor Hidden** (`A`) | Toggles rendering visibility | `Actor:ActorRef; Hidden:Bool` | `Applied:Bool` | `Propagate:Bool=true` |
| **Set Actor Enabled** (`A`) | Toggles actor behavior | `Actor:ActorRef; Enabled:Bool` | `Applied:Bool` | `DisableMode:TickOnly/Full` |
| **Set Tick Enabled** (`A`) | Enables per-frame event | `Actor:ActorRef; Enabled:Bool` | `Applied:Bool` | `—` |
| **Get Component** (`P`) | Gets owned component of class | `Actor:ActorRef; Class:ClassRef<Component>` | `Component:ComponentRef?` | `IncludeInactive:Bool=true` |
| **Get Components** (`P`) | Enumerates components | `Actor:ActorRef; Class:ClassRef<Component>` | `Components:Array<ComponentRef>` | `IncludeChildren:Bool=false` |
| **Add Component** (`A`) | Creates owned component | `Actor:ActorRef; Class:ClassRef<Component>` | `Component:ComponentRef?` | `AutoRegister:Bool=true; AutoActivate:Bool=true` |
| **Remove Component** (`A`) | Removes attached component | `Component:ComponentRef` | `Removed:Bool` | `Immediate:Bool=false` |
| **Activate Component** (`A`) | Activates component | `Component:ComponentRef` | `Active:Bool` | `Reset:Bool=false` |
| **Deactivate Component** (`A`) | Deactivates component | `Component:ComponentRef` | `Inactive:Bool` | `—` |
| **Get Component Transform** (`P`) | Reads world transform | `Component:SceneComponentRef` | `Transform:Transform` | `—` |
| **Set Component Relative Transform** (`A`) | Writes local transform | `Component:SceneComponentRef; Transform:Transform` | `Applied:Bool` | `Sweep:Bool=false` |
| **Find Actors Of Class** (`P`) | Queries loaded actors | `World:WorldRef; Class:ClassRef<Actor>` | `Actors:Array<ActorRef>` | `IncludeDerived:Bool=true; MaxCount:Int32=0` |
| **Find Actor By Tag** (`P`) | Locates actor with tag | `World:WorldRef; Tag:GameplayTag` | `Actor:ActorRef?` | `MatchParents:Bool=false` |

### 4.13 Input action events (8 nodes)

**Family icon:** `xg/node_input` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Input Action Started** (`E`) | Action enters active evaluation | `—` | `Triggered:Exec; Value:ActionValue; Device:InputDeviceId` | `Action:InputActionRef; Player:Int32=0; Consume:Bool=true` |
| **Input Action Triggered** (`E`) | Action produces trigger | `—` | `Triggered:Exec; Value:ActionValue; Elapsed:Seconds` | `Action:InputActionRef; Player:Int32=0` |
| **Input Action Ongoing** (`E`) | Continuous action active | `—` | `Triggered:Exec; Value:ActionValue` | `Action:InputActionRef; Player:Int32=0` |
| **Input Action Completed** (`E`) | Action successful completion | `—` | `Triggered:Exec; Value:ActionValue` | `Action:InputActionRef; Player:Int32=0` |
| **Input Action Canceled** (`E`) | Action aborted | `—` | `Triggered:Exec; Reason:CancelReason` | `Action:InputActionRef; Player:Int32=0` |
| **Input Device Connected** (`E`) | Device became available | `—` | `Triggered:Exec; Device:InputDeviceId` | `Class:Any/Gamepad/Keyboard/Mouse` |
| **Input Device Disconnected** (`E`) | Device became unavailable | `—` | `Triggered:Exec; Device:InputDeviceId` | `Class:Any/Gamepad/Keyboard/Mouse` |
| **Input Context Changed** (`E`) | Mapping context changed | `—` | `Triggered:Exec; Context:InputContextRef` | `Player:Int32=0` |

### 4.14 Input queries and configuration (17 nodes)

**Family icon:** `xg/node_input` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Get Action Value** (`P`) | Reads action output | `Action:InputActionRef; Player:Int32` | `Value:ActionValue; Valid:Bool` | `ValueType:Bool/Float/Vector2/Vector3` |
| **Is Action Down** (`P`) | Reads pressed state | `Action:InputActionRef; Player:Int32` | `Down:Bool` | `—` |
| **Get Action Held Duration** (`P`) | Reads hold duration | `Action:InputActionRef; Player:Int32` | `Seconds:Float` | `—` |
| **Add Mapping Context** (`A`) | Activates mapping layer | `Context:InputContextRef; Player:Int32; Priority:Int32` | `Added:Bool` | `Conflict:HigherPriorityWins` |
| **Remove Mapping Context** (`A`) | Deactivates mapping layer | `Context:InputContextRef; Player:Int32` | `Removed:Bool` | `—` |
| **Enable Player Input** (`A`) | Enables actor input | `Actor:ActorRef; Player:Int32` | `Enabled:Bool` | `—` |
| **Disable Player Input** (`A`) | Disables actor input | `Actor:ActorRef; Player:Int32` | `Disabled:Bool` | `—` |
| **Set Input Mode** (`A`) | Chooses game/UI focus | `Player:Int32; Mode:InputMode` | `Applied:Bool` | `MouseCapture:CaptureMode; ShowCursor:Bool=true` |
| **Get Player Controller** (`P`) | Finds local controller | `Player:Int32` | `Controller:ControllerRef?` | `—` |
| **Get Local Player Index** (`P`) | Gets local player number | `Controller:ControllerRef` | `Player:Int32` | `—` |
| **Set Cursor Visible** (`A`) | Shows/hides mouse pointer | `Player:Int32; Visible:Bool` | `Applied:Bool` | `—` |
| **Set Mouse Position** (`A`) | Warps pointer if supported | `Player:Int32; Screen:Vector2` | `Applied:Bool` | `Bounds:Clamp` |
| **Get Pointer Position** (`P`) | Reads mouse/touch position | `Player:Int32` | `Screen:Vector2; Valid:Bool` | `Space:Viewport/Window` |
| **Get Last Input Device** (`P`) | Inspects last used device | `Player:Int32` | `Device:InputDeviceId` | `—` |
| **Start Action Rebinding** (`A`) | Captures a new control binding | `Action:InputActionRef; Player:Int32` | `Session:RebindHandle; Started:Bool` | `Timeout:Seconds=10; Conflict:Prompt; RejectReserved:Bool=true` |
| **Cancel Rebinding** (`A`) | Cancels binding capture | `Session:RebindHandle` | `Cancelled:Bool` | `—` |
| **Save Input Bindings** (`A`) | Saves user custom bindings | `Player:Int32` | `Saved:Bool` | `Slot:String=Default` |

### 4.15 Character movement and control (19 nodes)

**Family icon:** `xg/node_character` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Add Movement Input** (`A`) | Feeds walking input | `Pawn:PawnRef; Direction:Vector3; Scale:Float` | `Accepted:Bool` | `Space:World; Force:Bool=false` |
| **Jump** (`A`) | Starts jump | `Character:CharacterRef` | `Started:Bool` | `—` |
| **Stop Jumping** (`A`) | Ends jump hold | `Character:CharacterRef` | `Stopped:Bool` | `—` |
| **Crouch** (`A`) | Enters crouch posture | `Character:CharacterRef` | `Crouched:Bool` | `—` |
| **Uncrouch** (`A`) | Returns upright | `Character:CharacterRef` | `Upright:Bool` | `—` |
| **Launch Character** (`A`) | Applies launch velocity | `Character:CharacterRef; Velocity:Vector3` | `Launched:Bool` | `OverrideXY:Bool=false; OverrideZ:Bool=false` |
| **Get Velocity** (`P`) | Reads actor velocity | `Actor:ActorRef` | `Velocity:Vector3` | `—` |
| **Get Acceleration** (`P`) | Reads movement acceleration | `Movement:MovementComponentRef` | `Acceleration:Vector3` | `—` |
| **Set Max Walk Speed** (`A`) | Changes walk speed | `Character:CharacterRef; Speed:Float` | `Applied:Bool` | `Unit:WorldUnitsPerSecond` |
| **Get Movement Mode** (`P`) | Reads locomotion mode | `Character:CharacterRef` | `Mode:MovementMode` | `—` |
| **Set Movement Mode** (`A`) | Changes locomotion mode | `Character:CharacterRef; Mode:MovementMode` | `Applied:Bool` | `CustomMode:Byte=0` |
| **Is Grounded** (`P`) | Tests floor contact | `Character:CharacterRef` | `Grounded:Bool` | `—` |
| **Is Falling** (`P`) | Checks falling motion | `Character:CharacterRef` | `Falling:Bool` | `—` |
| **Get Control Rotation** (`P`) | Reads view input rotation | `Controller:ControllerRef` | `Rotation:Quat` | `—` |
| **Add Controller Yaw** (`A`) | Applies look yaw | `Controller:ControllerRef; Delta:Float` | `Applied:Bool` | `Scale:Float=1` |
| **Add Controller Pitch** (`A`) | Applies look pitch | `Controller:ControllerRef; Delta:Float` | `Applied:Bool` | `Scale:Float=1` |
| **Possess Pawn** (`A`) | Assigns pawn to controller | `Controller:ControllerRef; Pawn:PawnRef` | `Success:Bool` | `AuthorityRequired:Bool=true` |
| **Unpossess Pawn** (`A`) | Releases controlled pawn | `Controller:ControllerRef` | `Released:Bool` | `AuthorityRequired:Bool=true` |
| **Set View Target** (`A`) | Switches viewed actor | `Controller:ControllerRef; Target:ActorRef` | `Applied:Bool` | `Blend:Seconds=0; Ease:Linear` |

### 4.16 Camera and projection (12 nodes)

**Family icon:** `xg/node_camera` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Get Active Camera** (`P`) | Finds player camera | `Player:Int32` | `Camera:CameraComponentRef?` | `—` |
| **Set Camera FOV** (`A`) | Changes angle of view | `Camera:CameraComponentRef; Degrees:Float` | `Applied:Bool` | `Min:Float=1; Max:Float=179` |
| **Get Camera FOV** (`P`) | Reads angle of view | `Camera:CameraComponentRef` | `Degrees:Float` | `—` |
| **Set Camera Projection** (`A`) | Perspective/orthographic mode | `Camera:CameraComponentRef; Mode:ProjectionMode` | `Applied:Bool` | `OrthoWidth:Float=512` |
| **Set Camera Post Process** (`A`) | Applies override set | `Camera:CameraComponentRef; Settings:PostProcessSettings` | `Applied:Bool` | `Weight:Float=1` |
| **World To Screen** (`P`) | Projects 3D coordinate | `Player:Int32; World:Vector3` | `Screen:Vector2; Visible:Bool; Depth:Float` | `Space:ViewportPixels` |
| **Screen To World Ray** (`P`) | Unprojects 2D coordinate | `Player:Int32; Screen:Vector2` | `Origin:Vector3; Direction:Vector3; Valid:Bool` | `Space:ViewportPixels` |
| **Get Camera Forward** (`P`) | Reads view direction | `Camera:CameraComponentRef` | `Forward:Vector3` | `—` |
| **Start Camera Shake** (`A`) | Adds camera shake | `Player:Int32; Shake:CameraShakeRef` | `Handle:CameraShakeHandle` | `Scale:Float=1; Space:Camera` |
| **Stop Camera Shake** (`A`) | Stops active shake | `Handle:CameraShakeHandle` | `Stopped:Bool` | `Fade:Seconds=0` |
| **Blend To Camera** (`D`) | Blends to target camera | `Player:Int32; Camera:CameraComponentRef` | `Completed:Exec; Failed:Exec` | `Duration:Seconds=1; Curve:CurveRef?` |
| **Set Spring Arm Length** (`A`) | Adjusts follow distance | `Arm:SpringArmComponentRef; Length:Float` | `Applied:Bool` | `—` |

### 4.17 Collision tracing and queries (14 nodes)

**Family icon:** `xg/node_collision` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Line Trace** (`P`) | Raycasts from start to end | `Start:Vector3; End:Vector3` | `Hit:HitResult; HasHit:Bool` | `Channel:Visibility; IgnoreSelf:Bool=true; Complex:Bool=false` |
| **Multi Line Trace** (`P`) | Returns all raycast hits | `Start:Vector3; End:Vector3` | `Hits:Array<HitResult>` | `Channel:Visibility; SortByDistance:Bool=true` |
| **Sphere Trace** (`P`) | Sweeps spherical collision | `Start:Vector3; End:Vector3; Radius:Float` | `Hit:HitResult; HasHit:Bool` | `Channel:Visibility; IgnoreSelf:Bool=true` |
| **Box Trace** (`P`) | Sweeps oriented box | `Start:Vector3; End:Vector3; HalfExtents:Vector3; Rotation:Quat` | `Hit:HitResult; HasHit:Bool` | `Channel:Visibility` |
| **Capsule Trace** (`P`) | Sweeps capsule | `Start:Vector3; End:Vector3; Radius:Float; HalfHeight:Float` | `Hit:HitResult; HasHit:Bool` | `Channel:Visibility` |
| **Sphere Overlap** (`P`) | Queries actors in sphere | `Center:Vector3; Radius:Float` | `Components:Array<ComponentRef>` | `ObjectMask:CollisionObjectMask; MaxCount:Int32=0` |
| **Box Overlap** (`P`) | Queries oriented box | `Center:Vector3; Extents:Vector3; Rotation:Quat` | `Components:Array<ComponentRef>` | `ObjectMask:CollisionObjectMask` |
| **Capsule Overlap** (`P`) | Queries capsule | `Center:Vector3; Radius:Float; HalfHeight:Float` | `Components:Array<ComponentRef>` | `ObjectMask:CollisionObjectMask` |
| **Closest Collision Point** (`P`) | Finds nearest contact point | `Component:PrimitiveComponentRef; Point:Vector3` | `Closest:Vector3; Distance:Float; Valid:Bool` | `—` |
| **Break Hit Result** (`P`) | Splits contact struct | `Hit:HitResult` | `Actor:ActorRef?; Component:ComponentRef?; Point:Vector3; Normal:Vector3; Distance:Float; Material:PhysicsMaterialRef?` | `—` |
| **Set Collision Enabled** (`A`) | Sets collision participation | `Component:PrimitiveComponentRef; Mode:CollisionMode` | `Applied:Bool` | `Mode:None/Query/Physics/QueryPhysics` |
| **Set Collision Response** (`A`) | Sets channel response | `Component:PrimitiveComponentRef; Channel:CollisionChannel; Response:CollisionResponse` | `Applied:Bool` | `Propagate:Bool=false` |
| **Ignore Actor While Moving** (`A`) | Excludes movement collision target | `Component:PrimitiveComponentRef; Actor:ActorRef; Ignore:Bool` | `Applied:Bool` | `—` |
| **Get Overlapping Actors** (`P`) | Reads overlapping actor handles | `Component:PrimitiveComponentRef` | `Actors:Array<ActorRef>` | `ClassFilter:ClassRef?` |

### 4.18 CRXSH physics and constraints (25 nodes)

**Family icon:** `xg/node_physics` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Set Simulate Physics** (`A`) | Toggles rigid-body simulation | `Body:PrimitiveComponentRef; Enabled:Bool` | `Applied:Bool` | `WakeOnEnable:Bool=true` |
| **Get Simulate Physics** (`P`) | Reads dynamic physics state | `Body:PrimitiveComponentRef` | `Enabled:Bool` | `—` |
| **Add Force** (`A`) | Applies continuous force | `Body:PhysicsBodyRef; Force:Vector3` | `Applied:Bool` | `Space:World/Local; AccelerationChange:Bool=false` |
| **Add Force At Location** (`A`) | Applies force at contact point | `Body:PhysicsBodyRef; Force:Vector3; Position:Vector3` | `Applied:Bool` | `—` |
| **Add Impulse** (`A`) | Applies instant momentum | `Body:PhysicsBodyRef; Impulse:Vector3` | `Applied:Bool` | `VelocityChange:Bool=false` |
| **Add Impulse At Location** (`A`) | Applies off-center impulse | `Body:PhysicsBodyRef; Impulse:Vector3; Position:Vector3` | `Applied:Bool` | `—` |
| **Add Torque** (`A`) | Applies rotational force | `Body:PhysicsBodyRef; Torque:Vector3` | `Applied:Bool` | `Units:NewtonMeters` |
| **Set Linear Velocity** (`A`) | Overrides physical velocity | `Body:PhysicsBodyRef; Velocity:Vector3` | `Applied:Bool` | `Add:Bool=false` |
| **Get Linear Velocity** (`P`) | Samples body motion | `Body:PhysicsBodyRef` | `Velocity:Vector3` | `Space:World` |
| **Set Angular Velocity** (`A`) | Overrides rotational velocity | `Body:PhysicsBodyRef; Velocity:Vector3` | `Applied:Bool` | `Unit:RadiansPerSecond` |
| **Get Angular Velocity** (`P`) | Reads angular velocity | `Body:PhysicsBodyRef` | `Velocity:Vector3` | `Unit:RadiansPerSecond` |
| **Set Gravity Enabled** (`A`) | Enables gravity response | `Body:PhysicsBodyRef; Enabled:Bool` | `Applied:Bool` | `—` |
| **Set Gravity Scale** (`A`) | Scales gravity acceleration | `Body:PhysicsBodyRef; Scale:Float` | `Applied:Bool` | `Scale:Float=1` |
| **Set Mass** (`A`) | Overrides rigid-body mass | `Body:PhysicsBodyRef; Mass:Float` | `Applied:Bool` | `Unit:Kilograms; RecomputeInertia:Bool=true` |
| **Get Mass** (`P`) | Reads rigid-body mass | `Body:PhysicsBodyRef` | `Kilograms:Float` | `—` |
| **Set Linear Damping** (`A`) | Changes translational drag | `Body:PhysicsBodyRef; Damping:Float` | `Applied:Bool` | `Damping:Float=0.01` |
| **Set Angular Damping** (`A`) | Changes spin drag | `Body:PhysicsBodyRef; Damping:Float` | `Applied:Bool` | `Damping:Float=0.05` |
| **Wake Body** (`A`) | Wakes sleeping rigid body | `Body:PhysicsBodyRef` | `Woke:Bool` | `—` |
| **Sleep Body** (`A`) | Puts body to sleep | `Body:PhysicsBodyRef` | `Slept:Bool` | `—` |
| **Get Physical Material** (`P`) | Reads surface coefficient asset | `Body:PhysicsBodyRef` | `Material:PhysicsMaterialRef?` | `—` |
| **Create Constraint** (`A`) | Adds rigid-body joint | `A:PhysicsBodyRef; B:PhysicsBodyRef; FrameA:Transform; FrameB:Transform` | `Constraint:ConstraintHandle?` | `Mode:Fixed/Hinge/Ball/Slider/SixDOF; BreakForce:Float=0` |
| **Set Constraint Limits** (`A`) | Updates joint freedom | `Constraint:ConstraintHandle; Linear:Vector3; Angular:Vector3` | `Applied:Bool` | `Mode:Locked/Limited/Free` |
| **Break Constraint** (`A`) | Removes joint | `Constraint:ConstraintHandle` | `Removed:Bool` | `—` |
| **Apply Radial Force** (`A`) | Applies force around origin | `Center:Vector3; Radius:Float; Strength:Float` | `Affected:Int32` | `Falloff:Constant/Linear; Impulse:Bool=false` |
| **Get Body Contacts** (`P`) | Reads physics-step contacts | `Body:PhysicsBodyRef` | `Contacts:Array<ContactPoint>` | `Snapshot:LatestFixedStep` |

### 4.19 Animation runtime and skeleton (16 nodes)

**Family icon:** `xg/node_animation` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Play Animation** (`A`) | Plays skeletal clip | `Mesh:SkeletalMeshComponentRef; Clip:AnimationClipRef` | `Playing:Bool` | `Loop:Bool=false; Rate:Float=1; Start:Seconds=0` |
| **Stop Animation** (`A`) | Halts clip playback | `Mesh:SkeletalMeshComponentRef` | `Stopped:Bool` | `BlendOut:Seconds=0.2` |
| **Play Montage** (`A`) | Plays animation montage | `Mesh:SkeletalMeshComponentRef; Montage:MontageRef` | `Handle:MontageHandle` | `Rate:Float=1; Section:Name` |
| **Stop Montage** (`A`) | Stops montage | `Handle:MontageHandle` | `Stopped:Bool` | `BlendOut:Seconds=0.2` |
| **Jump Montage Section** (`A`) | Moves montage playhead | `Handle:MontageHandle; Section:Name` | `Succeeded:Bool` | `—` |
| **Get Animation Instance** (`P`) | Reads animation runtime instance | `Mesh:SkeletalMeshComponentRef` | `Instance:AnimationInstanceRef?` | `—` |
| **Set Animation Parameter** (`A`) | Assigns anim parameter | `Mesh:SkeletalMeshComponentRef; Name:Name; Value:T` | `Assigned:Bool` | `Type:TypeRef` |
| **Get Animation Parameter** (`P`) | Reads anim parameter | `Mesh:SkeletalMeshComponentRef; Name:Name` | `Value:T; Found:Bool` | `Type:TypeRef` |
| **Set Skeletal Mesh** (`A`) | Changes skeletal asset | `Mesh:SkeletalMeshComponentRef; Asset:SkeletalMeshRef` | `Applied:Bool` | `Reinitialize:Bool=true` |
| **Get Bone Transform** (`P`) | Reads skeletal bone pose | `Mesh:SkeletalMeshComponentRef; Bone:Name` | `Transform:Transform; Found:Bool` | `Space:World/Component/Local` |
| **Set Bone Transform** (`A`) | Applies procedural bone override | `Mesh:SkeletalMeshComponentRef; Bone:Name; Transform:Transform` | `Applied:Bool` | `Space:Component; Alpha:Float=1; Phase:PostAnimation` |
| **Get Socket Transform** (`P`) | Reads named bone socket | `Mesh:SkeletalMeshComponentRef; Socket:Name` | `Transform:Transform; Found:Bool` | `Space:World` |
| **Attach To Socket** (`A`) | Attaches actor to bone | `Actor:ActorRef; Mesh:SkeletalMeshComponentRef; Socket:Name` | `Attached:Bool` | `Rules:Snap/KeepWorld/KeepLocal` |
| **Set Morph Target** (`A`) | Sets blendshape weight | `Mesh:SkeletalMeshComponentRef; Target:Name; Weight:Float` | `Applied:Bool` | `Clamp:Bool=true` |
| **Get Animation Curve Value** (`P`) | Samples active curve | `Mesh:SkeletalMeshComponentRef; Curve:Name` | `Value:Float; Found:Bool` | `—` |
| **Set Root Motion Enabled** (`A`) | Enables root-motion mode | `Mesh:SkeletalMeshComponentRef; Enabled:Bool` | `Applied:Bool` | `Mode:Extract/Apply/Ignore` |

### 4.20 Animation pose graph and states (25 nodes)

**Family icon:** `xg/node_animation` · **Phase:** Advanced · **Graph:** Animation/Pose/State Graph.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Animation Graph Entry** (`G`) | Provides animation inputs | `—` | `Pose:Pose` | `Skeleton:SkeletonRef; ThreadSafe:Bool=true` |
| **Output Pose** (`G`) | Declares final evaluated pose | `Pose:Pose` | `—` | `OutputRole:FinalPose` |
| **Sequence Player** (`G`) | Samples animation track | `Clip:AnimationClipRef; Time:Float` | `Pose:Pose; Remaining:Float` | `Loop:Bool=true; Rate:Float=1; SyncGroup:Name` |
| **Blend Poses By Bool** (`G`) | Chooses and blends poses | `Condition:Bool; A:Pose; B:Pose` | `Pose:Pose` | `Blend:Seconds=0.2` |
| **Blend Poses By Int** (`G`) | Index-driven pose blend | `Index:Int32; Poses:Pose[N]` | `Pose:Pose` | `Count:Int32=2; Blend:Seconds=0.2` |
| **Blend Poses By Enum** (`G`) | Enum-driven pose blend | `State:Enum; Poses:Pose[N]` | `Pose:Pose` | `EnumType:TypeRef; Blend:Seconds=0.2` |
| **Layered Blend Per Bone** (`G`) | Overlays masked skeletal poses | `Base:Pose; Layers:Pose[N]` | `Pose:Pose` | `BoneMasks:BoneMaskList; MeshSpaceRotation:Bool=false` |
| **Additive Blend** (`G`) | Applies additive motion | `Base:Pose; Additive:Pose; Alpha:Float` | `Pose:Pose` | `Space:Local/Mesh` |
| **Blend Space Player** (`G`) | Samples 1D/2D blend space | `BlendSpace:BlendSpaceRef; X:Float; Y:Float` | `Pose:Pose` | `Loop:Bool=true; Smoothing:Float=0.1` |
| **Aim Offset** (`G`) | Blends aim directional poses | `Base:Pose; Yaw:Degrees; Pitch:Degrees` | `Pose:Pose` | `Asset:AimOffsetRef` |
| **State Machine** (`G`) | Evaluates nested animation FSM | `Parameters:Dynamic` | `Pose:Pose` | `Graph:GraphId; ResetOnReenter:Bool=false` |
| **State Entry** (`G`) | Defines first animation state | `—` | `Transition:Transition` | `Initial:StateId` |
| **State** (`G`) | Defines state pose subgraph | `Enter:Transition` | `Pose:Pose; Exit:Transition` | `Name:Name; Graph:GraphId` |
| **State Transition** (`G`) | Moves between animation states | `Source:StateRef; Target:StateRef; Rule:Bool` | `Allowed:Bool` | `Priority:Int32=0; Blend:Seconds=0.2; Interrupt:HigherPriority` |
| **Any State** (`G`) | Allows globally applicable transition | `—` | `Transition:Transition` | `AllowSelf:Bool=false` |
| **Save Cached Pose** (`G`) | Caches evaluated pose | `Pose:Pose` | `Cached:Pose` | `Name:Name` |
| **Use Cached Pose** (`G`) | Recovers cached pose | `—` | `Pose:Pose` | `Name:Name` |
| **Two Bone IK** (`G`) | Solves 3-joint IK chain | `Pose:Pose; Target:Vector3; Pole:Vector3` | `Pose:Pose` | `Root:Name; Joint:Name; Tip:Name; Alpha:Float=1` |
| **FABRIK IK** (`G`) | Solves multi-joint IK | `Pose:Pose; Target:Transform` | `Pose:Pose` | `Root:Name; Tip:Name; Iterations:Int32=12; Tolerance:Float=0.001` |
| **Look At Bone** (`G`) | Rotates bone to aim point | `Pose:Pose; Target:Vector3` | `Pose:Pose` | `Bone:Name; Axis:Vector3; Clamp:Degrees=90` |
| **Modify Bone** (`G`) | Applies bone transform override | `Pose:Pose; Transform:Transform` | `Pose:Pose` | `Bone:Name; Mode:Add/Replace; Space:Component; Alpha:Float=1` |
| **Copy Bone** (`G`) | Copies bone transform | `Pose:Pose` | `Pose:Pose` | `Source:Name; Target:Name; Translation:Bool=true; Rotation:Bool=true; Scale:Bool=false` |
| **Spring Bone** (`G`) | Simulates bone secondary motion | `Pose:Pose` | `Pose:Pose` | `Bone:Name; Stiffness:Float=40; Damping:Float=4` |
| **Capture Pose Snapshot** (`G`) | Saves skeletal snapshot | `Mesh:SkeletalMeshComponentRef` | `Snapshot:PoseSnapshot` | `Space:Component` |
| **Apply Pose Snapshot** (`G`) | Blends snapshot into pose | `Base:Pose; Snapshot:PoseSnapshot; Alpha:Float` | `Pose:Pose` | `—` |

### 4.21 AI controllers, behavior and perception (14 nodes)

**Family icon:** `xg/node_ai` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Run Behavior Tree** (`A`) | Starts AI behavior controller | `AI:AIControllerRef; Tree:BehaviorTreeRef` | `Started:Bool` | `Restart:Bool=false` |
| **Stop Behavior Tree** (`A`) | Stops AI tree | `AI:AIControllerRef` | `Stopped:Bool` | `Mode:Graceful/Immediate` |
| **Get Blackboard Value** (`P`) | Reads AI memory entry | `Blackboard:BlackboardRef; Key:Name` | `Value:T; Found:Bool` | `Type:TypeRef` |
| **Set Blackboard Value** (`A`) | Writes AI memory entry | `Blackboard:BlackboardRef; Key:Name; Value:T` | `Set:Bool` | `Type:TypeRef` |
| **Clear Blackboard Value** (`A`) | Clears AI memory entry | `Blackboard:BlackboardRef; Key:Name` | `Cleared:Bool` | `—` |
| **AI Move To** (`D`) | Moves AI pawn to goal | `Pawn:PawnRef; Location:Vector3; Target:ActorRef?` | `Succeeded:Exec; Failed:Exec` | `Acceptance:Float=50; Partial:Bool=true; StopOnOverlap:Bool=true` |
| **Stop AI Movement** (`A`) | Cancels AI movement | `Controller:AIControllerRef` | `Stopped:Bool` | `—` |
| **Set AI Focus** (`A`) | Points attention toward actor | `Controller:AIControllerRef; Target:ActorRef` | `Set:Bool` | `Priority:Gameplay` |
| **Clear AI Focus** (`A`) | Removes focused object | `Controller:AIControllerRef` | `Cleared:Bool` | `Priority:Gameplay` |
| **Get Perceived Actors** (`P`) | Queries AI perception | `Sensor:PerceptionComponentRef` | `Actors:Array<ActorRef>` | `Sense:Sight/Hearing/All; CurrentlySensed:Bool=true` |
| **Register AI Stimulus** (`A`) | Sends sensory stimulus | `Source:ActorRef; Position:Vector3` | `Registered:Bool` | `Sense:Hearing; Strength:Float=1; Range:Float=0` |
| **Set AI Team** (`A`) | Changes team affiliation | `Controller:AIControllerRef; Team:Int32` | `Set:Bool` | `—` |
| **Get AI Attitude** (`P`) | Evaluates relationship | `A:ActorRef; B:ActorRef` | `Attitude:Friendly/Neutral/Hostile` | `TeamPolicy:Generic` |
| **Run Environment Query** (`D`) | Evaluates environment candidates | `Query:EQSQueryRef; Context:ActorRef` | `Completed:Exec; Failed:Exec; Results:Array<Vector3>` | `Mode:Best/All` |

### 4.22 Navigation and paths (8 nodes)

**Family icon:** `xg/node_navigation` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Find Nav Path** (`P`) | Builds path between points | `Start:Vector3; Goal:Vector3` | `Path:NavPathRef?; Success:Bool` | `Agent:NavAgentRef; AllowPartial:Bool=true` |
| **Random Reachable Point** (`P`) | Samples nav-mesh target | `Origin:Vector3; Radius:Float` | `Point:Vector3; Found:Bool` | `Agent:NavAgentRef; Seed:Int64?` |
| **Project To Navigation** (`P`) | Finds nearest navigable point | `Point:Vector3` | `Projected:Vector3; Found:Bool` | `Agent:NavAgentRef; Extent:Vector3=(50,50,200)` |
| **Get Path Length** (`P`) | Measures nav path | `Path:NavPathRef` | `Length:Float` | `—` |
| **Get Path Points** (`P`) | Extracts path corners | `Path:NavPathRef` | `Points:Array<Vector3>` | `—` |
| **Is Reachable** (`P`) | Tests nav reachability | `Start:Vector3; Goal:Vector3` | `Reachable:Bool` | `Agent:NavAgentRef` |
| **Set Area Cost** (`A`) | Updates nav cost settings | `Agent:NavAgentRef; Area:NavAreaRef; Cost:Float` | `Applied:Bool` | `Cost:Float=1` |
| **Request Nav Rebuild** (`A`) | Schedules nav data rebuild | `Bounds:Bounds3` | `Queued:Bool` | `Scope:Region/World; Priority:Normal` |

### 4.23 Audio and mixing (15 nodes)

**Family icon:** `xg/node_audio` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Play Sound 2D** (`A`) | Plays non-spatial sound | `Sound:SoundRef` | `Voice:AudioHandle` | `Volume:Float=1; Pitch:Float=1; Bus:AudioBusRef?` |
| **Play Sound At Location** (`A`) | Plays spatial sound | `Sound:SoundRef; Position:Vector3` | `Voice:AudioHandle` | `Volume:Float=1; Attenuation:AttenuationRef?; Concurrency:ConcurrencyRef?` |
| **Spawn Audio Component** (`A`) | Instantiates reusable emitter | `Sound:SoundRef; Parent:SceneComponentRef?` | `Component:AudioComponentRef?` | `AutoPlay:Bool=true; AutoDestroy:Bool=true` |
| **Stop Sound** (`A`) | Stops audio voice | `Voice:AudioHandle` | `Stopped:Bool` | `FadeOut:Seconds=0` |
| **Pause Sound** (`A`) | Pauses audio voice | `Voice:AudioHandle` | `Paused:Bool` | `—` |
| **Resume Sound** (`A`) | Resumes audio voice | `Voice:AudioHandle` | `Resumed:Bool` | `—` |
| **Set Volume** (`A`) | Adjusts per-voice gain | `Voice:AudioHandle; Value:Float` | `Applied:Bool` | `Fade:Seconds=0` |
| **Set Pitch** (`A`) | Adjusts playback rate | `Voice:AudioHandle; Value:Float` | `Applied:Bool` | `Pitch:Float=1` |
| **Set Sound Parameter** (`A`) | Changes procedural audio input | `Voice:AudioHandle; Parameter:Name; Value:T` | `Applied:Bool` | `Type:Float/Bool/Int/Wave` |
| **Get Playback Time** (`P`) | Reads voice playhead | `Voice:AudioHandle` | `Seconds:Float` | `—` |
| **Set Bus Volume** (`A`) | Adjusts audio mix bus | `Bus:AudioBusRef; Volume:Float` | `Applied:Bool` | `Fade:Seconds=0` |
| **Push Mix Snapshot** (`A`) | Activates preset mixing state | `Snapshot:AudioMixRef` | `Added:Bool` | `Fade:Seconds=0.25` |
| **Pop Mix Snapshot** (`A`) | Removes mixing state | `Snapshot:AudioMixRef` | `Removed:Bool` | `Fade:Seconds=0.25` |
| **Set Audio Listener** (`A`) | Overrides listener transform | `Player:Int32; Transform:Transform` | `Applied:Bool` | `Listener:Int32=0` |
| **Play Dialogue** (`A`) | Plays voiced dialogue + subtitles | `Dialogue:DialogueRef; Speaker:ActorRef?` | `Handle:DialogueHandle` | `Subtitles:Bool=true; Priority:Int32=0` |

### 4.24 Materials, meshes and rendering (19 nodes)

**Family icon:** `xg/node_material` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Create Dynamic Material** (`A`) | Creates modifiable material instance | `Mesh:MeshComponentRef; Slot:Int32` | `Material:MaterialInstanceRef?` | `Parent:MaterialRef?; Name:Name` |
| **Set Material** (`A`) | Assigns mesh material | `Mesh:MeshComponentRef; Material:MaterialRef; Slot:Int32` | `Applied:Bool` | `Slot:Int32=0` |
| **Get Material** (`P`) | Reads mesh material | `Mesh:MeshComponentRef; Slot:Int32` | `Material:MaterialRef?` | `—` |
| **Set Scalar Material Parameter** (`A`) | Writes scalar shader input | `Material:MaterialInstanceRef; Name:Name; Value:Float` | `Set:Bool` | `—` |
| **Set Vector Material Parameter** (`A`) | Writes vector shader input | `Material:MaterialInstanceRef; Name:Name; Value:LinearColor` | `Set:Bool` | `—` |
| **Set Texture Material Parameter** (`A`) | Writes texture shader input | `Material:MaterialInstanceRef; Name:Name; Texture:TextureRef` | `Set:Bool` | `—` |
| **Get Scalar Material Parameter** (`P`) | Reads scalar shader input | `Material:MaterialInstanceRef; Name:Name` | `Value:Float; Found:Bool` | `—` |
| **Set Mesh Visibility** (`A`) | Toggles drawing | `Mesh:MeshComponentRef; Visible:Bool` | `Applied:Bool` | `Propagate:Bool=true` |
| **Set Cast Shadow** (`A`) | Toggles shadow participation | `Mesh:PrimitiveComponentRef; Enabled:Bool` | `Applied:Bool` | `—` |
| **Set Custom Depth** (`A`) | Toggles custom depth pass | `Mesh:PrimitiveComponentRef; Enabled:Bool` | `Applied:Bool` | `Stencil:Byte=0` |
| **Set Mesh LOD Bias** (`A`) | Changes mesh detail preference | `Mesh:MeshComponentRef; Bias:Int32` | `Applied:Bool` | `Bias:Int32=0` |
| **Set Static Mesh** (`A`) | Changes static mesh asset | `Component:StaticMeshComponentRef; Asset:StaticMeshRef` | `Applied:Bool` | `RebuildCollision:Bool=true` |
| **Add Mesh Instance** (`A`) | Adds instanced static mesh | `Component:InstancedMeshComponentRef; Transform:Transform` | `Index:Int32` | `Space:World/Local` |
| **Remove Mesh Instance** (`A`) | Removes instanced static mesh | `Component:InstancedMeshComponentRef; Index:Int32` | `Removed:Bool` | `PreserveOrder:Bool=false` |
| **Set Mesh Instance Transform** (`A`) | Changes instance placement | `Component:InstancedMeshComponentRef; Index:Int32; Transform:Transform` | `Applied:Bool` | `Space:World/Local; RenderDirty:Bool=true` |
| **Set Custom Primitive Data** (`A`) | Writes per-mesh float channel | `Mesh:PrimitiveComponentRef; Index:Int32; Value:Float` | `Applied:Bool` | `Index:Int32=0` |
| **Create Render Target** (`A`) | Allocates offscreen target | `Width:Int32; Height:Int32` | `Target:RenderTargetRef?` | `Format:RGBA16F; Mips:Bool=false` |
| **Clear Render Target** (`A`) | Clears image target | `Target:RenderTargetRef; Color:LinearColor` | `Cleared:Bool` | `—` |
| **Capture Scene** (`A`) | Updates scene capture target | `Capture:SceneCaptureComponentRef` | `Captured:Bool` | `Mode:Once` |

### 4.25 Lighting and Lumenite GI (13 nodes)

**Family icon:** `xg/node_lighting` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Set Light Intensity** (`A`) | Changes emitter brightness | `Light:LightComponentRef; Value:Float` | `Applied:Bool` | `Unit:Lumens/Candelas/Lux; ClampPositive:Bool=true` |
| **Set Light Color** (`A`) | Changes light hue | `Light:LightComponentRef; Color:LinearColor` | `Applied:Bool` | `—` |
| **Set Light Temperature** (`A`) | Sets color temperature | `Light:LightComponentRef; Kelvin:Float` | `Applied:Bool` | `Kelvin:Float=6500` |
| **Set Light Radius** (`A`) | Changes point-light range | `Light:PointLightComponentRef; Radius:Float` | `Applied:Bool` | `—` |
| **Set Light Cast Shadows** (`A`) | Enables dynamic shadows | `Light:LightComponentRef; Enabled:Bool` | `Applied:Bool` | `—` |
| **Set Skylight Intensity** (`A`) | Changes environment contribution | `Skylight:SkyLightComponentRef; Intensity:Float` | `Applied:Bool` | `—` |
| **Recapture Skylight** (`A`) | Queues sky environment capture | `Skylight:SkyLightComponentRef` | `Queued:Bool` | `Async:Bool=true` |
| **Set Exposure Compensation** (`A`) | Adjusts automatic exposure | `Camera:CameraComponentRef; EV:Float` | `Applied:Bool` | `—` |
| **Set Lumenite Quality** (`A`) | Changes realtime-GI quality | `World:WorldRef; Tier:QualityTier` | `Applied:Bool` | `RuntimeMutable:Bool=false; Fallback:SSGI` |
| **Enable Lumenite GI** (`A`) | Toggles advanced dynamic GI | `World:WorldRef; Enabled:Bool` | `Applied:Bool` | `Capability:LumeniteGI` |
| **Enable Lumenite Reflections** (`A`) | Toggles reflections backend | `World:WorldRef; Enabled:Bool` | `Applied:Bool` | `Fallback:SSR/Probes` |
| **Invalidate GI Region** (`A`) | Refreshes GI around moving scene | `Bounds:Bounds3` | `Queued:Bool` | `Priority:Normal; BudgetHint:Float=1` |
| **Get Lighting Quality** (`P`) | Reads active lighting mode | `World:WorldRef` | `Tier:QualityTier; GI:GIBackend` | `—` |

### 4.26 Luma VFX runtime particle control (16 nodes)

**Family icon:** `xg/node_vfx` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Spawn VFX At Location** (`A`) | Spawns VFX instance | `Effect:VFXSystemRef; Transform:Transform` | `Instance:VFXInstanceRef?` | `AutoDestroy:Bool=true; Pooling:Bool=true; Seed:Int64?` |
| **Spawn VFX Attached** (`A`) | Spawns effect on parent | `Effect:VFXSystemRef; Parent:SceneComponentRef` | `Instance:VFXInstanceRef?` | `Socket:Name; Rule:KeepRelative; AutoDestroy:Bool=true` |
| **Activate VFX** (`A`) | Starts particle system | `Instance:VFXInstanceRef` | `Active:Bool` | `Reset:Bool=false` |
| **Deactivate VFX** (`A`) | Stops particle generation | `Instance:VFXInstanceRef` | `Inactive:Bool` | `KillExisting:Bool=false` |
| **Destroy VFX** (`A`) | Frees effect instance | `Instance:VFXInstanceRef` | `Destroyed:Bool` | `Immediate:Bool=false` |
| **Set VFX Float** (`A`) | Exposes numeric emitter value | `Instance:VFXInstanceRef; Parameter:Name; Value:Float` | `Set:Bool` | `—` |
| **Set VFX Vector** (`A`) | Exposes vector emitter value | `Instance:VFXInstanceRef; Parameter:Name; Value:Vector3` | `Set:Bool` | `—` |
| **Set VFX Color** (`A`) | Exposes color emitter value | `Instance:VFXInstanceRef; Parameter:Name; Value:LinearColor` | `Set:Bool` | `—` |
| **Set VFX Actor** (`A`) | Binds emitter to actor | `Instance:VFXInstanceRef; Parameter:Name; Actor:ActorRef` | `Set:Bool` | `OnDestroyed:Clear` |
| **Set VFX Texture** (`A`) | Binds image parameter | `Instance:VFXInstanceRef; Parameter:Name; Texture:TextureRef` | `Set:Bool` | `—` |
| **Set VFX Spawn Rate** (`A`) | Changes emitter rate | `Instance:VFXInstanceRef; Emitter:Name; Rate:Float` | `Set:Bool` | `Rate:Float=10` |
| **Spawn VFX Burst** (`A`) | Instantly emits particles | `Instance:VFXInstanceRef; Emitter:Name; Count:Int32` | `Spawned:Int32` | `MaxCount:Int32=100000` |
| **Get VFX Bounds** (`P`) | Gets effect bounding box | `Instance:VFXInstanceRef` | `Bounds:Bounds3` | `—` |
| **Get VFX Particle Count** (`P`) | Gets cached alive count | `Instance:VFXInstanceRef` | `Count:Int32` | `IncludeGPU:Bool=true; Readback:CachedAsync` |
| **Set VFX Visibility** (`A`) | Toggles effect rendering | `Instance:VFXInstanceRef; Visible:Bool` | `Applied:Bool` | `PauseSimulation:Bool=false` |
| **Send VFX Event** (`A`) | Dispatches particle event | `Instance:VFXInstanceRef; Name:Name; Payload:Struct` | `Sent:Bool` | `PayloadType:StructRef` |

### 4.27 Canvas UI widget operations (16 nodes)

**Family icon:** `xg/node_ui` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Create Widget** (`A`) | Instantiates UI Canvas widget | `Class:ClassRef<Widget>; Player:Int32` | `Widget:WidgetRef?` | `Owner:Player/World; AutoInitialize:Bool=true` |
| **Add Widget To Viewport** (`A`) | Makes widget visible | `Widget:WidgetRef` | `Added:Bool` | `ZOrder:Int32=0; Layer:Default` |
| **Remove Widget** (`A`) | Removes UI widget | `Widget:WidgetRef` | `Removed:Bool` | `Destroy:Bool=false` |
| **Set Widget Visibility** (`A`) | Sets display and hit testing | `Widget:WidgetRef; Visible:Bool` | `Applied:Bool` | `Mode:Visible/Hidden/Collapsed/HitTestInvisible` |
| **Set Widget Text** (`A`) | Changes text content | `Widget:TextWidgetRef; Value:Text` | `Applied:Bool` | `—` |
| **Set Widget Image** (`A`) | Changes UI image | `Widget:ImageWidgetRef; Texture:TextureRef` | `Applied:Bool` | `Tint:LinearColor=White` |
| **Set Widget Progress** (`A`) | Sets fill amount | `Widget:ProgressBarRef; Value:Float` | `Applied:Bool` | `Clamp:Bool=true` |
| **Set Widget Enabled** (`A`) | Allows/disallows input | `Widget:WidgetRef; Enabled:Bool` | `Applied:Bool` | `—` |
| **Focus Widget** (`A`) | Sets UI navigation focus | `Widget:WidgetRef; Player:Int32` | `Focused:Bool` | `Cause:Programmatic` |
| **Set Widget Position** (`A`) | Changes Canvas slot position | `Widget:WidgetRef; Position:Vector2` | `Applied:Bool` | `Space:Local/Viewport` |
| **Set Widget Size** (`A`) | Changes layout dimensions | `Widget:WidgetRef; Size:Vector2` | `Applied:Bool` | `RespectConstraints:Bool=true` |
| **Play Widget Animation** (`A`) | Animates UI timeline | `Widget:WidgetRef; Animation:UIAnimationRef` | `Handle:UIAnimationHandle` | `Rate:Float=1; Loop:Bool=false` |
| **Stop Widget Animation** (`A`) | Halts UI timeline | `Handle:UIAnimationHandle` | `Stopped:Bool` | `RestoreStart:Bool=false` |
| **Bind Widget Property** (`A`) | Connects viewmodel value | `Widget:WidgetRef; Member:Name; Source:PropertyPath` | `Binding:BindingHandle?` | `Update:OnChange; Converter:FunctionRef?` |
| **Unbind Widget Property** (`A`) | Releases viewmodel subscription | `Binding:BindingHandle` | `Removed:Bool` | `—` |
| **Show Tooltip** (`A`) | Opens anchored help display | `Text:Text; Anchor:WidgetRef` | `Handle:TooltipHandle` | `Delay:Seconds=0.3` |

### 4.28 Canvas UI callbacks (12 nodes)

**Family icon:** `xg/node_ui` · **Phase:** Beta · **Graph:** UI Canvas Widget Graph.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **On Widget Construct** (`E`) | UI setup callback | `—` | `Triggered:Exec; Widget:WidgetRef` | `—` |
| **On Widget Destruct** (`E`) | UI release callback | `—` | `Triggered:Exec; Widget:WidgetRef` | `—` |
| **On Button Clicked** (`E`) | UI click callback | `—` | `Triggered:Exec; Button:ButtonWidgetRef` | `WidgetPath:WidgetPath; RequireEnabled:Bool=true` |
| **On Button Pressed** (`E`) | Pointer/button press callback | `—` | `Triggered:Exec; Button:ButtonWidgetRef` | `WidgetPath:WidgetPath` |
| **On Button Released** (`E`) | Pointer/button release callback | `—` | `Triggered:Exec; Button:ButtonWidgetRef` | `WidgetPath:WidgetPath` |
| **On Text Changed** (`E`) | User text update callback | `—` | `Triggered:Exec; Text:Text` | `Field:WidgetPath; DebounceMs:Int32=0` |
| **On Text Committed** (`E`) | User text commit callback | `—` | `Triggered:Exec; Text:Text; Method:CommitMethod` | `Field:WidgetPath` |
| **On Slider Changed** (`E`) | Slider dragging callback | `—` | `Triggered:Exec; Value:Float` | `Slider:WidgetPath` |
| **On Checkbox Changed** (`E`) | Selection toggle callback | `—` | `Triggered:Exec; Checked:Bool` | `Checkbox:WidgetPath` |
| **On Selection Changed** (`E`) | List selection callback | `—` | `Triggered:Exec; Value:Any` | `List:WidgetPath` |
| **On Widget Focus Changed** (`E`) | Keyboard/gamepad focus callback | `—` | `Triggered:Exec; Focused:Bool` | `Widget:WidgetPath` |
| **On Widget Drag Drop** (`E`) | Accepted drag-drop callback | `—` | `Triggered:Exec; Payload:DragPayload` | `Widget:WidgetPath; AcceptedTypes:TypeList` |

### 4.29 Networking, replication and RPC (16 nodes)

**Family icon:** `xg/node_network` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Has Authority** (`P`) | Tests authoritative simulation | `Actor:ActorRef` | `Authority:Bool` | `—` |
| **Is Locally Controlled** (`P`) | Tests player ownership | `Pawn:PawnRef` | `Local:Bool` | `—` |
| **Get Network Role** (`P`) | Reads replication role | `Actor:ActorRef` | `Role:NetworkRole` | `—` |
| **Get Owning Connection** (`P`) | Finds actor connection | `Actor:ActorRef` | `Connection:ConnectionRef?` | `—` |
| **Call Server RPC** (`A`) | Sends client request to authority | `Target:ObjectRef; Args:Dynamic` | `Queued:Bool` | `Function:RpcFunctionRef; Reliable:Bool=true; OwnershipRequired:Bool=true; RateLimit:RPCBudget` |
| **Call Client RPC** (`A`) | Sends server result to client | `Target:ObjectRef; Args:Dynamic` | `Queued:Bool` | `Function:RpcFunctionRef; Reliable:Bool=true` |
| **Call Multicast RPC** (`A`) | Broadcasts authority RPC | `Target:ObjectRef; Args:Dynamic` | `Queued:Bool` | `Function:RpcFunctionRef; Reliable:Bool=false; AuthorityRequired:Bool=true` |
| **Set Actor Replicates** (`A`) | Enables replication | `Actor:ActorRef; Enabled:Bool` | `Applied:Bool` | `AuthorityRequired:Bool=true` |
| **Set Replicate Movement** (`A`) | Enables movement sync | `Actor:ActorRef; Enabled:Bool` | `Applied:Bool` | `AuthorityRequired:Bool=true` |
| **Set Owner Relevancy** (`A`) | Sets owner visibility policy | `Actor:ActorRef; Enabled:Bool` | `Applied:Bool` | `AuthorityRequired:Bool=true` |
| **Force Net Update** (`A`) | Triggers replication consideration | `Actor:ActorRef` | `Queued:Bool` | `AuthorityRequired:Bool=true` |
| **Mark Property Dirty** (`A`) | Flags replicated property | `Actor:ActorRef; Member:PropertyPath` | `Marked:Bool` | `MustReplicate:Bool=true` |
| **Serialize Network Struct** (`A`) | Encodes typed payload | `Struct:T` | `Bytes:ByteArray; Success:Bool` | `Schema:Int32=1; MaxBytes:Int32=65536` |
| **Deserialize Network Struct** (`A`) | Decodes typed payload | `Bytes:ByteArray` | `Struct:T?; Success:Bool` | `Schema:Int32=1; RejectUnknown:Bool=false` |
| **Get Ping** (`P`) | Reads estimated peer latency | `Player:PlayerStateRef` | `Milliseconds:Float` | `Smooth:EWMA` |
| **Get Connection State** (`P`) | Reads active connection state | `Connection:ConnectionRef` | `State:ConnectionState` | `—` |

### 4.30 Network events (5 nodes)

**Family icon:** `xg/node_network` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **On Replicated Property** (`E`) | Replication delta event | `—` | `Triggered:Exec; Old:T; New:T` | `Member:PropertyPath; OnInitial:Bool=false` |
| **On Player Connected** (`E`) | Multiplayer join event | `—` | `Triggered:Exec; Player:PlayerStateRef` | `ServerOnly:Bool=true` |
| **On Player Disconnected** (`E`) | Multiplayer leave event | `—` | `Triggered:Exec; Player:PlayerStateRef; Reason:DisconnectReason` | `ServerOnly:Bool=true` |
| **On Network Role Changed** (`E`) | Authority role changed | `—` | `Triggered:Exec; Old:NetworkRole; New:NetworkRole` | `—` |
| **On Connection Lost** (`E`) | Network link failed | `—` | `Triggered:Exec; Reason:DisconnectReason` | `Player:Int32=0` |

### 4.31 Save games, persistence and settings (11 nodes)

**Family icon:** `xg/node_save` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Create Save Game** (`A`) | Allocates typed save record | `Class:ClassRef<SaveGame>` | `Created:Exec; Save:SaveGameRef?` | `SchemaVersion:Int32=1` |
| **Save Game To Slot** (`D`) | Writes save file atomically | `Save:SaveGameRef; Slot:String; User:Int32` | `Saved:Exec; Failed:Exec; Error:SaveError` | `Async:Bool=true; Compression:None/LZ4; Encryption:ProjectPolicy` |
| **Load Game From Slot** (`D`) | Loads typed save file | `Slot:String; User:Int32` | `Loaded:Exec; Failed:Exec; Save:SaveGameRef?` | `Async:Bool=true; ExpectedClass:ClassRef?` |
| **Does Save Exist** (`P`) | Checks saved record | `Slot:String; User:Int32` | `Exists:Bool` | `—` |
| **Delete Save Slot** (`D`) | Erases a saved record | `Slot:String; User:Int32` | `Deleted:Exec; Failed:Exec` | `Confirm:CallerResponsible` |
| **List Save Slots** (`D`) | Enumerates saves | `User:Int32` | `Completed:Exec; Slots:Array<SaveSlotInfo>` | `Autosaves:Bool=true` |
| **Get Save Field** (`P`) | Reads save struct member | `Save:SaveGameRef; Path:PropertyPath` | `Value:T; Found:Bool` | `—` |
| **Set Save Field** (`A`) | Writes save struct member | `Save:SaveGameRef; Path:PropertyPath; Value:T` | `Set:Bool` | `StrictType:Bool=true` |
| **Get User Setting** (`P`) | Reads preference | `Key:Name` | `Value:T; Found:Bool` | `Section:Name=Game; Default:T` |
| **Set User Setting** (`A`) | Changes preference | `Key:Name; Value:T` | `Set:Bool` | `Section:Name=Game; PersistNow:Bool=false` |
| **Apply User Settings** (`A`) | Commits settings | `—` | `Applied:Exec; Failed:Exec` | `SaveToDisk:Bool=true` |

### 4.32 Asset loading and data sources (10 nodes)

**Family icon:** `xg/node_asset` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Load Asset Sync** (`A`) | Loads asset synchronously | `Asset:SoftAssetRef<T>` | `Object:T?; Success:Bool` | `AllowBlocking:Bool=false` |
| **Load Asset Async** (`D`) | Streams soft reference | `Asset:SoftAssetRef<T>` | `Loaded:Exec; Failed:Exec; Object:T?` | `Priority:Normal; KeepAlive:Bool=true` |
| **Unload Asset** (`D`) | Releases streaming handle | `Handle:AssetLoadHandle` | `Unloaded:Exec` | `RequireNoOwners:Bool=true` |
| **Preload Bundle** (`D`) | Streams asset group | `Bundle:AssetBundleRef` | `Completed:Exec; Failed:Exec; Handle:AssetLoadHandle` | `Priority:Normal` |
| **Get Asset Metadata** (`P`) | Queries asset registry | `Asset:SoftAssetRef` | `Metadata:AssetMetadata?; Found:Bool` | `IncludeTags:Bool=true` |
| **Get Data Table Row** (`P`) | Reads typed row | `Table:DataTableRef; Row:Name` | `Value:T?; Found:Bool` | `RowType:StructRef` |
| **Get Data Row Names** (`P`) | Lists table keys | `Table:DataTableRef` | `Rows:Array<Name>` | `—` |
| **Sample Data Curve** (`P`) | Samples resource curve | `Curve:CurveRef; Time:Float` | `Value:Float` | `Extrapolate:Clamp` |
| **Load Localization Table** (`D`) | Streams translations | `Table:LocalizationTableRef` | `Loaded:Exec; Failed:Exec` | `Culture:Current` |
| **Get Data Asset Field** (`P`) | Reads structured asset field | `Asset:DataAssetRef; Member:PropertyPath` | `Value:T; Found:Bool` | `—` |

### 4.33 Gameplay framework and gameplay tags (16 nodes)

**Family icon:** `xg/node_gameplay` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Get Game Instance** (`P`) | Finds session singleton | `World:WorldRef` | `Game:GameInstanceRef?` | `—` |
| **Get Game Mode** (`P`) | Finds authoritative match rules | `World:WorldRef` | `Mode:GameModeRef?` | `ServerOnly:Bool=true` |
| **Get Game State** (`P`) | Reads replicated match state | `World:WorldRef` | `State:GameStateRef?` | `—` |
| **Get Player State** (`P`) | Reads player state | `Player:Int32` | `State:PlayerStateRef?` | `—` |
| **Get Player Pawn** (`P`) | Finds controlled character | `Player:Int32` | `Pawn:PawnRef?` | `—` |
| **Get All Controllers** (`P`) | Enumerates player controllers | `World:WorldRef` | `Controllers:Array<ControllerRef>` | `IncludeRemote:Bool=true` |
| **Add Gameplay Tag** (`A`) | Tags an object | `Owner:GameplayTagOwnerRef; Tag:GameplayTag` | `Added:Bool` | `—` |
| **Remove Gameplay Tag** (`A`) | Removes object tag | `Owner:GameplayTagOwnerRef; Tag:GameplayTag` | `Removed:Bool` | `—` |
| **Has Gameplay Tag** (`P`) | Tests hierarchical tag | `Owner:GameplayTagOwnerRef; Tag:GameplayTag` | `Result:Bool` | `Exact:Bool=false` |
| **Has All Tags** (`P`) | Tests full tag set | `Owner:GameplayTagOwnerRef; Tags:GameplayTagContainer` | `Result:Bool` | `Exact:Bool=false` |
| **Has Any Tags** (`P`) | Tests partial tag set | `Owner:GameplayTagOwnerRef; Tags:GameplayTagContainer` | `Result:Bool` | `Exact:Bool=false` |
| **Query Tags** (`P`) | Runs nested tag predicate | `Owner:GameplayTagOwnerRef; Query:GameplayTagQuery` | `Matches:Bool` | `—` |
| **Apply Gameplay Effect** (`A`) | Adds game modifier | `Target:ActorRef; Effect:GameplayEffectRef` | `Handle:GameplayEffectHandle?` | `Stack:EffectDefault; Source:ActorRef?` |
| **Remove Gameplay Effect** (`A`) | Removes game modifier | `Handle:GameplayEffectHandle` | `Removed:Bool` | `—` |
| **Activate Ability** (`A`) | Starts gameplay ability | `Actor:ActorRef; Ability:GameplayAbilityRef` | `Active:Bool` | `Predict:Auto; Queue:Bool=false` |
| **Cancel Ability** (`A`) | Ends gameplay ability | `Actor:ActorRef; Ability:GameplayAbilityRef` | `Cancelled:Bool` | `—` |

### 4.34 World, level and environment (12 nodes)

**Family icon:** `xg/node_world` · **Phase:** Beta · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Open Level** (`D`) | Travels to target map | `Level:LevelAssetRef` | `Opened:Exec; Failed:Exec` | `Travel:Absolute; PreserveGameInstance:Bool=true` |
| **Load Stream Level** (`D`) | Loads world partition chunk | `Level:LevelAssetRef` | `Loaded:Exec; Failed:Exec` | `Visible:Bool=true; Block:Bool=false` |
| **Unload Stream Level** (`D`) | Removes streamed area | `Level:LevelAssetRef` | `Unloaded:Exec; Failed:Exec` | `KeepActors:Bool=false` |
| **Get Actor Count** (`P`) | Counts loaded world actors | `World:WorldRef` | `Count:Int32` | `ClassFilter:ClassRef?` |
| **Set World Gravity** (`A`) | Changes gravity vector | `World:WorldRef; Gravity:Vector3` | `Applied:Bool` | `AuthorityRequired:Bool=true` |
| **Get World Gravity** (`P`) | Reads gravity vector | `World:WorldRef` | `Gravity:Vector3` | `—` |
| **Set Fog Density** (`A`) | Adjusts atmospheric fog | `Fog:FogComponentRef; Density:Float` | `Applied:Bool` | `Density:Float=0.02` |
| **Set Wind Direction** (`A`) | Changes wind vector | `Wind:WindSourceRef; Direction:Vector3` | `Applied:Bool` | `Normalize:Bool=true` |
| **Set Wind Strength** (`A`) | Changes wind magnitude | `Wind:WindSourceRef; Strength:Float` | `Applied:Bool` | `Unit:WorldUnitsPerSecond` |
| **Set Weather State** (`A`) | Starts weather preset transition | `Weather:WeatherSystemRef; Preset:WeatherPresetRef` | `Started:Bool` | `Blend:Seconds=5` |
| **Set Time Of Day** (`A`) | Changes solar clock | `Sky:TimeOfDaySystemRef; Hours:Float` | `Applied:Bool` | `Hours:Float=12; Animate:Bool=true` |
| **Get Time Of Day** (`P`) | Reads solar clock | `Sky:TimeOfDaySystemRef` | `Hours:Float` | `—` |

### 4.35 Water bodies and buoyancy (11 nodes)

**Family icon:** `xg/node_water` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Find Water Body** (`P`) | Gets water body at location | `World:WorldRef; Point:Vector3` | `Body:WaterBodyRef?` | `Type:Any/Ocean/Lake/River/Swamp` |
| **Sample Water Height** (`P`) | Samples water wave height | `Body:WaterBodyRef; Point:Vector3` | `Height:Float; Valid:Bool` | `Sampling:CPUApprox/PreciseAsync` |
| **Sample Water Normal** (`P`) | Samples water wave orientation | `Body:WaterBodyRef; Point:Vector3` | `Normal:Vector3; Valid:Bool` | `Sampling:CPUApprox` |
| **Sample Water Flow** (`P`) | Samples horizontal currents | `Body:WaterBodyRef; Point:Vector3` | `Velocity:Vector3` | `Depth:Float=0` |
| **Is Underwater** (`P`) | Checks submergence | `Point:Vector3; World:WorldRef` | `Submerged:Bool; Body:WaterBodyRef?` | `IncludeCrests:Bool=true` |
| **Set Water Level** (`A`) | Changes still-water elevation | `Body:WaterBodyRef; Level:Float` | `Applied:Bool` | `Transition:Seconds=0` |
| **Set Water Flow Speed** (`A`) | Changes water-body current | `Body:WaterBodyRef; Speed:Float` | `Applied:Bool` | `Speed:Float=1` |
| **Set Wave Intensity** (`A`) | Scales surface waves | `Body:WaterBodyRef; Intensity:Float` | `Applied:Bool` | `Intensity:Float=1` |
| **Add Water Disturbance** (`A`) | Injects wake/ripples | `Body:WaterBodyRef; Point:Vector3; Strength:Float` | `Submitted:Bool` | `Radius:Float=100; Lifetime:Seconds=2` |
| **Apply Buoyancy** (`A`) | Applies floating forces | `Body:PhysicsBodyRef; Water:WaterBodyRef` | `Applied:Bool; Force:Vector3` | `Samples:Array<Vector3>; Density:Float=1000; Damping:Float=1` |
| **Set Underwater Post Process** (`A`) | Changes underwater camera treatment | `Body:WaterBodyRef; Settings:PostProcessSettings` | `Applied:Bool` | `BlendRadius:Float=100` |

### 4.36 Landscape, mesh terrain and foliage (12 nodes)

**Family icon:** `xg/node_landscape` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Sample Terrain Height** (`P`) | Samples landscape at XY | `Terrain:LandscapeRef; XY:Vector2` | `Height:Float; Valid:Bool` | `Interpolate:Bool=true` |
| **Sample Terrain Normal** (`P`) | Reads slope normal | `Terrain:LandscapeRef; XY:Vector2` | `Normal:Vector3; Valid:Bool` | `—` |
| **Sample Terrain Layer** (`P`) | Reads painted layer weight | `Terrain:LandscapeRef; Point:Vector3; Layer:Name` | `Weight:Float; Found:Bool` | `—` |
| **Paint Terrain Layer** (`A`) | Writes terrain mask | `Terrain:LandscapeRef; Bounds:Bounds3; Layer:Name; Weight:Float` | `Queued:Bool` | `Falloff:CurveRef?; EditScope:Editor/RuntimeAuthorized` |
| **Sculpt Terrain** (`A`) | Changes terrain height | `Terrain:LandscapeRef; Center:Vector3; Radius:Float; Delta:Float` | `Queued:Bool` | `Strength:Float=1; Falloff:CurveRef?; EditScope:Editor/RuntimeAuthorized` |
| **Smooth Terrain** (`A`) | Smooths heightfield | `Terrain:LandscapeRef; Bounds:Bounds3` | `Queued:Bool` | `Strength:Float=0.5; Iterations:Int32=1` |
| **Erode Terrain** (`A`) | Runs erosion operator | `Terrain:LandscapeRef; Bounds:Bounds3` | `Queued:Bool` | `Mode:Hydraulic/Thermal; Iterations:Int32=10; Seed:Int64=0` |
| **Sample Mesh Terrain** (`P`) | Ray samples mesh surface | `Terrain:MeshTerrainRef; Point:Vector3` | `Hit:HitResult; Valid:Bool` | `Direction:Vector3=(0,0,-1)` |
| **Set Landscape Material** (`A`) | Changes terrain shader | `Terrain:LandscapeRef; Material:MaterialRef` | `Applied:Bool` | `Recompile:Bool=false` |
| **Spawn Foliage** (`A`) | Creates foliage instances | `Type:FoliageTypeRef; Transforms:Array<Transform>` | `Added:Int32` | `Collision:Skip/Validate; UpdateNav:Bool=false` |
| **Remove Foliage** (`A`) | Clears foliage in volume | `Type:FoliageTypeRef; Bounds:Bounds3` | `Removed:Int32` | `KeepHandPlaced:Bool=true` |
| **Update Asset Blend Mask** (`A`) | Blends mesh with underlying ground | `Actor:ActorRef; Terrain:LandscapeRef` | `Queued:Bool` | `Radius:Float=100; HeightBias:Float=0; Quality:Medium` |

### 4.37 Procedural generation, biomes and splines (11 nodes)

**Family icon:** `xg/node_procedural` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Generate Procedural Region** (`D`) | Runs region generator | `Graph:ProceduralGraphRef; Bounds:Bounds3; Seed:Int64` | `Handle:GenerationHandle; Started:Bool` | `Async:Bool=true; Deterministic:Bool=true; Chunk:Int32=128` |
| **Cancel Procedural Region** (`A`) | Cancels pending generation | `Handle:GenerationHandle` | `Cancelled:Bool` | `—` |
| **Get Generation Seed** (`P`) | Reads generation seed | `Context:GenerationContextRef` | `Seed:Int64` | `—` |
| **Set Biome Weight** (`A`) | Changes biome prevalence | `Context:GenerationContextRef; Biome:BiomeRef; Weight:Float` | `Applied:Bool` | `Normalize:Bool=true` |
| **Sample Biome** (`P`) | Returns biome at a point | `World:WorldRef; Point:Vector3` | `Biome:BiomeRef?; Weight:Float` | `Mode:Dominant/Weighted` |
| **Scatter Instances** (`A`) | Places meshes under rules | `Mesh:StaticMeshRef; Region:Bounds3; Density:Float` | `Transforms:Array<Transform>` | `Seed:Int64=0; Spacing:Float=100; AlignNormal:Bool=true` |
| **Poisson Disk Points** (`P`) | Generates separated random points | `Region:Bounds3; Spacing:Float; Seed:Int64` | `Points:Array<Vector3>` | `Attempts:Int32=30; MaxPoints:Int32=100000` |
| **Generate Spline** (`P`) | Creates smooth path | `ControlPoints:Array<Vector3>` | `Spline:SplineRef` | `Mode:CatmullRom; Subdivisions:Int32=8` |
| **Sample Spline** (`P`) | Reads spline location and tangent | `Spline:SplineRef; T:Float` | `Point:Vector3; Tangent:Vector3` | `Parameter:Normalized/Distance` |
| **Stamp Terrain** (`A`) | Applies height shape | `Terrain:LandscapeRef; Stamp:HeightStampRef; Transform:Transform` | `Queued:Bool` | `Blend:Add/Max/Replace; Strength:Float=1` |
| **Generate Dungeon Layout** (`A`) | Creates reproducible room graph | `Rules:DungeonRulesRef; Seed:Int64` | `Layout:DungeonLayoutRef?` | `MaxRooms:Int32=50; Grid:Float=500; Retries:Int32=10` |

### 4.38 Cinematics and sequence playback (9 nodes)

**Family icon:** `xg/node_cinematic` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Play Sequence** (`A`) | Starts authored scene sequence | `Sequence:SequenceRef` | `Player:SequencePlayerRef?` | `Start:Seconds=0; Rate:Float=1; Loop:Bool=false` |
| **Pause Sequence** (`A`) | Pauses cinematic timeline | `Player:SequencePlayerRef` | `Paused:Bool` | `—` |
| **Stop Sequence** (`A`) | Stops cinematic timeline | `Player:SequencePlayerRef` | `Stopped:Bool` | `Restore:Bool=true` |
| **Seek Sequence** (`A`) | Moves cinematic playhead | `Player:SequencePlayerRef; Time:Seconds` | `Applied:Bool` | `FireEvents:Bool=false` |
| **Set Sequence Rate** (`A`) | Changes playback speed | `Player:SequencePlayerRef; Rate:Float` | `Applied:Bool` | `Rate:Float=1` |
| **Bind Sequence Actor** (`A`) | Assigns actor to track | `Player:SequencePlayerRef; Track:Name; Actor:ActorRef` | `Bound:Bool` | `—` |
| **Trigger Camera Cut** (`A`) | Changes cinematic camera | `Player:Int32; Camera:CameraComponentRef` | `Applied:Bool` | `Blend:Seconds=0` |
| **Play Camera Rail** (`A`) | Slides camera on spline | `Camera:CameraComponentRef; Spline:SplineRef` | `Handle:CameraMotionHandle` | `Duration:Seconds=5; Ease:Cubic` |
| **Add Timeline Marker** (`A`) | Adds named timeline event | `Timeline:TimelineRef; Time:Seconds; Name:Name` | `Added:Bool` | `AllowDuplicate:Bool=false` |

### 4.39 Debug, logs and graph profiler (15 nodes)

**Family icon:** `xg/node_debug` · **Phase:** Core · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Print String** (`A`) | Prints debug output | `Text:String` | `Printed:Bool` | `Severity:Info/Warning/Error; Screen:Bool=true; Duration:Seconds=2; Category:Name=XGraph` |
| **Print Value** (`A`) | Pretty-prints typed value | `Value:Any` | `Printed:Bool` | `Label:String; Precision:Int32=3; Screen:Bool=false` |
| **Draw Debug Line** (`A`) | Displays world diagnostic line | `Start:Vector3; End:Vector3` | `Drawn:Bool` | `Color:LinearColor; Width:Float=1; Duration:Seconds=0` |
| **Draw Debug Sphere** (`A`) | Draws diagnostic sphere | `Center:Vector3; Radius:Float` | `Drawn:Bool` | `Color:LinearColor; Segments:Int32=16; Duration:Seconds=0` |
| **Draw Debug Box** (`A`) | Draws diagnostic box | `Center:Vector3; Extents:Vector3; Rotation:Quat` | `Drawn:Bool` | `Color:LinearColor; Duration:Seconds=0` |
| **Draw Debug Text** (`A`) | Draws anchored world text | `Position:Vector3; Text:String` | `Drawn:Bool` | `Color:LinearColor; Duration:Seconds=2` |
| **Log Warning** (`A`) | Emits warning with graph context | `Message:String; Context:ObjectRef?` | `Logged:Bool` | `Category:Name=XGraph; IncludeStack:Bool=false` |
| **Log Error** (`A`) | Emits error with graph context | `Message:String; Context:ObjectRef?` | `Logged:Bool` | `Category:Name=XGraph; IncludeStack:Bool=true` |
| **Assert** (`A`) | Stops invalid debug execution | `Condition:Bool; Message:String` | `Passed:Bool` | `Mode:DebugOnly/Always; Break:Bool=true` |
| **Ensure** (`A`) | Reports nonfatal failed invariant | `Condition:Bool; Message:String` | `Passed:Bool` | `OncePerFrame:Bool=true` |
| **Trace Event** (`A`) | Records instrumentation marker | `Name:Name; Payload:Struct?` | `TraceId:TraceId` | `Category:Name=XGraph; Sampling:Float=1` |
| **Begin Profile Scope** (`A`) | Starts timed scope | `Name:Name` | `Handle:ProfileScopeHandle` | `ColorHint:Color?` |
| **End Profile Scope** (`A`) | Ends timed scope | `Handle:ProfileScopeHandle` | `Closed:Bool` | `—` |
| **Get Frame Time** (`P`) | Reads measured frame cost | `—` | `Ms:Float` | `Mode:Last/Avg/P95; Frames:Int32=60` |
| **Get Actor Debug Name** (`P`) | Gets editor friendly actor label | `Actor:ActorRef` | `Name:String` | `EditorLabelPreferred:Bool=true` |

### 4.40 Editor utility automation (13 nodes)

**Family icon:** `xg/node_editor` · **Phase:** Advanced · **Graph:** Editor Utility Graph.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Editor Utility Entry** (`E`) | Defines editor command callback | `—` | `Triggered:Exec` | `Command:Name; Undoable:Bool=true; EditorOnly:Bool=true` |
| **Get Selected Actors** (`P`) | Queries editor selection | `—` | `Actors:Array<ActorRef>` | `EditorOnly:Bool=true` |
| **Set Selected Actors** (`A`) | Changes editor selection | `Actors:Array<ActorRef>` | `Applied:Bool` | `Additive:Bool=false; EditorOnly:Bool=true` |
| **Begin Undo Transaction** (`A`) | Opens editor undo group | `Label:String` | `Handle:TransactionHandle` | `EditorOnly:Bool=true` |
| **End Undo Transaction** (`A`) | Commits editor undo group | `Handle:TransactionHandle` | `Committed:Bool` | `EditorOnly:Bool=true` |
| **Create Asset** (`A`) | Creates new content asset | `Class:ClassRef<Asset>; Path:AssetPath` | `Asset:AssetRef?` | `Overwrite:Bool=false; EditorOnly:Bool=true` |
| **Rename Asset** (`A`) | Updates content asset path | `Asset:AssetRef; NewPath:AssetPath` | `Renamed:Bool` | `FixReferences:Bool=true; EditorOnly:Bool=true` |
| **Import Asset** (`A`) | Imports third-party source | `Source:FilePath; Destination:AssetPath` | `Asset:AssetRef?` | `Preset:ImportPresetRef?; EditorOnly:Bool=true` |
| **Save Dirty Assets** (`A`) | Saves pending edits | `Assets:Array<AssetRef>` | `Saved:Int32` | `PromptConflicts:Bool=true; EditorOnly:Bool=true` |
| **Rebuild Navigation** (`A`) | Updates editor nav mesh | `World:WorldRef` | `Queued:Bool` | `EditorOnly:Bool=true` |
| **Rebuild Landscape** (`A`) | Rebuilds landscape caches | `Terrain:LandscapeRef` | `Queued:Bool` | `Async:Bool=true; EditorOnly:Bool=true` |
| **Validate Asset** (`A`) | Runs asset validation rules | `Asset:AssetRef` | `Report:ValidationReport` | `Rules:ValidationRulesetRef?; EditorOnly:Bool=true` |
| **Run Automated Test** (`A`) | Invokes editor test | `Test:TestCaseRef` | `Passed:Bool; Report:TestReport` | `Timeout:Seconds=60; EditorOnly:Bool=true` |

### 4.41 C++, Lua and Python API bridges (7 nodes)

**Family icon:** `xg/node_script` · **Phase:** Advanced · **Graph:** Gameplay/Event.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Call Native Function** (`A`) | Calls registered C++ engine function | `Target:ObjectRef?; Args:Dynamic` | `Result:Dynamic; Success:Bool` | `Binding:NativeSymbolId; Thread:Declared` |
| **Call Lua Function** (`A`) | Calls registered Lua script | `Script:LuaScriptRef; Method:Name; Args:Dynamic` | `Result:Dynamic; Success:Bool` | `Sandbox:Bool=true; Errors:Result` |
| **Call Python Editor Tool** (`A`) | Executes authorized editor Python | `Tool:PythonToolRef; Args:Dynamic` | `Result:Dynamic; Success:Bool` | `EditorOnly:Bool=true; Timeout:Seconds=30` |
| **Get Script Component** (`P`) | Finds attached script instance | `Actor:ActorRef; Language:ScriptLanguage` | `Instance:ScriptInstanceRef?` | `Language:C++/Lua/Python` |
| **Send Script Message** (`A`) | Sends typed VM message | `Target:ScriptInstanceRef; Message:Name; Payload:Struct` | `Delivered:Bool` | `Schema:StructRef; Delivery:Sync` |
| **Register Callback** (`A`) | Binds script callback | `Function:FunctionRef; Event:Name` | `Handle:CallbackHandle` | `Lifetime:Owner` |
| **Unregister Callback** (`A`) | Removes bound callback | `Handle:CallbackHandle` | `Removed:Bool` | `—` |

### 4.42 Advanced state and concurrency (12 nodes)

**Family icon:** `xg/node_async` · **Phase:** Advanced · **Graph:** Gameplay / Async / State Subgraph.

| Node / kind | What it does | Input pins | Output pins | Inspector properties |
|---|---|---|---|---|
| **Logic State Machine** (`G`) | Runs nested gameplay FSM | `Event:Name; Context:Struct` | `State:Name; Transitioned:Bool` | `Graph:GraphId; Initial:Name` |
| **Enter State** (`E`) | State-enter event | `—` | `Triggered:Exec; From:Name` | `StateId:Name` |
| **Exit State** (`E`) | State-exit event | `—` | `Triggered:Exec; To:Name` | `StateId:Name` |
| **Transition Rule** (`G`) | Defines guarded state edge | `Condition:Bool` | `Allowed:Bool` | `From:Name; To:Name; Priority:Int32=0; Cooldown:Seconds=0` |
| **Read Atomic** (`P`) | Reads thread-safe numeric value | `Handle:AtomicHandle<T>` | `Value:T` | `MemoryOrder:Acquire` |
| **Write Atomic** (`A`) | Writes thread-safe value | `Handle:AtomicHandle<T>; Value:T` | `Previous:T` | `MemoryOrder:Release` |
| **Compare Exchange** (`A`) | Conditional atomic update | `Handle:AtomicHandle<T>; Expected:T; Desired:T` | `Previous:T; Changed:Bool` | `MemoryOrder:AcqRel` |
| **Dispatch Main Thread** (`F`) | Schedules on engine thread | `In:Exec` | `Scheduled:Exec` | `Phase:NextTick` |
| **Dispatch Worker Thread** (`F`) | Schedules worker-safe task | `In:Exec; Task:TaskRef` | `Scheduled:Exec; Handle:TaskHandle` | `Priority:Normal` |
| **Async Result Switch** (`F`) | Routes typed completion status | `In:Exec; Result:Result<T,Error>` | `Success:Exec; Failure:Exec; Value:T; Error:Error` | `CancelAsFailure:Bool=true` |
| **Make Result** (`P`) | Creates result object | `SuccessValue:T?; Error:Error?` | `Result:Result<T,Error>` | `IsSuccess:Bool=true` |
| **Unwrap Result** (`P`) | Unpacks success or failure | `Result:Result<T,Error>` | `Value:T?; Error:Error?; Success:Bool` | `—` |

## 5. Special semantics and implementation notes

### Node registration and reflection

Native engine reflection must produce members, parameters, constness, access, thread affinity and graph-context capability flags. Stable node/pin UUIDs survive function renames; wrappers resolve native binding IDs rather than raw display strings.

### Events, dispatchers and lifetime

An event entry subscribes to an owned engine dispatcher. Unregister on destruction, world exit or graph replacement. Event dispatch is reentrancy-safe and records execution context for debugger tracing.

### Loops, data flow and ordering

Exec flow is explicitly ordered. Loop nodes must enforce guard and per-frame budgets. `For Each With Break` break is scoped; mutations during iteration use a snapshot. Pure data-flow cycles must be rejected or explicitly implemented as a state node.

### Typing and conversions

Generic `T` types must infer from connected pins. Auto-conversion may only occur where proven lossless and unambiguous; numeric narrowing or angle/unit changes require explicit converter nodes. Null/soft refs and nullable output pins require validation.

### Random sampling

Every RNG node consumes an explicitly seeded random stream and returns its successor. `Make Random Stream` must persist version and algorithm for replay. Do not label a global mutable random call pure.

### Timers, tasks and sequencing

Timer nodes and async task nodes require cancellation, ownership, time-domain selection and main-thread marshaling for completed callbacks. Timeline tracks have stable track IDs and seek/reverse/loop state.

### CRXSH physics

Physics force and constraint nodes map to CRXSH services, not editor internals. Validate supported body type, simulation state and fixed-step scheduling. A queried collision result is a coherent physics snapshot.

### Animation pose compilation

Animation-runtime gameplay calls and pose-evaluation nodes are separate graph execution backends. `Pose` links require matching skeletons and blend semantics; state machines compile to nested graph assets and transition tables.

### Input action system

Input events bind to Input Action assets, trigger phases, and mapping contexts. No reliance on raw hard-coded keyboard keys; rebinding persists through supported user-profile serialization.

### Lumenite capability gating

GI/reflection controls in this proposal are future-facing integration points. Do not pretend a GI backend exists; hide or disable unsupported actions with an explanatory reason and compile diagnostic.

### Luma VFX GPU readback

Particle instance count/bounds values may be frame-delayed when simulated on GPU. Show whether a query returns a cached sample. Graph execution nodes are not the VFX emitter/particle simulation compiler.

### Network roles and validation

RPC nodes must declare reliability, ownership, authoritative execution and rate policy; validate every client-originating payload on server. Unsupported network classes/contexts fail compilation.

### Terrain, water and procedural tasks

Painting/erosion/runtime terrain editing should issue bounded async changes and refresh affected render, collision, landscape layers and navigation resources. Water sampling declares approximation mode.

### UI events and Canvas

UI callbacks run on the UI/main thread; property binding subscribes to change notifications rather than constantly polling. Widget ownership and safe destruction govern references.

### Editor-only scripting

Editor utility nodes and Python tooling must not be packaged into a runtime build. File modifications and imported content use editor permission APIs and undo transactions.

### Compatibility and migrations

Persist schema versions, node and pin GUIDs, and obsolete IDs. Provide node migration handlers for changed parameters, missing plug-ins or renamed symbols, retaining an unresolved placeholder instead of deleting the node.

## 6. Editor navigation, palette and validation

**Palette:** index localized title, stable type ID, category path, keywords, pin types, graph contexts, engine capability and plugin origin. Dragging a wire into empty graph space should rank compatible producers or consumers; invalid candidates explain why they cannot be placed.

**Node context menu:** add pin, remove pin, split/recombine struct, promote to variable, jump to function/source, find references, add breakpoint, toggle watch, add comment, collapse into function/macro, align/distribute, refresh metadata, show documentation, copy stable ID.

**Diagnostics:** missing binding/asset/type; bad pin connection; illegal graph type; latent node in pure context; unbounded loops; unreachable paths; network authority; unsafe thread access; serialization migration; data dependency cycle; performance warnings for costly world queries per Tick. Each message should include graph ID, node ID, pin ID, expected vs actual type and fix suggestion.

**Debugger:** live execution highlighting, watch values, per-node breakpoints, conditional breakpoints, step into/over/out, call stack, async pending state, simulated time, node runtime duration and network-side badges. Keep release-build overhead opt-in.

## 7. Reference registry schema

The bundled JSON contains compact `inputs`, `outputs` and `properties` signature strings that a code generator can normalize into typed pin definitions. The following example defines one fully structured node:

```json
{
  "nodeTypeId": "xg.flow_and_execution.branch",
  "schemaVersion": 1,
  "name": "Branch",
  "kind": "F",
  "iconId": "xg/branch",
  "contexts": ["GameplayEventGraph", "FunctionGraph", "MacroGraph"],
  "capabilities": ["Core.VisualScripting"],
  "isPure": false,
  "threadAffinity": "MainThread",
  "pins": [
    {"id":"in","name":"In","direction":"input","type":"Exec"},
    {"id":"condition","name":"Condition","direction":"input","type":"Bool","default":false},
    {"id":"true","name":"True","direction":"output","type":"Exec"},
    {"id":"false","name":"False","direction":"output","type":"Exec"}
  ],
  "nativeBinding": "XGraph.Core.Flow.Branch",
  "inspectorProperties": {},
  "deprecated": false
}
```

**Machine-registry status:** A catalog seed rather than a drop-in executable registry. Before implementation, the agent must map every conceptual type and native binding to the **existing Luma Engine codebase** and add capability and thread metadata. Do not generate stub functions that return success to make the graph appear operational.

## 8. Delivery roadmap and acceptance gates

| Stage | Priority work | Definition of done |
|---|---|---|
| 0 — Existing-system audit | Inspect actual XGraph, native API, asset formats, physics, editor, input and reflection | Approved binding map; non-existent APIs feature-gated |
| 1 — Core editor and compiler | Graph types, pin typing, assets, events, functions, variables, math, flow, collections, icon atlas | Create/save/reopen/compile functional gameplay graph |
| 2 — Game loop | Actor/component, input actions, movement, timers, collisions, debug | End-to-end character movement and collision example |
| 3 — Framework bridges | CRXSH, animation runtime, AI/nav, materials, VFX, audio, UI, save, assets | Backend-smoke tests for every enabled node |
| 4 — Advanced integration | Networking, Lumenite, terrain, procedural, water, cinematic, animation pose graph | Latency, thread, determinism, feature-gating and asset-migration tests |
| 5 — Plugin and authoring polish | Third-party node registration, icon export, keyboard support, diagnostics, documentation | No missing icons/IDs; compatible plugin registration and cleanup |

### Acceptance checklist

- [ ] Every listed node has unique stable type ID, matching icon ID, declared graph context and backend capability.
- [ ] Every pin has typed direction, unique stable ID, default value strategy and link compatibility rule.
- [ ] Graph serialize → reload → compile preserves links, parameters and node positions.
- [ ] All essential categories are searchable and context-filtered; dragging from pins offers valid compatible nodes.
- [ ] Compile errors locate the exact node/pin and propose a correction.
- [ ] All side-effecting operations have Exec pins and real success/failure reporting.
- [ ] Async flows never block the main thread; cancellation and destroyed-owner cases are tested.
- [ ] Animation pose types cannot cross into gameplay or VFX kernel graphs.
- [ ] Physics/render calls obey thread and phase constraints.
- [ ] Network role, replication and client input validation tests pass where supported.
- [ ] Icon SVG/PNG exports are transparent, 16px readable, accessible and theme-aware.
- [ ] Plugin nodes and schema migrations remain readable even when extensions are missing.

## 9. Public reference material

The structure was informed by publicly documented graph-authoring primitives, not by copied proprietary node artwork or code. Luma-native interfaces, descriptions, node IDs and properties in this file are proposed original design choices.

- [Unreal Engine — Graph Nodes](https://dev.epicgames.com/documentation/unreal-engine/nodes-in-unreal-engine)
- [Unreal Engine — Blueprint Foundations](https://dev.epicgames.com/documentation/unreal-engine/blueprint-foundations)
- [Unreal Engine — Graph Editor UI](https://dev.epicgames.com/documentation/en-us/unreal-engine/graph-editor-for-the-blueprints-visual-scripting-editor-in-unreal-engine)
- [Unreal Engine — Animation Blueprint Nodes](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-nodes-in-unreal-engine)
- [Unity — Visual Scripting Introduction](https://docs.unity3d.com/es/2021.1/Manual/com.unity.visualscripting.html)

---
**Maintenance rule:** For each added node, document name, purpose, type ID, icon ID, graph context, pins, properties, evaluation model, capability flag and at least one executable compile/runtime test.

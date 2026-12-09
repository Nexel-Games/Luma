# XGraph

XGraph is Luma's strongly typed visual scripting framework. A graph asset
(`.lxgraph`) stores nodes, pins, links, variables, functions and subgraphs.
The editor adapter hosts graph authoring, while the engine runtime loads and
compiles a graph assigned to an actor's XGraph component.

**Status: Partial.** XGraph has a broad registered node catalog, but catalog
registration is not equivalent to runtime implementation. Consult the current
node implementation-status and missing-engine-API reports before building a
gameplay system around a node family.

## Create and run a gameplay graph

1. Create an XGraph Blueprint asset (`.lxgraph`) from the Content Browser and
   open it in the XGraph editor.
2. Add an event entry such as **Begin Play** or **Tick** and connect execution
   pins to flow nodes. Use typed data pins for values and action outputs.
3. Use a small, verified subset first: lifecycle events, branch/sequence,
   variables, scalar math, supported actor operations, input actions and
   character movement. Check the implementation-status report for the exact
   node IDs and verification state; do not infer availability from search or
   an editor icon.
4. Save the `.lxgraph` asset.
5. Add an XGraph component to the scene entity and assign the graph's virtual
   `/Game/...` or `/Engine/...` asset path. Ensure the component is enabled
   and its Begin Play / Tick options match the graph's entry nodes.
6. Enter Play and check the graph diagnostics/output. The scene system resolves
   the asset, loads and compiles it, binds the owning entity as Self, then
   drives Begin Play, Tick, Fixed Tick and End Play lifecycle entry points.

When a graph reads an Input Action Asset, ensure an enabled Input component
loads that asset and that the graph's map/action names match. The input scene
system must evaluate before the graph tick.

## Graph model and execution

- Execution pins carry control flow; typed data pins carry values. Connections
  are validated against pin direction and type/conversion rules.
- Graph variables have stable IDs, declared types, defaults and visibility
  flags. Functions and subgraphs are stored with the graph.
- Pure data nodes are evaluated as dependencies of an executing node. Flow
  nodes advance execution through connected Exec pins.
- The graph serializer persists graph content in JSON-backed `.lxgraph`
  assets. Schema and node identity are part of saved content; preserve assets
  when upgrading the engine and inspect migration/diagnostic output.
- At play start, the scene system creates a runtime instance for each enabled
  graph component. Runtime state is actor-local; the graph asset is not the
  mutable per-actor state store.

## Availability and limitations

The checked-in registry and status reports show that many registered nodes
remain untested or have missing engine APIs. Nodes marked `api_pending`,
`editor_ready` or `runtime_bound` are not necessarily verified end-to-end.
Only nodes marked verified in the current implementation report have explicit
test evidence there, and even that does not prove they work in every graph
context or in a packaged game.

Networking, VFX and other framework-facing node families may require engine
subsystems that are not present or are not bound. The general-purpose feature
specification is a design inventory; it is not an availability guarantee.

## Debugging

- **Graph does not execute:** confirm the component is enabled, the graph path
  resolves, the asset loads and the graph compiles.
- **Begin Play/Tick never fires:** check the component's lifecycle toggles and
  that the graph contains the corresponding supported event node.
- **A node is visible but has no effect:** check its implementation-status
  row for runtime binding, test state and missing subsystem dependency.
- **Input value is empty:** verify Input component and asset/map/action names,
  then test keyboard/mouse input in Play. Gamepad play-mode coverage remains
  unverified.
- **A connection is rejected:** compare pin direction and data type and read
  the compiler/connection diagnostic rather than forcing an invalid link.

## References

- [XGraph architecture](../../docs/XGRAPH/XGraph_Architecture.md)
- [Node implementation status](../../docs/XGRAPH/XGraph_Node_Implementation_Status.md)
- [Missing engine APIs](../../docs/XGRAPH/XGraph_Missing_Engine_APIs.md)
- [Serialization and versioning](../../docs/XGRAPH/XGraph_Serialization.md)
- [Node development guide](../../docs/XGRAPH/XGraph_Node_Development_Guide.md)
- [Tests and reports](../../docs/XGRAPH/XGraph_Test_Report.md)


---
title: Material Graph Architecture
description: Luma's material expression graph model, links, validation and compilation traversal.
slug: /materials/graphs
category: Materials
sidebar_position: 6
audience:
  - Developers
  - Shader Programmers
  - Engine Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Graph Architecture

## Scope and evidence

This article describes the graph data structures, expression catalogue,
editor connection checks and compiler traversal visible in the inspected
checkout. It distinguishes the plain graph model from the Material Graph
Editor: a link that can be stored by `Graph` is not necessarily a compatible
or compilable expression connection.

**Status: Source confirmed.** The relevant implementation is in
`Engine/Material/Graph`, `Engine/Material/Compiler`, and
`Editor/MaterialEditors`. The test suite contains a 102-expression registry catalogue and
compile-coverage test. The existing `[compiler]` selection passed during this
documentation pass with 31 cases and 2,505 assertions.

## Graph data model

`Luma::MaterialGraph::Graph` owns:

* Nodes with a non-zero `NodeId`, expression type string, canvas position,
  property map and node comment.
* Directed links from an output pin to an input pin.
* Comment regions with position, size, text and colour.
* One output-node ID, a monotonically increasing next-node ID, and a separate
  comment-ID counter.

Constructing a graph creates the `MaterialOutput` node. It cannot be removed
through `RemoveNode`. The deserialization-specific `AddNodeWithId` and
`AddOutputNodeWithId` preserve IDs and update the next-ID counter. Removing an
ordinary node also removes every link connected to that node.

The expression schema is not embedded in each graph. `ExpressionRegistry`
maps the node's type string to an `ExpressionDesc` containing display name,
category, description, input and output pin descriptors, properties, stage
flags, visibility and dynamic-pin metadata. The graph editor uses these
descriptors for its palette and node UI; the compiler dispatches by the same
type string through a separate function table.

### Node identity and output ownership

`NodeId` is a 64-bit identifier. Ordinary runtime creation assigns the current
`m_nextId` and increments it; deserialization can provide an explicit ID and
advances the counter to at least `id + 1`. ID zero is rejected by
`AddNodeWithId`. The graph constructor creates exactly one output node and
`RemoveNode` refuses to remove it. The output node's ID can be re-identified
during deserialization, and input links to its former ID are retargeted to the
new ID.

The output type is ordinarily `MaterialOutput`, but graph construction and
deserialization have explicit support for a domain-specific output type.
Callers should ask the graph for `OutputNode()` rather than assuming a
particular numeric ID. Generated examples that hard-code node ID 1 are only
safe when they also control graph initialization and output-node identity.

Removing an ordinary node erases all links for which it is either source or
target. The operation does not leave dangling edges. It also does not perform
asset-reference cleanup for paths stored in other nodes; referenced
texture/function/collection assets are owned by their node properties and
library lifetime.

## Connections and validation layers

`Graph::Connect` checks that both nodes exist and are different. It disconnects
an existing link into the target input and records the new edge. It does not
look up the expression registry and does not check pin indices or types.

`MaterialGraphModel::CanConnect`, used by the editor, adds the user-facing
checks:

1. Both endpoints are ordinary nodes with known descriptors.
2. The source is an output and target an input represented by the supplied
   `PinKey`.
3. Pin indices exist.
4. The proposed edge would not create a dependency cycle.
5. Pin types satisfy the editor's `TypesCompatible` rule.

If the input is already linked, the UI offers a replacement response. A
replacement connection leaves one edge for that input. Comments never have
pins and cannot be endpoints.

The graph API also exposes `ConnectAdditional` and `RetargetLink`. The former
allows multiple edges to enter a target input and avoids adding an identical
duplicate edge; the latter changes the destination of one matching edge
without first disconnecting other edges at the new destination. Their header
documents ConnectAdditional as reserved for domains such as animation
state-machines; ordinary material expression inputs should use `Connect`,
which replaces the existing source. Do not use multi-input storage as a
material blend operation: the translator's `Source()` lookup returns one
source for a target pin.

`Connect` reports basic storage errors for unknown node IDs and self-links.
When called with a null error pointer, the operation still returns `false` on
those failures but provides no message. The editor layer wraps its stricter
checks in a `ConnectCheck` with a user-facing reason. These are separate
diagnostic contracts.

The editor compatibility rule accepts identical types, either side being
`Any`, and numeric values under the following policy:

* `Float1` can broadcast to `Float1` through `Float4`.
* A wider float vector can be truncated to a narrower vector.
* A narrower non-scalar vector cannot be expanded to a wider vector.
* `Bool`, `Texture2D`, and `TextureCube` require an exact type unless the
  opposite pin is `Any`.

This is editor validation, not a graph-model invariant. Scripts, hand-edited
assets, migrations, and other callers can construct links without this check.
The compiler subsequently attempts casts where expressions consume values and
emits a diagnostic for conversions it cannot perform.

## Cycle detection and edge direction

Links are stored in data-flow order as `(source node, output pin) ->
(target node, input pin)`. `FindCycle` builds traversal edges in dependency
direction—from a consumer to the nodes feeding its inputs—and uses a
depth-first white/grey/black marking scheme. An empty result means no cycle
was found; a non-empty result contains node IDs for one cycle.

The editor also checks whether the proposed connection would make the source
depend on the input node before it creates the link. Compiler `Finish` checks
the graph for cycles before translating output pins and returns a diagnostic
path containing expression names and node IDs.

## Input values and defaults

An unconnected input is evaluated from a node property named `in.<PinName>`
when present. Otherwise, `InputDefault` returns the pin descriptor's
`defaultValue`. This supports editable per-input defaults while keeping a
stable schema default. `PropertyOrDefault` similarly reads a node property or
the descriptor's property default.

`PropertyValue` stores exactly one of bool, signed 64-bit integer, double,
`Vec4`, or string. Its `As*` helpers are intentionally lenient: numeric values
convert between bool/integer/float, a scalar broadcasts to `Vec4`, and
incompatible types return a zero or empty string. These conversions are not a
substitute for validating serialized property types at an API boundary.

The lenient accessors have an important failure mode: a malformed property can
look like a legitimate default to a caller using only `As*`. For example, a
non-string property read using `AsString()` becomes empty, while a
non-numeric property read using `AsFloat()` becomes zero. Serialization,
Python validation and graph compilation therefore have distinct validation
responsibilities. A graph's successful parse does not certify that every
property is valid for its node descriptor.

### Properties and graph snapshots

The graph model owns data only: it does not implement node-property UI,
selection, undo, validation, compilation or GPU resources. Those are supplied
by consumers such as `MaterialGraphModel`, `GraphController`,
`MaterialGraphEditor`, `Translator` and `MaterialLibrary`.

The editor controller creates snapshots around graph mutations and pushes
before/after states onto an undo stack. Selection state is managed separately
from graph snapshots; undo restores the graph and prunes selection entries
whose nodes no longer exist. This means undoing deletion can restore nodes
without promising the exact prior multi-selection. A caller that mutates
`Graph` directly bypasses the controller's undo history and editor callbacks.

Comments are stored in a separate vector and use their own monotonically
increasing ID counter. They are visual annotations, not expression nodes,
cannot participate in links, and are omitted from expression compilation.
The editor can move nodes contained by a selected comment, but containment is
an interaction rule, not a parent/child relation persisted in graph edges.

## Dynamic pins

Some expressions declare pins dynamically. The `Custom` node derives inputs
from its comma-separated `inputs` property and extra outputs from
`Name:Float1..Float4` entries in `outputs`. Function call descriptors are
marked dynamic and describe pins derived from a function asset's Function
Input and Function Output nodes. `MaterialFunctionCall` loads the referenced
function from `MaterialLibrary` and compiles the selected output inline.
Function Input nodes bind to the corresponding caller input by signature
order; Function Output's input is compiled as the result. The compiler detects
recursive calls and limits nesting depth to 16. See
[Material Functions](../16_Functions/MaterialFunctions.md).

For dynamic nodes, the registry's fixed pin arrays do not describe the full
runtime interface. Index numbers depend on the node properties or asset
signature. Do not copy a dynamic pin index from an unrelated graph.

## Compile traversal

`Translator::Finish` starts at the graph output, finds cycles, evaluates the
Normal input first when it is both used and connected, and then checks each
output input against the current material settings. Unused linked pins are
ignored with a warning; unconnected output inputs use their descriptor
defaults. Custom UV outputs are only generated when connected.

Each used output pin selects a stage: World Position Offset and Custom UV
outputs are vertex-stage values; the remaining output pins are pixel-stage
values. An expression marked `pixelOnly` cannot be compiled in the vertex
stage. The translator memoizes work by function-call scope, node, output pin
and stage, then assembles vertex and pixel bodies, interpolators, parameters,
textures, helper functions and includes. Function scopes preserve call-site
input binding and diagnostics.

Only the nodes reachable from used output pins need to contribute shader
expressions. A graph may contain disconnected nodes that are still editable
and serializable but do not affect the generated material.

### Traversal and error accumulation

The translator first rejects a graph cycle by calling `FindCycle`. If a cycle
exists, it reports the expression display names and node IDs in a dependency
path and returns before ordinary output translation. For an acyclic graph,
each requested output compiles its dependencies recursively. The memoization
key includes function scope, node ID, output pin and stage: requesting the
same expression in a different stage or function call is not assumed to be
the same compiled chunk.

Compiler diagnostics are collected rather than thrown as user-facing
exceptions. A failure generally returns an invalid chunk, and dependent
expressions stop producing values; `Finish` eventually stores the errors and
warnings on the compiled-material result. A warning such as a vector
truncation may coexist with a successful translated material. A failed
translation prevents pass assembly, while downstream shaderc and GPU pipeline
failures occur after translation and have separate reporting paths.

The order in which used output pins are visited is significant for generated
statement order and first-use resource slots. Normal is compiled first so
PixelNormalWS readers see the material's normal input. Remaining pins follow
the descriptor order. This is a deterministic implementation detail for an
identical graph/settings state, not an API guarantee that shader text remains
byte-for-byte stable across engine versions.

### What a successful graph compile establishes

| Successful layer | Establishes | Does not establish |
| --- | --- | --- |
| Graph deserialization | A graph object was reconstructed from serialized data | Valid node IDs/types/pins, editor-compatible links, or valid assets |
| Editor connection | The editor accepted a proposed pin connection under its compatibility rules | That every property is valid or the connected subgraph is reachable |
| Translator `Finish` | Used outputs translated, and pass source assembly was reached | GLSL compiles, a Vulkan pipeline is supported, or resources are resident |
| shaderc compile | Generated stage source compiled to SPIR-V for the selected target | Pipeline formats/state are valid or GPU execution is correct |
| Pipeline creation | Vulkan accepted the graphics pipeline | The material is bound to the intended draw or looks correct |
| Draw execution | The renderer submitted the material through a pass | Appearance matches a reference or all passes use the same path |

Use the stage boundaries in this table when triaging reports. “The graph
compiles” is ambiguous unless the exact stage and result are recorded.

## Graph-model test evidence

`Tests/Material/GraphTests.cpp` exercises the storage layer separately from
the editor compatibility predicate and compiler. Its `[graph]` cases cover:

| Test case | Evidence provided | Boundary |
| --- | --- | --- |
| `A new graph has exactly one Material Output node` | Constructor creates one output node and exposes its ID | Does not test output schema validation |
| `Node ids increase and are never reused` | Runtime additions advance the ID and do not reuse a removed ID | Does not test deserialization ID collisions |
| `The Material Output node can't be removed` | `RemoveNode` protects the designated output node | Does not test malformed serialized output ownership |
| `Connect replaces an existing link into the same input` | `Connect` leaves one link to the target pin; `Disconnect` removes it | Does not validate pin index, direction or type |
| `ConnectAdditional preserves an existing input link` | The storage layer can retain multiple links to one input | Does not make material compiler inputs multi-source; `Source()` returns the first matching link |
| `Removing a node removes its links` | Removing a node erases incoming and outgoing links | Does not clean asset references in other node properties |
| `Connecting unknown nodes or a node to itself fails` | Basic invalid node references and self-links are rejected; a null error-output pointer is permitted | Does not test editor connection diagnostics |
| `FindCycle reports the nodes on a cycle` | A three-node directed cycle is detected; an acyclic chain is empty | Does not test every malformed link or traversal ordering |
| `Node properties and comments are stored` | Property values, node position and a comment record persist in the in-memory graph | Does not test serialization round trips |
| `PropertyValue converts between numeric kinds` | Numeric conversions and the nonnumeric-to-zero float fallback are observable | Does not validate node-specific property kinds |

These fixtures complement the `[materialeditors][graphmodel]` tests of UI link
checks and should not be read as evidence that raw graph links are
registry-valid. The `[graph]` selection passed in this documentation increment:
937 assertions across 16 test cases.

## Authoring guidance

* Choose the material domain, blend mode and shading model before wiring
  setting-dependent Material Output pins.
* Use the editor's pin-type display and connection feedback, but still compile
  generated or migrated graphs; storage-level link creation alone does not
  validate the connection.
* For a vector output that needs a larger width, explicitly use `Append`
  or a `Make FloatN` node rather than expecting implicit zero-extension.
* Keep texture objects on texture-object inputs. A sampled colour and a
  texture object are different value types.
* Avoid cycles. A cycle causes graph compilation to fail rather than producing
  a fixed-point evaluation.

## Related documents

* [Pin type and connection reference](../07_Pins/MaterialPinReference.md)
* [Node registry and coverage](../08_Nodes/MaterialNodeReference.md)
* [Material Output](../09_MaterialOutput/MaterialOutputReference.md)
* [Shader compilation](../20_Compilation/MaterialShaderCompilation.md)
* [Asset format](../Appendices/MaterialAssetFormat.md)

## Source references

* `Engine/Material/Graph/include/Luma/MaterialGraph/Graph.h`
* `Engine/Material/Graph/src/Graph.cpp`
* `Engine/Material/Graph/include/Luma/MaterialGraph/ExpressionRegistry.h`
* `Engine/Material/Graph/src/ExpressionRegistry.cpp`
* `Editor/MaterialEditors/src/MaterialGraphModel.cpp`
* `Editor/GraphEditor/src/GraphController.cpp`
* `Editor/GraphEditor/src/Selection.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Tests/Material/ExpressionRegistryTests.cpp`
* `Tests/Material/CompileCoverageTests.cpp`
* `Tests/Material/GraphTests.cpp`

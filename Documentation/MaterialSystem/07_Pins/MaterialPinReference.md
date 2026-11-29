---
title: Material Pin Reference
description: Material graph value types, connection compatibility and conversion behavior.
slug: /materials/pins
category: Materials
sidebar_position: 7
audience:
  - Developers
  - Shader Programmers
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Pin Reference

## Pin model

Each registered expression describes an ordered array of input pins and an
ordered array of output pins. A graph link stores a numeric pin index on each
end; the index is the position in the corresponding descriptor array. Pin
names and types come from the registry, not from link data.

`Any` is a descriptor-level flexible type. It is not a GPU data type. At
compile time, the actual chunk type is determined by the connected expression
or by the unconnected input's default value.

## Supported value types

| Value type | Meaning | Typical examples | Notes |
| --- | --- | --- | --- |
| `Float1` | One floating-point component | Scalar Parameter, Pixel Depth | Can broadcast to wider float inputs in editor connections. |
| `Float2` | Two floating-point components | Texture coordinates, screen UV | Does not implicitly widen to Float3 or Float4. |
| `Float3` | Three floating-point components | Colour, position, normal | Can be truncated to Float2 or broadcast only if scalar source. |
| `Float4` | Four floating-point components | RGBA colour, vector parameter | Can be truncated to narrower float pins. |
| `Bool` | Compile-time boolean value | Static Bool, Static Switch | Not a numeric float pin. |
| `Texture2D` | 2D texture object / handle | Texture Object | Must be sampled before use as a colour or scalar. |
| `TextureCube` | Cube texture object / handle | Cube Texture Object | Separate type from 2D; cube resource support is limited in the current Vulkan cache. |
| `Any` | Flexible descriptor type | Generic math, reroute, dynamic nodes | Actual width/type is inferred during compilation. |

These are the eight `ValueType` enumerators. They describe expression values;
they are distinct from node property kinds such as `Asset`, `Enum`, or
`Vec4`.

The value's runtime representation is contextual. Float values compile into
GLSL scalars or vectors and may be emitted as constants, preshader uniforms,
vertex expressions or pixel expressions. `Bool` is used by compile-time
branching and does not behave like Float1 in the general cast path.
Texture2D/TextureCube are resource handles used by sampling expressions; they
cannot be converted into a color with `Translator::Cast`. `Any` is metadata
for a descriptor and resolves from the linked source or its default.

## Editor compatibility matrix

The editor's `TypesCompatible(from, to)` accepts:

| Source pin | Target pin | Editor result |
| --- | --- | --- |
| Same value type | Same value type | Allowed |
| Either pin is `Any` | Any type | Allowed |
| `Float1` | Any `Float1`–`Float4` | Allowed; scalar broadcasts |
| Wider float vector | Narrower float vector | Allowed; compiler truncates |
| Narrower non-scalar float vector | Wider float vector | Rejected; use Append/Make FloatN |
| `Bool` | Different concrete type | Rejected |
| `Texture2D` | `TextureCube` or vice versa | Rejected |
| Texture object | Numeric pin | Rejected |

If the target input already has a source, the editor reports that creating the
new link replaces the existing source. The UI also rejects missing nodes,
unknown descriptors, nonexistent indices, same-node links, and links that
introduce a cycle.

The graph storage API itself only checks node existence and same-node links.
It can store invalid indices and incompatible types. The compiler checks
indices when it traverses a pin and validates required inputs, texture object
types, numeric casts and stage constraints.

The editor compatibility matrix is intentionally directional. A Float3
source can connect to a Float2 target because the compiler can discard the
last lane; the inverse is rejected because there is no implicit zero-fill
rule. A Float1 source can connect to any float width because scalar broadcast
is defined. `Any` permits the UI connection but leaves the expression
compiler responsible for deciding whether the concrete value is valid.

The following is the complete editor predicate for the eight declared
`ValueType` values. Rows are source/output types and columns are target/input
types:

| From \ To | Float1 | Float2 | Float3 | Float4 | Bool | Texture2D | TextureCube | Any |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Float1 | Same | Broadcast | Broadcast | Broadcast | No | No | No | Any |
| Float2 | Truncate | Same | No | No | No | No | No | Any |
| Float3 | Truncate | Truncate | Same | No | No | No | No | Any |
| Float4 | Truncate | Truncate | Truncate | Same | No | No | No | Any |
| Bool | No | No | No | No | Same | No | No | Any |
| Texture2D | No | No | No | No | No | Same | No | Any |
| TextureCube | No | No | No | No | No | No | Same | Any |
| Any | Any | Any | Any | Any | Any | Any | Any | Any |

`Same` means the concrete types match. `Broadcast` repeats a scalar across
the target width; `Truncate` permits a wider float vector to lose trailing
components. `Any` records that one endpoint is the flexible descriptor type;
it does not assert that the receiving node's compiler handler accepts every
resolved value. `No` is rejected by this editor predicate. The matrix follows
`MaterialGraphModel::TypesCompatible`; it is source-complete but the existing
test cases assert representative cells rather than all 64 pairs.

| Source -> target | Editor | Compiler result when consumed as target type |
| --- | --- | --- |
| Float1 -> Float3 | Allowed | Replicate x into all three lanes |
| Float2 -> Float3 | Rejected | Explicitly append a scalar or use a Float3 source |
| Float4 -> Float2 | Allowed | Keep xy and report truncation warning |
| Float2 -> Float1 | Allowed | Keep x and report truncation warning |
| TextureCube -> Any | Allowed | A consumer that requires Texture2D can still reject it |
| Bool -> Float1 | Rejected | Numeric `Cast` reports a conversion error if this graph bypasses editor validation |

These are generic editor/cast outcomes. Some node handlers impose stricter
conversion behavior, such as Cross forcing Float3 or If forcing its
comparison operands to Float1. The target node's compiler handler remains
authoritative.

## Numeric casts performed by the translator

`Translator::Cast` returns the original chunk when the type matches. For
numeric floats:

* Scalar-to-vector conversion replicates the scalar across the target lanes.
* Wider-to-narrower conversion selects the leading lanes and emits a
  `Truncated a FloatN to a FloatM` warning.
* Narrower non-scalar-to-wider conversion fails with a message that directs
  authors to use Append.

The same conversion function handles constants and uniform parameters; the
implementation preserves uniform/preshader representation when possible.
Vector width is between one and four components. A type with width zero, such
as a texture object, cannot use numeric conversion.

## Existing compatibility test evidence

The editor and compiler test different boundaries. The editor tests the
directional connection predicate; compiler tests validate conversions after a
graph reaches translation.

| Test | Verified case |
| --- | --- |
| `Material link rules follow the compiler's conversions` (`[materialeditors][graphmodel]`) | Float1 -> Float3 and Float4 -> Float3 are accepted; Float2 -> Float3, Texture2D -> Float3, Texture2D -> TextureCube, and Bool -> Float1 are rejected; Any is accepted on either side |
| `Material graph model exposes registry nodes and checks links` (`[materialeditors][graphmodel]`) | TextureCoordinate Float2 -> MaterialOutput BaseColor Float3 is refused; a Constant3Vector can replace the existing source |
| `A Float1 broadcasts to the other operand's width` (`[compiler]`) | `(1,2,3) + 1` produces Float3 `(2,3,4)` |
| `Mismatched widths are an error at the node` (`[compiler]`) | Float2 + Float3 is rejected during translation |

These fixtures confirm representative directional and cast outcomes, not
every pair in the type cross-product or every node-specific coercion rule.
`ExpressionCompileTests.cpp` additionally exercises output type/frequency and
selected fold results; those checks are summarized in the
[Node Reference](../08_Nodes/MaterialNodeReference.md).

## Required and optional inputs

`PinDesc::optional` defaults to `true`. If an optional input is unconnected,
the compiler uses a stored `in.<PinName>` node property or the descriptor's
default value. A pin marked required fails compilation when it is not linked.
Examples in the registry include the `Height` input of Bump Offset and
texture-object inputs for nodes that cannot sensibly choose a texture
implicitly.

For a fixed descriptor pin declared `Any`, the translator infers an
unconnected default's type from its serialized `PropertyValue`: a Vec4
default becomes Float4, while a scalar default becomes Float1. A Boolean or
asset default is not turned into a Boolean/resource value by this inference;
required object inputs should be connected and are marked non-optional in
the descriptor.

Dynamic node inputs are a special case: inputs past the fixed descriptor
length default to scalar zero when unconnected. This applies to dynamic
Custom/function interfaces after their runtime pins are not represented in
the static descriptor. Such indices should be resolved from node properties
or the referenced function signature; accidentally requesting the wrong
dynamic index may compile a zero rather than fail with `Unknown input pin`.
Do not treat this fallback as evidence that the dynamic input is optional.

## Output pins and stage restrictions

Output pins use the same zero-based ordering as the descriptor array.
`Material Output` has 25 inputs, while many expressions expose multiple named
outputs (for example Texture Sample outputs RGB, R, G, B, A, RGBA).

The registry marks pixel-only expressions. A pixel-only node is rejected when
the compiler reaches it from a vertex-stage output such as World Position
Offset or a Custom UV. `VertexInterpolator` is the explicit bridge for a
varying value evaluated in the vertex stage and consumed in the pixel stage.

The currently tested pixel-only list is `DDX`, `DDY`, `ScreenPosition`,
`PixelDepth`, `SceneDepth`, `SceneTexture`, `SceneColor`, and
`PixelNormalWS`. This list is test-backed in `ExpressionRegistryTests.cpp`;
node-by-node downstream stage behavior still depends on the output to which
the node is connected.

| Expression placement | Stage request | Expected behavior |
| --- | --- | --- |
| SceneDepth -> Opacity in Surface/Translucent | Pixel | Permitted by the SceneDepth blend/domain rule |
| SceneDepth -> WorldPositionOffset | Vertex | Rejected because SceneDepth is pixel-only |
| VertexNormalWS -> CustomUV0 | Vertex | Permitted by stage metadata, subject to pin conversion |
| TextureSample -> WorldPositionOffset | Vertex | The texture sample is requested in vertex stage; MIP handling changes to avoid implicit derivatives |
| PixelNormalWS -> BaseColor | Pixel | Reads the material normal after the Normal output is set |
| VertexInterpolator(Texture2D) -> BaseColor | Vertex-to-pixel bridge | Rejected because the interpolator only carries numeric float values |

The final row is why stage compatibility is not just a property of the
originating node. A value may be valid in a pixel expression but not eligible
to cross the vertex-to-pixel boundary.

## Connection diagnostics and troubleshooting

| Symptom | Likely cause | Resolution |
| --- | --- | --- |
| Graph editor refuses the link | Concrete pin types are incompatible or the link would create a cycle | Inspect both pin types; insert a cast-free supported operation such as Append or a component mask, or rework the dependency. |
| `Can't convert a FloatN to a FloatM (use Append)` | A non-scalar vector is being widened | Build the required vector explicitly with Append or Make FloatN. |
| `Truncated a FloatN to a FloatM` warning | A wider vector is connected to a narrower input | Confirm that dropping trailing channels is intended. |
| `... can't be used in the vertex shader ...` | Pixel-only expression feeds World Position Offset or Custom UV | Move it to a pixel-stage output or replace it with vertex-compatible data. |
| `Input '...' needs a link` | Required input is not connected | Connect a compatible source; changing its default cannot make a required link optional. |
| `Unknown input pin` | Stored or generated graph uses a stale/invalid input index | Rebuild the link using the current registry descriptor. |
| `Tex needs a texture object` | Texture Sample's Tex input has a non-texture value | Connect a Texture Object or texture parameter node. |

Exact messages above are taken from compiler implementation strings. Editor
connection rejection messages are also source-confirmed: `Comments have no
pins`, `Unknown node`, `Both are on the same node`, `No such pin`, and
`Connection would create a cycle`.

Additional directional editor messages include `Directions are not
compatible` when both selected pin ends have the same direction and
`<SourceType> can't connect to <TargetType>` for incompatible concrete types.
If the input is occupied, the response is `Replace existing link`; this is
an allowed replacement action rather than a type error.

## Limitations

This reference documents the type enum, editor compatibility rule and
translator's numeric conversion policy. The complete pin indices of every
registered node and all dynamic function/custom pin schemas remain part of
the unfinished node encyclopedia. Those gaps are tracked in the
[coverage matrix](../Appendices/MaterialDocumentationCoverage.md).

## Source references

* `Engine/Material/Graph/include/Luma/MaterialGraph/Graph.h`
* `Engine/Material/Graph/include/Luma/MaterialGraph/ExpressionRegistry.h`
* `Editor/MaterialEditors/src/MaterialGraphModel.cpp`
* `Editor/GraphEditor/src/GraphController.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Tests/Material/ExpressionRegistryTests.cpp`
* `Tests/Material/CompilerCoreTests.cpp`
* `Tests/Editor/MaterialGraphModelTests.cpp`

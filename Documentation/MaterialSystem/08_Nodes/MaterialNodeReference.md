---
title: Material Node Reference
description: Registered Luma material expressions, schema locations and verified compiler coverage.
slug: /materials/nodes
category: Materials
sidebar_position: 8
audience:
  - Developers
  - Technical Artists
  - Shader Programmers
status: in-progress
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Node Reference

## Coverage status

The expression registry test contains an explicit catalogue of **102 unique
node identifiers**. Source comparison against the compiler's dispatch tables
finds handlers for 101 identifiers; `MaterialOutput` is handled specially by
`Translator::Finish` instead of the ordinary expression table. The repository
also contains `CompileCoverageTests.cpp`. It attempts ordinary registered
expressions in Surface/Opaque, Surface/Masked, Surface/Translucent and
PostProcess contexts, then sends generated vertex/fragment sources for
translation-accepted passes to shaderc. Its assertions require each ordinary
expression to compile somewhere, not to compile in every attempted domain or
setting combination.

The `[compiler]` selection was run during this documentation pass; 31 test
cases and 2,505 assertions passed. This is coverage from the existing suite,
not independent proof of every rendered result. The focused
`[compiler][coverage]` run also passed (1,775 assertions in one case),
confirming the current fixture can produce shaderc-valid sources for its
tested expression/domain/pass combinations.
Registration plus a compiler handler does not prove every property edge case,
material compatibility rule, rendered result, or asset configuration works.
This page establishes a checked inventory and documents representative
high-risk nodes. It is not yet the assignment's requested per-node
encyclopedia: most entries below still need individual pin/property/example,
diagnostic and performance write-ups.

## How to read the inventory

* **Registered** means `ExpressionRegistry` creates an `ExpressionDesc`.
* **Compiler path** means a handler is present in the expression compiler
  dispatch table, or the graph output is handled directly by the translator.
* **Pixel-only** means the descriptor marks the expression as unavailable in
  the vertex stage. Other expressions can still fail in a stage because of
  their actual dependencies or types.
* **Dynamic** means the node's complete pin list depends on properties or a
  referenced function asset.

The registered expressions are grouped below by the registration functions
and by the categories tested in `ExpressionRegistryTests.cpp`.

## Constants — 5 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `Constant` | Constant | Single float. |
| `Constant2Vector` | Constant2Vector | Two-component float value. |
| `Constant3Vector` | Constant3Vector | Three-component float value, often a colour. |
| `Constant4Vector` | Constant4Vector | Four-component float value. |
| `StaticBool` | Static Bool | Compile-time boolean for static-switch inputs. |

## Parameters — 8 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `ScalarParameter` | Scalar Parameter | Float parameter with instance metadata and slider range. |
| `VectorParameter` | Vector Parameter | Colour/Float4 parameter with component outputs. |
| `TextureSampleParameter2D` | Texture Sample Parameter 2D | Replaceable 2D texture with sample outputs. |
| `TextureSampleParameterCube` | Texture Sample Parameter Cube | Replaceable cube texture with sample outputs. |
| `TextureObjectParameter` | Texture Object Parameter | Replaceable texture object passed to other expressions. |
| `StaticSwitchParameter` | Static Switch Parameter | Compile-time branch selected by a parameter override. |
| `StaticBoolParameter` | Static Bool Parameter | Compile-time boolean for switch inputs. |
| `CollectionParameter` | Collection Parameter | Named parameter-collection value. |

## Math — 45 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `Add` | Add | Component-wise addition; scalar broadcasting is supported. |
| `Subtract` | Subtract | Component-wise subtraction. |
| `Multiply` | Multiply | Component-wise multiplication. |
| `Divide` | Divide | Component-wise division. |
| `Power` | Power | Base raised to exponent. |
| `Abs` | Abs | Absolute value. |
| `Min` | Min | Component-wise minimum. |
| `Max` | Max | Component-wise maximum. |
| `Clamp` | Clamp | Clamp value between minimum and maximum. |
| `Saturate` | Saturate | Clamp to `[0, 1]`. |
| `OneMinus` | 1-x | Subtract input from one. |
| `Lerp` | Lerp | Linear interpolation between A and B. |
| `Dot` | Dot | Dot product. |
| `Cross` | Cross | Cross product of Float3 values. |
| `Normalize` | Normalize | Scale a vector to unit length. |
| `Length` | Length | Vector length. |
| `Distance` | Distance | Distance between two values. |
| `SquareRoot` | Square Root | Square root. |
| `Exp` | Exp | Exponential, base e. |
| `Log2` | Log2 | Base-2 logarithm. |
| `Sine` | Sine | Sine with configurable period. |
| `Cosine` | Cosine | Cosine with configurable period. |
| `Tangent` | Tangent | Tangent in radians. |
| `Arcsine` | Arcsine | Inverse sine in radians. |
| `Arccosine` | Arccosine | Inverse cosine in radians. |
| `Arctangent2` | Arctangent2 | `atan2(Y, X)` in radians. |
| `Floor` | Floor | Round down. |
| `Ceil` | Ceil | Round up. |
| `Round` | Round | Round to nearest integer. |
| `Frac` | Frac | Fractional part `x - floor(x)`. |
| `Fmod` | Fmod | Floating-point remainder. |
| `Sign` | Sign | Return -1, 0, or 1. |
| `Step` | Step | Return 1 when X is at least Y, else 0. |
| `SmoothStep` | SmoothStep | Hermite interpolation between bounds. |
| `If` | If | Select among greater/equal/less branches. |
| `AppendVector` | Append | Concatenate components into a wider vector. |
| `ComponentMask` | Component Mask | Select RGBA components. |
| `BreakOutFloat2Components` | Break Out Float2 | Split Float2 into scalar components. |
| `BreakOutFloat3Components` | Break Out Float3 | Split Float3 into scalar components. |
| `BreakOutFloat4Components` | Break Out Float4 | Split Float4 into scalar components. |
| `MakeFloat2` | Make Float2 | Build Float2 from scalar inputs. |
| `MakeFloat3` | Make Float3 | Build Float3 from scalar inputs. |
| `MakeFloat4` | Make Float4 | Build Float4 from scalar inputs. |
| `Desaturation` | Desaturation | Blend a colour toward weighted luminance. |
| `RemapValueRange` | Remap Value Range | Map one range to another. |

## Texture — 3 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `TextureSample` | Texture Sample | Sample an assigned or connected 2D/cube texture. |
| `TextureObject` | Texture Object | Pass a texture reference to another expression. |
| `TextureProperty` | Texture Property | Return size or texel size for a 2D texture. |

## Coordinates — 21 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `TextureCoordinate` | Texture Coordinate | Shader-context UV slot with tiling and un-mirroring properties; surface meshes currently provide UV0 only. |
| `Panner` | Panner | Scroll coordinates over time. |
| `Rotator` | Rotator | Rotate coordinates around a configurable centre. |
| `WorldPosition` | Absolute World Position | World-space pixel/vertex position. |
| `ObjectPosition` | Object Position | World-space object origin. |
| `ObjectRadius` | Object Radius | Object bounding-sphere radius. |
| `ObjectBounds` | Object Bounds | Object bounding-box size. |
| `ActorPosition` | Actor Position | Currently compiled from the same object-position field. |
| `CameraPositionWS` | Camera Position | World-space camera position. |
| `CameraVectorWS` | Camera Vector | Normalized surface-to-camera direction. |
| `VertexNormalWS` | Vertex Normal | World-space vertex normal. |
| `PixelNormalWS` | Pixel Normal | World-space normal after material Normal input. |
| `VertexTangentWS` | Vertex Tangent | World-space vertex tangent. |
| `ReflectionVectorWS` | Reflection Vector | Camera vector reflected about the world normal. |
| `ScreenPosition` | Screen Position | Viewport UV or pixel position. |
| `ViewSize` | View Size | Viewport dimensions in pixels. |
| `PixelDepth` | Pixel Depth | Linear view depth. |
| `SceneDepth` | Scene Depth | Linear depth behind the current pixel. |
| `Time` | Time | Scene time in seconds, optionally wrapped by a period. |
| `DeltaTime` | Delta Time | Seconds since the prior frame. |
| `VertexColor` | Vertex Color | Per-vertex mesh colour and channels. |

## Utility — 14 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `Fresnel` | Fresnel | Schlick Fresnel using base reflect fraction and exponent. |
| `BumpOffset` | Bump Offset | Cheap height-based UV offset. |
| `ParallaxOcclusionMapping` | Parallax Occlusion Mapping | Height-map ray march with UV and depth-offset outputs. |
| `NormalFromHeight` | Normal From Heightmap | Tangent-space normal derived from height texture. |
| `BlendAngleCorrectedNormals` | Blend Angle Corrected Normals | Reoriented normal-map blend. |
| `Transform` | Transform Vector | Transform a direction between spaces. |
| `TransformPosition` | Transform Position | Transform a position between spaces. |
| `DDX` | DDX | Screen-space X derivative; pixel-only. |
| `DDY` | DDY | Screen-space Y derivative; pixel-only. |
| `Custom` | Custom | User-supplied GLSL function body and optional outputs. |
| `VertexInterpolator` | Vertex Interpolator | Evaluate a value at vertices and interpolate to pixels. |
| `NamedRerouteDeclaration` | Named Reroute Declaration | Name an input for matching usages. |
| `NamedRerouteUsage` | Named Reroute Usage | Read a named declaration. |
| `Reroute` | Reroute | Pass a value through for graph layout. |

## Functions — 3 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `MaterialFunctionCall` | Material Function Call | Inlines the selected function output; pins are asset-defined. |
| `FunctionInput` | Function Input | Binds a caller value or the enabled preview default. |
| `FunctionOutput` | Function Output | Marks the function result; its input is compiled by the call handler. |

## Post Process — 2 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `SceneTexture` | Scene Texture | Read one of the declared scene buffers. |
| `SceneColor` | Scene Color | Read opaque scene colour behind translucent surfaces. |

## Output — 1 registered

| Identifier | Display name | Registry summary |
| --- | --- | --- |
| `MaterialOutput` | Material Output | Fixed output schema whose used inputs depend on material settings. |

## Representative detailed entries

### Texture Sample

**Identifier:** `TextureSample`  
**Inputs:** `UVs` (0, Any, default scalar zero which falls back to mesh UV0),
`Tex` (1, Any, optional texture-object override), `MipValue` (2, Float1),
`DDX` (3, Float2) and `DDY` (4, Float2).  
**Outputs:** `RGB` (0, Float3), `R` (1, Float1), `G` (2, Float1), `B` (3,
Float1), `A` (4, Float1), `RGBA` (5, Float4).  
**Properties:** texture asset; sampler type (`Color`, `Linear`, `Normal`,
`Masks`, `LinearGrayscale`); address (`Wrap`, `Clamp`, `Mirror`); filter
(`Linear`, `Nearest`, `Anisotropic`); MIP mode (`Default`, `Bias`, `Level`,
`Derivatives`). The parameter-sample variant adds parameter metadata and is
instance-replaceable.

The node uses its assigned texture unless pin 1 is linked. A linked `Tex`
must evaluate to `Texture2D` or `TextureCube`; otherwise compilation reports
`Tex needs a texture object`. An unassigned node reports `Texture Sample has
no texture`. MIP inputs are interpreted according to the selected MIP mode.
The common GLSL helper uses implicit LOD/bias only in fragment stages; explicit
level and gradient helpers are separate. Cubemap GPU upload and binding have a
known limitation in the current Vulkan texture-cache path; see
[Rendering Integration](../21_Rendering/MaterialRenderingIntegration.md).

### Scene Depth

**Identifier:** `SceneDepth`  
**Input:** `UVs` (0, Float2), defaulting to current screen UV.  
**Output:** Float1 linear view depth.  
**Stage:** Pixel-only.  
**Compatibility:** PostProcess domain, or Surface with Translucent, Additive,
or Modulate blend. Other surface blend modes fail with the diagnostic
`Scene Depth can only be used in translucent or post-process materials`.

The expression calls `MSceneDepth` with the selected UV. The shader helper
samples the scene depth image and converts device depth to linear depth. It
does not sample the depth of the material's own fragment as an opaque
self-intersection query.

### Parallax Occlusion Mapping

**Identifier:** `ParallaxOcclusionMapping`  
**Required input:** `HeightmapTexture` (0, Texture2D). Other inputs are
`HeightRatio` (1, Float1, default 0.05), `MinSteps` (2, Float1, default 8),
`MaxSteps` (3, Float1, default 32), and `UVs` (4, Float2, default mesh UV0).  
**Outputs:** `ParallaxUVs` (0, Float2) and `PixelDepthOffset` (1, Float1).
The `channel` enum selects R, G, B or A.  
**Stage:** Pixel-only.

The compiler memoizes the shared ray-march result and selects its XY result
for UVs or Z for depth offset. Feed the resulting coordinates consistently
into all texture lookups that should share the displacement. This node costs
more than a single texture sample because it iterates a height-map search; no
GPU instruction or frame-time estimate is asserted here. Exact clamping and
step-loop behavior is defined by the referenced engine GLSL helper and still
needs a dedicated per-node verification entry.

### Custom

**Identifier:** `Custom`  
**Properties:** `code` (GLSL body), `outputType` (Float1 through Float4),
`inputs` (comma-separated names), `outputs` (comma-separated
`Name:Float1..Float4` entries) and `includes` (comma-separated shader include
paths).  
**Pins:** fixed descriptor exposes output 0; inputs and additional outputs are
dynamic. Input indices follow the order of the `inputs` list; extra output
indices begin at 1 in the order of `outputs`.

The compiler generates a helper function and invokes it with the linked
inputs. Additional outputs are passed as `inout` parameters. Each declared
input must compile to a numeric float type; texture and bool chunks are
rejected. The GLSL body is inserted into the generated shader, so syntax,
include availability, stage restrictions and undefined behavior are the
author's responsibility. The API does not sandbox GLSL.

### Material Function Call

The `function` property references a `MaterialFunction` asset. The call node's
dynamic output pins correspond to Function Output nodes sorted by
`sortPriority`, then node ID. The compiler loads the selected
`MaterialFunction` from the library and compiles the chosen output's input
within a new function scope. Function Input nodes are ordered with the same
sort rule and bind to the caller's dynamic input pins by that order.
FunctionInput has a Preview Any input and an output; properties are `name`
(default `In`), `inputType` (Float1, Float2, Float3, Float4, Texture2D,
TextureCube, StaticBool; default Float3), `sortPriority` (0),
`usePreviewAsDefault` (true), and an empty description. FunctionOutput has
an Any Output input; properties are `name` (default `Result`),
`sortPriority` (0), and an empty description. Both boundary descriptors are
hidden from the ordinary node palette.

Supported input types are Float1–Float4, Texture2D, TextureCube and StaticBool.
When a caller pin is unconnected, the function input's preview input is used
only when `usePreviewAsDefault` is true.

The compiler rejects direct/indirect recursion (`'<path>' calls itself`) and
nesting deeper than 16. Diagnostics from inside a function are attributed to
the call site and include the function path. `FunctionOutput` is consumed by
compiling its input; it does not need a standalone compiler dispatch entry.

## Additional descriptor and compiler details

The following entries extend the inventory with source-derived schemas.
Properties are identified by their serialized node-property key.

### Constants

| Identifier | Inputs | Outputs | Properties |
| --- | --- | --- | --- |
| `Constant` | None | 0: Float1 | `value` Float, default `0.0` |
| `Constant2Vector` | None | 0: Float2 | `value` Vec4, default `(0,0,0,0)` |
| `Constant3Vector` | None | 0: Float3 | `value` Vec4, default `(0,0,0,0)` |
| `Constant4Vector` | None | 0: Float4 | `value` Vec4, default `(0,0,0,0)` |
| `StaticBool` | None | 0: Bool | `value` Bool, default `false` |

Constant nodes emit a compile-time constant. The vector nodes consume the
leading components corresponding to their output width.

### Parameter nodes

| Identifier | Inputs | Outputs | Properties |
| --- | --- | --- | --- |
| `ScalarParameter` | None | 0: Float1 | Parameter metadata; `default` Float 0; `sliderMin` 0; `sliderMax` 0 |
| `VectorParameter` | None | 0: Float3 RGB, 1: Float1 R, 2: Float1 G, 3: Float1 B, 4: Float1 A, 5: Float4 RGBA | Parameter metadata; `default` Vec4 `(1,1,1,1)` |
| `TextureSampleParameter2D` | 0: Float2 UVs, default UV0 | 0 RGB Float3, 1 R, 2 G, 3 B, 4 A Float1, 5 RGBA Float4 | Texture asset; sampler properties; parameter metadata |
| `TextureSampleParameterCube` | 0: Float3 UVs/direction, default reflection vector | Same six color outputs as 2D sample | TextureCube asset; sampler properties; parameter metadata |
| `TextureObjectParameter` | None | 0: Texture2D | Texture asset and parameter metadata |
| `StaticSwitchParameter` | 0 True Any, 1 False Any | 0: Any | Parameter metadata; `default` Bool false |
| `StaticBoolParameter` | None | 0: Bool | Parameter metadata; `default` Bool false |
| `CollectionParameter` | None | 0: Float4 | `collection` asset; `parameter` string, default empty |

`ScalarParameter` and `VectorParameter` are described as instance-overridable
without recompilation. Static switch parameters choose a compile-time branch;
the compiler compiles only the selected branch, and an instance override
requires its own shader permutation. CollectionParameter reads a named scalar
or vector from a selected ParameterCollection through the material library
and preshader. Its registered output descriptor is Float4, while the compiler
returns Float1 for scalar collection values and Float4 for vector values;
account for this when connecting it to strongly typed pins.

Every parameter node using `ParamMeta` has `group` default `None`,
`sortPriority` default `32`, and an empty description. Parameter-name defaults
are `Param` for ScalarParameter, `Color` for VectorParameter, `Texture` for
2D texture/object parameters, `Cubemap` for the cube sampler, `Switch` for
StaticSwitchParameter, and `Bool` for StaticBoolParameter. Texture parameter
nodes inherit the shared sampler enum properties documented in the
[Texture guide](../13_Textures/MaterialTextures.md).

### Math-node signatures and numeric boundaries

The Math category's `Any` pins describe graph pin compatibility, not
acceptance of arbitrary graph values: these compiler handlers operate on
numeric floats and reject bool/texture chunks where a float is required.
`Unify` widens a Float1 to the widest operand, but rejects mismatched
non-scalar widths. The table records the current descriptor inputs, defaults
and compiler result shape; an "input width" result means Float1 through
Float4 after unification.

| Node | Inputs and defaults | Output / implemented operation |
| --- | --- | --- |
| `Add` | A=0, B=1 | Input width; component-wise `A + B` |
| `Subtract` | A=0, B=1 | Input width; component-wise `A - B` |
| `Multiply` | A=0, B=1 | Input width; component-wise `A * B` |
| `Divide` | A=1, B=1 | Input width; component-wise `A / B`; no zero-divisor guard |
| `Power` | Base=0, Exp=2 | Input width; `pow(Base, Exp)` |
| `Min`, `Max` | A=0, B=0 | Input width; component-wise minimum/maximum |
| `Clamp` | Input=0, Min=0, Max=1 | Input width; clamps each lane; runtime edge order is not validated |
| `Saturate` | Input=0 | Input width; clamps each lane to `[0,1]` |
| `OneMinus` | Input=0 | Input width; `1 - Input`; non-float values report `Needs a float input` |
| `Lerp` | A=0, B=1, Alpha=0.5 | Unified input width; `mix(A, B, Alpha)`; Alpha is not clamped |
| `Fmod` | A=0, B=1 | Input width; truncation-based remainder, sign follows A |
| `Arctangent2` | Y=0, X=1 | Input width; `atan(Y, X)` in radians |
| `Step` | Y=0.5, X=0 | Input width; 1 when `X >= Y`, otherwise 0 |
| `SmoothStep` | Min=0, Max=1, Value=0.5 | Unified input width; Hermite interpolation; equal/reversed edges are not validated |
| `Abs` | Input=0 | Input width; absolute value |
| `SquareRoot` | Input=0 | Input width; `sqrt(Input)` |
| `Exp` | Input=0 | Input width; `exp(Input)` |
| `Log2` | Input=0 | Input width; base-2 logarithm |
| `Sine`, `Cosine` | Input=0; `period`=1 | Input width; positive period converts cycles to radians; zero/negative means radians |
| `Tangent` | Input=0 | Input width; tangent of radians |
| `Arcsine`, `Arccosine` | Input=0 | Input width; inverse trig in radians; input is not clamped to the function domain |
| `Floor`, `Ceil`, `Round` | Input=0 | Input width; GLSL floor, ceil or round |
| `Frac` | Input=0 | Input width; `x - floor(x)`, so negative values return a nonnegative fractional part |
| `Sign` | Input=0 | Input width; -1, 0 or 1 |
| `Normalize` | Input=0 | Input width; divides by vector length; a zero constant falls through to GLSL `normalize` |
| `Dot` | A=0, B=0 | Float1; dot product after width unification |
| `Length` | Input=0 | Float1; Euclidean length |
| `Distance` | A=0, B=0 | Float1; Euclidean distance after width unification |
| `Cross` | A=(0,0,0), B=(0,0,0) | Float3; cross product after casting both operands to Float3 |
| `If` | A=0, B=0, greater/equal/less branches=0; threshold=`0.00001` | Unified branch width; compares A/B as Float1 and selects the equal branch inside the threshold band |
| `AppendVector` | A=0, B=0 | Combined width; concatenates lanes in order; rejects non-floats and totals over Float4 |
| `ComponentMask` | Input=0; R/G=true, B/A=false | FloatN of selected lanes in RGBA order; empty or out-of-range masks are errors |
| `BreakOutFloat2Components` | Float=(0,0) | Outputs R and G as Float1 |
| `BreakOutFloat3Components` | Float=(0,0,0) | Outputs R, G and B as Float1 |
| `BreakOutFloat4Components` | Float=(0,0,0,0) | Outputs R, G, B and A as Float1 |
| `MakeFloat2` | X=0, Y=0 | Float2; each input is cast to Float1 |
| `MakeFloat3` | X=0, Y=0, Z=0 | Float3; each input is cast to Float1 |
| `MakeFloat4` | X=0, Y=0, Z=0, W=0 | Float4; each input is cast to Float1 |
| `Desaturation` | Input=(0,0,0), Fraction=1; luminance factors=(0.3,0.59,0.11,0) | Float3; mixes the color toward weighted luminance without clamping Fraction |
| `RemapValueRange` | Input=0.5, InputLow=0, InputHigh=1, TargetLow=0, TargetHigh=1 | Unified width; `TargetLow + (Input-InputLow)/(InputHigh-InputLow)*(TargetHigh-TargetLow)` |

`If` evaluates the comparison branches against `A > B + threshold` and
`A < B - threshold`; values within the band select `AEqualsB`. Its branch
inputs must unify to a compatible numeric width. A constant comparison lets
the compiler return the selected branch chunk, but all graph inputs are
compiled and type-checked first.

`RemapValueRange` does not clamp its normalized input or guard a zero-width
source range. Its result can extrapolate beyond TargetLow/TargetHigh, and
`InputHigh == InputLow` reaches division by zero. Likewise, the standard
`SmoothStep` path has no edge-order validation. Treat these as authored-data
constraints rather than compiler diagnostics.

### Math evaluation and constant folding

`MapN`-based math nodes first unify their float widths, then fold a fully
constant result when the folded lanes are finite. A non-finite folded result
is not emitted as a compile error; it falls through to a uniform/preshader or
shader expression path. Operations with a registered `PreOpFor` mapping can
run in the preshader for uniform inputs; other operations remain shader code
unless a node handler provides its own preshader implementation. Binary
arithmetic follows the same finite-constant fallback in `Translator::Binary`.

There is a specific compile-time/runtime distinction for reversed Clamp
bounds: constant folding uses `max(Min, Max)` as the upper edge, while
generated GLSL emits `clamp(Input, Min, Max)` directly. Avoid reversed bounds
instead of relying on one path's behavior. Constant folding is a compiler
optimization, not a promise that every invalid numeric domain is diagnosed.
`Round` also has separate constant and shader implementations (`std::round`
versus GLSL `round`); exact half-way values may follow different tie rules.

The `[compiler][expr]` catalogue checks representative result types and
frequencies, and the focused constant-fold tests cover selected arithmetic,
trigonometric, remap and vector-shaping examples. The broad
`[compiler][coverage]` fixture checks shaderc acceptance for nodes in some
domain/pass configurations; it is not numerical comparison against a
reference for all 45 Math nodes.

### Texture nodes

| Identifier | Inputs | Outputs | Properties / compiler behavior |
| --- | --- | --- | --- |
| `TextureSample` | UVs Any; Tex Any; MipValue Float1; DDX Float2; DDY Float2 | RGB, R, G, B, A, RGBA outputs | Texture asset plus sampler enums; Tex link overrides assigned texture |
| `TextureObject` | None | 0: Texture2D | Texture asset path; emits a texture handle |
| `TextureProperty` | Required Texture Texture2D | 0: Float2 | `property`: TextureSize or TexelSize |
| `TextureSampleParameter2D` | UVs Float2 default UV0 | Six color-channel outputs | Replaceable 2D asset; sampler settings |
| `TextureSampleParameterCube` | UVs Float3 direction, defaults reflection vector | Six color-channel outputs | Replaceable cube asset; sampler settings |

For TextureSample, a missing assigned texture reports
`Texture Sample has no texture`; a linked Tex that is not a texture object
reports `Tex needs a texture object`. TextureProperty accepts Texture2D only.
Texture sample `sampler`, `address`, `filter` and `mipMode` enum values and
defaults are recorded in the texture guide.

### Coordinate nodes

| Identifier | Inputs | Outputs | Properties / behavior |
| --- | --- | --- | --- |
| `TextureCoordinate` | None | 0: Float2 | `index` Int 0, clamped 0–7; `uTiling`/`vTiling` 1; `unMirrorU`/`unMirrorV` false |
| `Panner` | 0 Coordinate Float2, 1 Time Float1, 2 Speed Float2 | 0: Float2 | `speedX`/`speedY` 0; `fractionalPart` false; unconnected Coordinate/Time default to UV0/scene time |
| `Rotator` | 0 Coordinate Float2, 1 Time Float1 | 0: Float2 | center `(0.5,0.5)`, speed `0.25` radians/second |
| `WorldPosition` | None | 0: Float3 | `offsets`: IncludingOffsets or ExcludingOffsets |
| `ObjectPosition` | None | 0: Float3 | World-space `P.objectPos` |
| `ActorPosition` | None | 0: Float3 | Currently compiles to the same `P.objectPos` as ObjectPosition |
| `ObjectRadius` | None | 0: Float1 | Object bounding sphere radius |
| `ObjectBounds` | None | 0: Float3 | Local-space bounding-box half extent |
| `CameraPositionWS` | None | 0: Float3 | World-space camera position |
| `CameraVectorWS` | None | 0: Float3 | Surface-to-camera vector |
| `VertexNormalWS` | None | 0: Float3 | World-space vertex normal |
| `PixelNormalWS` | None | 0: Float3 | Pixel-only world normal after Material Output Normal |
| `VertexTangentWS` | None | 0: Float3 | World-space vertex tangent |
| `ReflectionVectorWS` | None | 0: Float3 | `reflect(-cameraVector, worldNormal)` using the vertex normal |
| `SceneDepth` | 0: Float2 UVs; default current screen UV | 0: Float1 linear depth | Pixel-only; Surface translucent-family or PostProcess only |
| `ScreenPosition` | None | 0: Float2 ViewportUV, 1: Float2 PixelPosition | Pixel-only |
| `ViewSize` | None | 0: Float2 | Viewport size in pixels |
| `PixelDepth` | None | 0: Float1 | Pixel-only linear view depth |
| `VertexColor` | None | 0 RGB Float3, 1 R, 2 G, 3 B, 4 A Float1, 5 RGBA Float4 | Reads mesh vertex colour |
| `Time` | None | 0: Float1 | `period` Float 0 means no wrap; positive values wrap with modulo |
| `DeltaTime` | None | 0: Float1 | Seconds since previous frame |

`TextureCoordinate` selects one of eight shader-context slots, but the
inspected `MeshVertex` format carries only UV0. Surface draws populate slot 0
from the mesh and initialize slots 1–7 to zero; connected CustomUV outputs
replace selected slots before interpolation. PostProcess fills every slot
with fullscreen UV. The node clamps its index to 0–7, applies optional
un-mirroring, then multiplies by U/V tiling. See the
[texture-coordinate reference](../13_Textures/MaterialTextures.md#uv-coordinates-and-coordinate-expressions)
for the mesh/custom-UV boundary.

`Panner` computes `Coordinate + Speed * Time`; when `fractionalPart` is
enabled it applies `fract`. SceneDepth uses the selected UV or current screen
UV and calls the scene-depth shader helper.

### Selected utility nodes

| Identifier | Inputs | Outputs | Properties / compiler behavior |
| --- | --- | --- | --- |
| `Fresnel` | 0 ExponentIn Float1 (5); 1 BaseReflectFractionIn Float1 (0.04); 2 Normal Float3 (defaults to pixel/world normal) | 0: Float1 | Calls `LumaFresnel` with the camera vector |
| `BumpOffset` | 0 Coordinate Float2; 1 required Height Float1; 2 HeightRatioInput Float1 (0.05) | 0: Float2 | `referencePlane` Float 0.5 |
| `NormalFromHeight` | 0 required HeightMap Texture2D; 1 Intensity Float1 (1); 2 UVs Float2 (default UV0) | 0: Float3 | Pixel-only; calls `LumaNormalFromHeight` |
| `BlendAngleCorrectedNormals` | BaseNormal Float3 `(0,0,1)`; AdditionalNormal Float3 `(0,0,1)` | 0: Float3 | Calls `LumaBlendAngleCorrectedNormals` |
| `ParallaxOcclusionMapping` | HeightmapTexture Texture2D required; HeightRatio Float1 `0.05`; MinSteps Float1 `8`; MaxSteps Float1 `32`; UVs Float2 default UV0 | 0 ParallaxUVs Float2; 1 PixelDepthOffset Float1 | Pixel-only; `channel` enum R/G/B/A; compiler reuses one ray-march result for both outputs |
| `DDX`, `DDY` | Value Any `0` | 0: same numeric type | Pixel-only; `dFdx` / `dFdy` |
| `Transform` | Required Input Float3 | 0: Float3 | `source`/`destination`: Tangent, Local, World, View; defaults Tangent -> World |
| `TransformPosition` | Required Input Float3 | 0: Float3 | `source`/`destination`: Local, World, View; defaults Local -> World |
| `VertexInterpolator` | 0 required VS Any | 0 PS Any | Compiles input in vertex stage; rejects texture/bool values crossing to pixel stage |

`Transform` accepts a required Float3 `Input`; its `source` and `destination`
properties each select Tangent, Local, World or View. The defaults are Tangent
to World. `TransformPosition` accepts a required Float3 and selects Local,
World or View, defaulting Local to World. If source and destination match,
the compiler returns the input unchanged; otherwise it emits the appropriate
transform helper.

`DDX` and `DDY` each accept one Any `Value`, return Any and are pixel-only;
they call `dFdx` and `dFdy`. `NamedRerouteDeclaration` has an Any input,
default name `Reroute`, and passes through its value. `NamedRerouteUsage` has
the same default name and no inputs; it resolves the first declaration with
the matching name in the current graph or emits
`No Named Reroute Declaration called '<name>'`. `Reroute` is an Any-to-Any
passthrough.

`Custom` exposes an Any output (output type selected by its `outputType`
enum: Float1–Float4). Its `code` defaults to `return vec3(1.0, 0.0, 1.0);`;
`inputs`, `outputs` and `includes` default to empty strings. Each custom input
must compile to a numeric float. Additional outputs use
`Name:Float1..Float4`; invalid declarations report
`Additional output '<entry>' must be Name:Float1..Float4`, and non-float
inputs report `Custom input '<name>' must be a float value`. The snippet is
inserted into generated GLSL and is not sandboxed.

`TextureProperty` takes required input 0 `Texture` (Texture2D) and returns
Float2. Its `property` enum defaults to `TextureSize`; the other value is
`TexelSize`, implemented as reciprocal texture dimensions. A non-2D input
reports `Texture needs a 2D texture object`.

The `SceneTexture` descriptor has Float2 UVs (default current pixel), a
Float4 Color output, Float2 Size output and Float2 InvSize output. Its
`id` enum values and material restrictions are listed in
[Material Textures](../13_Textures/MaterialTextures.md).

The utility shader helpers have the following source-level behavior:

* **Fresnel:** Normalize N and V, clamp `N·V` to `[0,1]`, set
  `k = pow(1 - N·V, max(exponent, 0))`, and return
  `k + baseReflect * (1-k)`. BaseReflectFraction is the facing value; the
  result approaches 1 at grazing angles.
* **Bump Offset:** Transform the camera direction into tangent space and
  offset UV by `(view.x, -view.y) * ((height-referencePlane)*ratio)`.
* **Parallax Occlusion Mapping:** Use pixel derivatives to sample the selected
  height channel, choose an angle-dependent step count clamped to 1–256, and
  march the view ray until it crosses the height field. Output XY is the
  interpolated hit UV; Z is depth below the surface for PixelDepthOffset.
  The helper samples the height texture repeatedly, so it is materially more
  expensive than a single sample.
* **Normal From Height:** Derive the height gradient using screen derivatives
  and the UV-to-texel transform. It samples channel R; a near-singular UV
  derivative determinant returns `(0,0,1)`. It is pixel-only.
* **Blend Angle Corrected Normals:** Apply reoriented normal mapping with
  `detail` layered onto `base`, then normalize.
* **Rotator:** Rotate around the configured center by `time * speed` radians.
  **Un-mirror:** Fold the selected UV axes with a triangle-wave transform.
* **Transform helpers:** Directions use tangent/local/world/view basis
  transforms; positions additionally include translation for Local/View
  spaces. These are not interchangeable operations.

These helper implementations are from the shared material GLSL include.
They describe the current Vulkan shader helper, not a guarantee that every
render backend uses the same implementation.

### Geometry, view, and frame values

These expressions read values already present in the shader's `MaterialParameters`
or frame uniform data; they do not issue texture samples.

| Expression | Current value | Stage / interpretation |
| --- | --- | --- |
| `WorldPosition` | `P.worldPos` or `P.worldPosNoOffset` | Vertex or pixel varying; the `offsets` enum selects inclusion of World Position Offset. |
| `ObjectPosition`, `ActorPosition` | `P.objectPos` | World-space model translation. `ActorPosition` currently aliases the same object field; it is not a separate actor transform lookup. |
| `ObjectRadius` | `P.objectRadius` | Radius value uploaded with object bounds. |
| `ObjectBounds` | `P.objectBounds` | Local-space half extent, not full dimensions and not world-space extents. |
| `CameraPositionWS` | Frame camera position | World-space camera origin. |
| `CameraVectorWS` | `P.cameraVector` | Normalized surface-to-camera vector. |
| `VertexNormalWS` | `P.worldNormal` | Interpolated world normal; the pixel setup flips it for back faces. |
| `PixelNormalWS` | `P.pixelNormal` | Pixel-only world normal after the material Normal input has been applied. |
| `VertexTangentWS` | `P.worldTangent` | World-space tangent prepared for the pixel material context. |
| `ReflectionVectorWS` | `reflect(-P.cameraVector, P.worldNormal)` | Uses the vertex/world normal field, not the post-normal-map pixel normal. |
| `ScreenPosition` output 0 | `P.screenUV` | Pixel-only viewport UV, normalized by reciprocal viewport dimensions. |
| `ScreenPosition` output 1 | `P.pixelPos` | Pixel-only `gl_FragCoord.xy` in pixel coordinates. |
| `ViewSize` | Frame viewport dimensions | Float2 in pixels; no reciprocal is applied. |
| `PixelDepth` | `P.pixelDepth` | Pixel-only perspective view depth derived from reciprocal clip W. |
| `Time`, `DeltaTime` | Frame time X/Y | Scene seconds and seconds elapsed since the previous frame, respectively. |
| `VertexColor` | `P.vertexColor` | Interpolated mesh vertex color with RGB, individual-channel, and RGBA outputs. |

These values depend on the draw's mesh, transforms, frame and pixel context.
For example, `ObjectBounds` is supplied from local mesh bounds, whereas
`WorldPosition` is a world-space varying. Do not compare their components as
though they used the same coordinate basis. The current renderer's context
setup is in `material_pixel.glsl` and frame accessors are in
`material_frame.glsl`; other rendering backends require their own verification.

### Coordinate generators and animation

`TextureCoordinate` reads a shader-context UV slot, not necessarily an
uploaded mesh channel. Its `index` property is clamped by the compiler to
0–7. On a surface mesh, UV0 comes from the sole `MeshVertex::uv0` attribute;
slots 1–7 start at zero and are replaced only by connected CustomUV outputs.
On the PostProcess fullscreen path, all slots start from screen UV. Optional
un-mirroring folds a selected axis into a repeated triangle-wave pattern;
U/V tiling then multiplies the corresponding coordinate components. The
default is index 0, tiling `(1,1)`, and no un-mirroring.

`Panner` computes `Coordinate + Speed * Time`. Unconnected Coordinate and
Time use UV0 and scene time; the Speed input, if connected, replaces the
`speedX`/`speedY` properties. `fractionalPart=true` applies `fract` to the
result, wrapping the coordinates into `[0,1)` but also introducing a
discontinuity at each wrap. It does not change texture addressing mode.

`Rotator` rotates around `(centerX, centerY)` by `Time * speed`; the default
center is `(0.5, 0.5)` and speed is `0.25` radians per second. Its optional
Time input defaults to scene time. Negative speed reverses the direction;
there is no range validation in the expression handler.

`Time.period` is independent of the Panner or Rotator speed. A positive
period emits modulo-wrapped scene time; zero or a negative period returns
unwrapped scene time. The frame's `DeltaTime` remains the frame interval and
is not derived from the `Time.period` value.

### Scene-buffer reads

`SceneTexture` has an optional Float2 UV input (defaults to current screen UV),
three outputs, and an integer-backed `id` enum:

| Output index | Name | Type | Meaning |
| --- | --- | --- | --- |
| 0 | Color | Float4 | Selected scene buffer sample. For single-channel buffers the current helper uses GLSL `vec4(value)`, repeating the scalar in all four components. |
| 1 | Size | Float2 | Selected buffer's dimensions in pixels. |
| 2 | InvSize | Float2 | Component-wise reciprocal of the selected buffer size. |

The serialized enum order is `SceneColor` (0), `SceneDepth` (1), `WorldNormal`
(2), `BaseColor` (3), `Roughness` (4), `Metallic` (5), `Specular` (6),
`CustomData` (7), and `PostProcessInput0` (8). `Size` and `InvSize` are
selected by the same `id` as Color. The current Vulkan helper maps these
options to scene attachments; a generic `CustomData` RGBA read does not
identify individual shading-model meanings for its channels.

The inspected Vulkan decode path is:

| ID | Vulkan source / decode |
| --- | --- |
| SceneColor | Scene-color RGB with alpha set to 1 |
| SceneDepth | Linearized scene depth repeated into all Float4 components |
| WorldNormal | GBuffer B RGB remapped from `[0,1]` to `[-1,1]`, normalized, alpha 1 |
| BaseColor | GBuffer A RGB with alpha set to 1 |
| Roughness | GBuffer B alpha repeated into all Float4 components |
| Metallic | GBuffer C red repeated into all Float4 components |
| Specular | GBuffer C green repeated into all Float4 components |
| CustomData | GBuffer Custom RGBA as stored; interpretation depends on the material path |
| PostProcessInput0 | Full post-process input RGBA |

Every `SceneTexture` ID is allowed for PostProcess materials. Surface
Translucent, Additive, and Modulate materials may read only IDs 0 and 1
(SceneColor and SceneDepth); other Surface blend modes emit
`Scene Texture can only read this buffer in post-process materials`. The
compiler clamps an out-of-range serialized ID to 0–8 before generating the
sample. The node is pixel-only.

`SceneColor` is a separate Float3 expression with a Float2 `OffsetFraction`
input. The offset is added to screen UV directly; it is a fraction of the view,
not a pixel count. It samples opaque scene color and is restricted to Surface
Translucent, Additive, or Modulate materials. Other domains or blend modes
emit `Scene Color can only be used in translucent materials`. For scene depth,
use `SceneDepth` or `SceneTexture` ID 1; the `SceneColor` expression does not
return alpha or depth.

### Cross-stage, reroute, and coordinate-space utilities

`VertexInterpolator` compiles its input in the vertex stage. If its result is
already available as a uniform value, or the node itself is compiled in the
vertex stage, it returns that value directly. Otherwise it creates a varying
for supported Float1–Float4 data and reads the interpolated value in the pixel
stage. Texture-object and static-bool values are rejected with
`Vertex Interpolator needs a float value`. The transfer is per-vertex
interpolation, not a general means of moving arbitrary pixel-only expressions
to the vertex stage.

`NamedRerouteDeclaration` passes through its input and names the value;
`NamedRerouteUsage` has no input and searches declarations in the current
graph/function scope for an exact name match. The current traversal returns
the first matching declaration in graph node order. A missing match emits
`No Named Reroute Declaration called '<name>'`. Names are not global across
separate graphs. `Reroute` is a simple Any-to-Any pass-through with no name
lookup.

`Transform` treats its Float3 input as a direction and supports Tangent,
Local, World, and View source/destination spaces. `TransformPosition` includes
translation and supports Local, World, and View; it does not offer Tangent
space. If source and destination enum indices are identical, the compiler
returns the input chunk unchanged. Otherwise the generated shader calls a
space-conversion helper. These nodes do not validate whether an input is
semantically a direction or a position beyond requiring a Float3.

### Evidence and verification boundaries

The existing automated coverage has separate layers:

| Test layer | What it checks | What it does not establish |
| --- | --- | --- |
| Expression registry tests | Catalogue uniqueness/order/searchability, selected pin/property metadata, and the pixel-only descriptor flags | Compiler correctness or runtime shader output |
| Expression compile tests | A curated list of node output types and constant/uniform/varying frequencies for one representative setup | All property values, pin combinations or material settings |
| Compiler core tests | Graph cycle diagnostics, output-use warnings and a pixel-only-to-vertex failure | Complete per-node numerical correctness |
| Compile coverage test | Tries each ordinary node in four material configurations, then compiles generated vertex/fragment sources for passes accepted by translation; asserts every node succeeds somewhere and the generated shader-source set exceeds a minimum | Success in every attempted domain, all dynamic pins, sampler states, cube texture bindings, every setting combination or actual GPU pixels |
| Vulkan render tests | Render selected material and post-process fixtures | Visual correctness of every registered node or tutorial |

`ExpressionRegistryTests.cpp` asserts that DDX, DDY, ScreenPosition,
PixelDepth, SceneDepth, SceneTexture, SceneColor, and PixelNormalWS are marked
pixel-only. `ExpressionCompileTests.cpp` compiles registered expressions and
checks their result types and constant/uniform/varying frequencies, including
these coordinate and utility nodes. `CompilerCoreTests.cpp` verifies that a
pixel-only derivative cannot feed the vertex-stage WorldPositionOffset. The
Vulkan post-process render tests construct a SceneTexture node with ID 8
(PostProcessInput0); this confirms that test's path, not every attachment or
blend-mode combination. In this documentation increment, the combined
`[compiler][expr],[graph][registry],[vulkan][render][postprocess]` selection
passed: 1,495 assertions across 15 test cases.

The catalogue compile case contains an expectation for each registered
expression except `CollectionParameter`, `MaterialFunctionCall`,
`FunctionInput`, `FunctionOutput`, and `MaterialOutput`, which it explicitly
marks as covered elsewhere. It checks that each expression compiles without
errors and that output 0 has the expected `ValueType` and value frequency;
the final registry loop checks that no descriptor was omitted from either
the expectation list or the explicit skip list. The fixture supplies a 2D
texture asset for sample nodes, a TextureObject link for texture-property and
height utilities, PostProcess settings for SceneDepth and SceneTexture, and a
translucent blend for SceneColor. It does not enumerate every output pin or
property permutation.

The compile-coverage fixture excludes `MaterialOutput`, `FunctionInput`, and
`FunctionOutput` because those have dedicated translation roles. For texture
pins it creates a 2D TextureObject fixture; cube input is not wired by that
fixture. Its varying branch creates connected inputs, adapts output 0 to
Float3, and links it to material output fields used by the domain. A failed
attempt in one domain is not itself a test failure if the node translates and
shaderc-compiles in another domain. Treat the fixture result as evidence of a
representative shader path, not as the complete compatibility matrix required
by the node reference.

The tables describe current source and focused test coverage. They do not
establish consistent behavior across non-Vulkan backends, every scene
attachment format, every mesh vertex stream, or every editor visual state.

This is still a partial detail set. The remainder of the 102-node inventory
requires the same per-node descriptor, compiler, diagnostic, stage, example
and test mapping before the node encyclopedia is complete.

### Math node schemas

The math registry uses `Any` for many numeric pins. At compile time, `Any`
resolves to the connected/default chunk type. Numeric binary and ternary
helpers unify scalar/vector widths; scalar values can broadcast. Constants
are folded by many handlers, and some uniform operations can run in the
pre-shader stage. These optimizations do not change the declared node schema.

#### Binary and ternary operations

| Identifier | Inputs in index order (type; default) | Output | Operation |
| --- | --- | --- | --- |
| `Add` | A Any `0`; B Any `1` | Any | A + B |
| `Subtract` | A Any `0`; B Any `1` | Any | A - B |
| `Multiply` | A Any `0`; B Any `1` | Any | Component-wise A * B |
| `Divide` | A Any `1`; B Any `1` | Any | Component-wise A / B; no explicit zero guard in node handler |
| `Power` | Base Any `0`; Exp Any `2` | Any | pow(Base, Exp) |
| `Min`, `Max` | A Any `0`; B Any `0` | Any | Component-wise minimum / maximum |
| `Fmod` | A Any `0`; B Any `1` | Any | Remainder with sign of A (`fmod` behavior) |
| `Arctangent2` | Y Any `0`; X Any `1` | Any | atan2(Y, X), radians |
| `Step` | Y Any `0.5`; X Any `0` | Any | 1 when X >= Y, else 0 |
| `Clamp` | Input Any `0`; Min Any `0`; Max Any `1` | Any | Clamp to bounds |
| `Lerp` | A Any `0`; B Any `1`; Alpha Any `0.5` | Any | Mix A to B by Alpha |
| `SmoothStep` | Min Any `0`; Max Any `1`; Value Any `0.5` | Any | Hermite interpolation |
| `Distance` | A Any `0`; B Any `0` | Float1 | Vector distance |
| `Dot` | A Any `0`; B Any `0` | Float1 | Dot product after width unification |

`Cross` uses A Float3 and B Float3, both default zero, and returns Float3.
`RemapValueRange` has five Any inputs in order: Input `0.5`, InputLow `0`,
InputHigh `1`, TargetLow `0`, TargetHigh `1`; it maps the source interval
linearly to the target interval. No special guard is added for equal range
endpoints.

#### Unary operations

Each unary operation has an `Input` Any pin defaulting to `0`, and returns
Any, unless stated otherwise:

| Identifier | Operation / edge behavior |
| --- | --- |
| `Abs` | Absolute value |
| `Saturate` | Clamp to `[0,1]` |
| `OneMinus` | `1 - Input`; non-float values report `Needs a float input` |
| `SquareRoot` | `sqrt(Input)` |
| `Exp` | `exp(Input)` |
| `Log2` | `log2(Input)` |
| `Tangent` | `tan(Input)` in radians |
| `Arcsine`, `Arccosine` | `asin` / `acos` in radians |
| `Floor`, `Ceil`, `Round` | Standard GLSL rounding operations |
| `Frac` | `fract(Input)`, equivalent to `x - floor(x)` |
| `Sign` | -1, 0 or 1 |
| `Normalize` | Unit vector of the input width; rejects non-float values |
| `Length` | Float1 length; rejects non-float values |

`Sine` and `Cosine` use an Input Any defaulting to zero and a `period` Float
property defaulting to `1.0`. A positive period scales input by `2π / period`;
period `0` means input is already radians. Negative period values are not
rejected by the handler and behave as a negative scale.

#### Vector construction and selection

| Identifier | Schema | Notes |
| --- | --- | --- |
| `AppendVector` | A Any `0`, B Any `0` -> Any | Concatenates components; output width follows inputs and must remain supported by the translator. |
| `ComponentMask` | Input Any `0` -> Any | Boolean properties `r=true`, `g=true`, `b=false`, `a=false`; empty selection and out-of-range selected channels are errors. |
| `BreakOutFloat2Components` | Float Float2 `0` -> R Float1, G Float1 | Output indices 0–1 select x/y. |
| `BreakOutFloat3Components` | Float Float3 `0` -> R/G/B Float1 | Output indices 0–2 select x/y/z. |
| `BreakOutFloat4Components` | Float Float4 `0` -> R/G/B/A Float1 | Output indices 0–3 select x/y/z/w. |
| `MakeFloat2` | X Float1 `0`, Y Float1 `0` -> Float2 | Concatenates scalar components. |
| `MakeFloat3` | X/Y/Z Float1 `0` -> Float3 | Concatenates scalar components. |
| `MakeFloat4` | X/Y/Z/W Float1 `0` -> Float4 | Concatenates scalar components. |
| `If` | A Float1 `0`; B Float1 `0`; AGreaterThanB Any `0`; AEqualsB Any `0`; ALessThanB Any `0` -> Any | `threshold` Float property defaults to `0.00001`; values within the threshold choose equality branch. |
| `Desaturation` | Input Float3 `0`; Fraction Float1 `1` -> Float3 | `luminanceFactors` Vec4 defaults to `(0.3,0.59,0.11,0)`; mixes colour toward weighted luminance. |

The `If` comparison selects greater when `A > B + threshold`, less when
`A < B - threshold`, and the equal branch otherwise. With constant A and B,
only the selected branch is compiled. A dynamic comparison emits a
conditional expression.

The compiler constant-folds supported scalar/vector operations when every
input chunk is constant. Uniform inputs may instead become preshader work;
fragment- or vertex-varying inputs remain GLSL expressions. These are
translation choices, not changes to the node's serialized pins.

Width unification permits a Float1 operand to broadcast across the other
operand's Float2, Float3 or Float4 lanes for compatible arithmetic, Dot,
Distance and similar helpers. Two non-scalar operands with unequal widths
cannot be reconciled by broadcasting. `Cross` is stricter: both operands are
cast to Float3. `If` compares Float1 values but unifies all three result
branches to one output width. The construction nodes cast each component to
Float1 before concatenation; Break Out nodes cast their source to the named
width before selecting a lane.

#### Examples and limits

The focused `ExpressionCompileTests.cpp` numeric checks currently establish
these representative constant-fold and vector-shaping results:

| Expression | Fixture | Expected result checked |
| --- | --- | --- |
| `Lerp` | A `0`, B `10`, Alpha `0.25` | `2.5` |
| `Clamp` | Input `5`; default bounds `0` and `1` | `1` |
| `OneMinus` | Input `0.25` | `0.75` |
| `Power` | Base `2`, exponent `3` | `8` |
| `Sine` | Input `0` | `0` within `1e-6` |
| `RemapValueRange` | Input `0.5`, source `[0,1]`, target `[10,20]` | `15` |
| `Dot` | `(1,2,3) · (4,5,6)` | Float1 `32` |
| `AppendVector` | Float2 `(1,2)` plus Float1 `3` | Float3 `(1,2,3)` |
| `ComponentMask` | Float4 `(1,2,3,4)` with default R/G mask | Float2 `(1,2)` |
| `If` | A `1`, B default `0`, greater branch `(7,8,9)` | Float3 greater branch |

These are the current test fixtures, not a complete numerical specification
for every input range or property value. In particular, they do not establish
behavior for degenerate domains such as division by zero or equal remap
endpoints.

* **Lerp:** Alpha 0 returns A; Alpha 1 returns B.
* **Component mask:** Selecting R and B returns a two-component result; an
  enabled channel beyond the source width is a compile error.
* **Append:** Append two Float2 values to make a Float4; use MakeFloatN when
  each component is already scalar.
* **Fmod:** Negative A keeps a negative remainder sign; do not substitute
  GLSL `mod` assumptions.
* **Power, log and square root:** Inputs outside mathematical domains are not
  clamped by these handlers; author graphs with valid ranges.
* **Divide and RemapValueRange:** Zero divisors / zero input range have no
  explicit safety behavior here.
* **Clamp:** The generated GLSL expression uses the supplied bounds as-is.
  Constant folding clamps the high bound up to the low bound when the bounds
  are reversed. Avoid reversed limits when GPU and folded results must match.
* **SmoothStep:** Equal bounds have no explicit guard in the generated
  expression or the constant-fold formula.
* **Desaturation:** The luminance weights are serialized as a Vec4 but only
  RGB are used. The result is `mix(Input, dot(Input, weights.rgb), Fraction)`;
  Fraction is not clamped, so values outside `[0,1]` extrapolate.

This math coverage is schema- and source-derived, not a set of executed
numeric tests. A remaining node encyclopedia must still map each operation
to its exact diagnostics, stage support, test cases and edge outputs.

## Node coverage still required

For each registered node, the full encyclopedia must still record:

* Every input and output pin's index, concrete type, default and optional flag.
* Every property key, type, default, enum values, numeric range and asset type.
* Exact compiler mathematics and shader-stage/domain/blend compatibility.
* Valid, invalid, boundary and expected-value examples.
* Supported Python construction syntax and current diagnostics.
* Verified test coverage and performance considerations.

No inferred node behavior should be published as verified until that
cross-reference is complete. See the [coverage matrix](../Appendices/MaterialDocumentationCoverage.md).

## Source references

* `Engine/Material/Graph/src/Expressions/ConstantsParameters.cpp`
* `Engine/Material/Graph/src/Expressions/Math.cpp`
* `Engine/Material/Graph/src/Expressions/TextureCoordinates.cpp`
* `Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`
* `Engine/Material/Graph/include/Luma/MaterialGraph/ExpressionRegistry.h`
* `Engine/Material/Compiler/src/ExpressionCompilers.cpp`
* `Engine/Material/Compiler/src/Expressions/Common.cpp`
* `Engine/Material/Compiler/src/Expressions/Math.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/Compiler/src/Expressions/`
* `Engine/Rendering/Vulkan/shaders/material_functions.glsl`
* `Engine/Rendering/Vulkan/shaders/material_params.glsl`
* `Engine/Rendering/Vulkan/shaders/material_pixel.glsl`
* `Engine/Rendering/Vulkan/shaders/material_template.vert`
* `Engine/Rendering/Vulkan/shaders/material_frame.glsl`
* `Engine/Rendering/RHI/include/Luma/RHI/MeshData.h`
* `Engine/Material/Compiler/src/PassAssembly.cpp`
* `Tests/Material/ExpressionRegistryTests.cpp`
* `Tests/Material/ExpressionCompileTests.cpp`
* `Tests/Material/CompilerCoreTests.cpp`
* `Tests/Material/CompileCoverageTests.cpp`
* `Tests/Rendering/MaterialRenderTests.cpp`

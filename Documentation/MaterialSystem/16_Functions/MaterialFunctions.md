---
title: Material Functions
description: Function-related graph nodes, call sites and current source limitations.
slug: /materials/functions
category: Materials
sidebar_position: 16
audience:
  - Developers
  - Technical Artists
status: source-confirmed
engine_version: "source snapshot 3992beeeadd3abb0e5d3ff9b74e7e62fadf49b2a; working tree also contains uncommitted changes"
last_verified: 2026-11-27
---

# Material Functions

## Function-related expressions

The registry contains three function-related node entries. The catalogue
includes MaterialFunctionCall and function input/output-related expressions.
The exact names, pins, properties and compiler handlers are catalogued in the
[Node Reference](../08_Nodes/MaterialNodeReference.md).

Function assets, function-call graph nodes and compiler expansion are separate
layers. The compiler supports inline calls, but the complete interactive
authoring/save/reopen workflow and every nested-call case still need direct
editor verification.

## Reuse and graph organization

Before extracting a graph into a function, verify that the function asset can
be created, opened, edited, saved, referenced and compiled by the active
editor build. For reusable logic that is not yet verified end-to-end, keep
nodes in the material graph or generate them through Python rather than
assuming an unverified function workflow.

## Compilation behavior

`MaterialFunctionCall` loads the selected function through `MaterialLibrary`,
derives its signature from Function Input and Function Output nodes, then
compiles the requested output inline in a scoped graph traversal. Inputs and
outputs are ordered by `sortPriority`, with node ID as the tie-break. Each
Function Input binds to the matching caller pin. If the caller pin is
unconnected, the Function Input's Preview value is used only when
`usePreviewAsDefault` is true.

Function inputs support Float1–Float4, Texture2D, TextureCube and StaticBool.
Float inputs use the translator's numeric casts; texture and bool values must
match exactly. Function errors are annotated with the call site and nested
function path.

The translator reports an error for direct or indirect recursion and rejects
nesting deeper than 16 calls. The current compiler memoizes per call scope, so
reusing a call node does not merge unrelated function bindings.

### Signature construction and call-pin mapping

The compiler scans the function graph's `FunctionInput` and `FunctionOutput`
nodes. Input signatures include node ID, `name`, `description`,
`sortPriority`, and the input type decoded from `inputType`. Output signatures
include node ID, name, description and sort priority; the output value type is
the type of the connected value compiled from its `Output` input.

Both signature lists sort by ascending `sortPriority`, then ascending node
ID. The index in the sorted input list is the call node's input pin index;
the input's display name is not used to find the binding at compile time.
Output pins use the same ordering and each output pin compiles the associated
FunctionOutput node's input pin 0. Changing sort priorities can therefore
change the caller pin mapping even when node names stay unchanged. Treat
signature order as an API when editing a function used by existing callers.

FunctionInput node IDs are used to find the current node's position in the
signature. For a connected caller pin, the compiler switches back to the
parent graph scope and compiles that linked input. Numeric values are cast to
the declared Float width: a scalar can expand and wider vectors can truncate
with a warning, but a narrower non-scalar cannot expand to a wider vector
without an explicit Append. StaticBool, Texture2D and TextureCube require an
exact matching type and produce type-specific diagnostics when mismatched.

### Preview defaults and authoring behavior

`FunctionInput` has a `Preview` input whose unconnected value can be stored in
the node's `in.Preview` property, plus a `usePreviewAsDefault` Boolean. When
the call-site input is unconnected:

1. With `usePreviewAsDefault=true`, the compiler evaluates the function
   input's Preview value as the call's input.
2. With `usePreviewAsDefault=false`, translation reports
   `Input '<name>' isn't connected`.
3. If the selected function or call path is missing, the call itself receives
   a diagnostic; the preview value does not make an invalid function asset
   loadable.

The compiler tests exercise both default branches. Preview behavior does not
demonstrate the Material Function Editor's visual preview, which remains a
separate editor workflow. Likewise, a successful in-memory call does not prove
that a saved caller and function reopen with the same asset references.

### Diagnostics, depth and scope

| Condition | Source behavior |
| --- | --- |
| Empty `function` property | `No Material Function selected` on the call node |
| Asset path does not resolve | `Material Function '<path>' was not found` on the call node |
| Requested output index is outside the sorted signature | `'<path>' has no output <index>` |
| Function Input used outside a function graph | `Function Input is only valid inside a Material Function` |
| Function called directly or through a chain that returns to the same path | `'<path>' calls itself`, attributed to the originating material call |
| More than 16 nested calls | `Material Functions nest more than 16 deep` |
| Unconnected input with preview disabled | `Input '<name>' isn't connected` |
| Wrong bool/texture type | Error names the input and required Static Bool, Texture Cube, or Texture 2D type |

Nested diagnostics are attributed to the outer material call site and include
the nested function path. Each call node in a graph scope receives its own
compiled scope, so using one function twice with different caller inputs does
not reuse the first caller's binding. A recursive path is rejected before
descending into the repeated function; the depth guard prevents runaway
expansion even when the path is not a direct self-cycle.

### Minimal tested graph

The focused compiler fixture builds `MF_Double` as follows:

| Node | Property / connection |
| --- | --- |
| FunctionInput | Name `X`, Float1 |
| Constant | Value `2.0` |
| Multiply | FunctionInput output to A; Constant output to B |
| FunctionOutput | Name `Result`; Multiply output to input 0 |

The material's MaterialFunctionCall references `/Game/MF_Double`, connects
Constant `3.0` to call input 0 and connects call output 0 to Metallic. The
compiler test checks for the folded value `6.0`. A second call with `4.0`
produces `8.0`, verifying that two call sites keep separate bindings. This is
a compiler fixture, not an interactive save/reopen tutorial.

## Recommended verification before production use

* Create a minimal function with one scalar input and one output.
* Call it from a graph material and compile.
* Test vector and texture-valued inputs separately.
* Save/reopen both function and caller; verify references.
* Confirm diagnostics for missing assets, invalid pins and recursive calls.
* Test a change in the function and confirm dependent materials update.

Interactive editor/save/reopen behavior and vector/texture function input
combinations remain outstanding. The existing `[compiler][function]` test
selection was run during this documentation pass: 9 test cases and 59
assertions passed, covering reused calls, nested functions, recursion, preview
defaults, missing assets, signature ordering and collection-value
reevaluation. This run does not verify the interactive function editor or
full save/reopen workflow.

## Source references

* `Engine/Material/Graph/src/Expressions/UtilityFunctionsOutput.cpp`
* `Engine/Material/Compiler/src/Expressions/Functions.cpp`
* `Engine/Material/Compiler/src/Expressions/Collections.cpp`
* `Engine/Material/Compiler/src/ExpressionCompilers.cpp`
* `Engine/Material/Compiler/src/Translator.cpp`
* `Engine/Material/src/GraphAssets.cpp`
* `Engine/Material/include/Luma/Material/GraphAssets.h`

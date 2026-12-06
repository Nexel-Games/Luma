# XGraph Architecture

## Overview

**Luma XGraph** (`Luma::XGraph`, CMake target `LumaXGraph`) is Luma Engine's native, strongly-typed visual scripting framework. It is split cleanly between the engine runtime/authoring core (`Engine/XGraph/`) and the editor adapter (`Editor/LumaEditor/XGraphGraphModel.*` and `XGraphEditor.*`), reusing `Luma::GraphEditor` without coupling XGraph to Material Editor or Animation Blueprint internals.

## Module Layering

- **Engine Core (`Engine/XGraph/`)**:
  - `Core/` — `XGraphTypes`, `XGraphPin`, `XGraphNode`, `XGraphConnection`, `XGraphRegistry`, `XGraphNodeFactory`, `XGraphDiagnostics`
  - `Types/` — `TypeRegistry`, `TypeConversion`
  - `Graph/` — `XGraph` (variables, functions, subgraphs, nodes, links), `XGraphSerializer`
  - `Validation/` — `ConnectionValidator`, `GraphValidator`
  - `Runtime/` — `RuntimeValues`, `ExecutionContext`, `NodeExecution`
  - `Bindings/` — `EngineBindings` (Unified `Luma::EngineAPI` bridge)
  - `Nodes/` — `GeneratedRegistryCatalog` (702 catalog nodes) + modular binding files (`CoreNodes`, `MathContainerNodes`, `GameplayNodes`, `FrameworkNodes`)
- **Editor (`Editor/LumaEditor/`)**:
  - `XGraphGraphModel` implements `GraphEditor::IGraphModel` over `XGraph::Graph`.
  - `XGraphEditor` connects the dockable `Graph`, `Components`, `My Graph`, `Details`, and `Toolbar` panels.

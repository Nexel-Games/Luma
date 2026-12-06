# XGraph Test Report

**Test Executable:** `build/bin/Development/LumaTests.exe` (Filter: `[xgraph]`)  
**Result:** **13 / 13 test cases passed** · **6,426 / 6,426 assertions passed**

## Test Suites
1. `Tests/XGraph/XGraphRegistryTests.cpp` — Verifies all 702 JSON catalog nodes are registered, unique, valid, instantiable via `NodeFactory`, and `EngineAPI` nodes are exposed.
2. `Tests/XGraph/XGraphCoreAndValidationTests.cpp` — Verifies `TypeRegistry` inheritance, `ConnectionValidator` rejection messages, pure cycle detection, wildcard type inference/reset, and dynamic pin add/remove.
3. `Tests/XGraph/XGraphDemoGraphsTests.cpp` — Verifies Demo Graphs 01–10: basic execution, math, real `Luma::Scene` actor spawn/transform/movement, container operations, stateful `Delay`/`DoOnce` instance isolation, JSON round-trip + unknown node preservation, and `ApiPending` gating.
4. `Tests/XGraph/XGraphEditorModelTests.cpp` — Verifies `XGraphGraphModel` actions, drag-off pin filtering, spawn, connect, inline value editing, undo/redo, and copy/paste.

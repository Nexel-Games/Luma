# XGraph Node Registration

`NodeRegistry` (`Engine/XGraph/include/Luma/XGraph/Core/XGraphRegistry.h`) manages all node definitions and runtime execution bindings:

- **Methods**: `RegisterNodeDefinition`, `RegisterNodeScoped` (RAII `RegistrationToken` for plugins), `UnregisterNodeDefinition`, `FindNodeDefinition`, `GetNodeDefinitions`, `GetNodesByCategory`, `GetNodesForGraphContext`, `SearchNodes`, `RegisterRuntimeBinding`, `FindRuntimeBinding`, `ValidateRegistry`, and `ComputeCoverageSummary`.
- **Catalog Pipeline**: `Scripts/GenerateXGraphCatalog.py` converts `docs/XGRAPH/Luma_XGraph_Node_Registry.json` (702 nodes across 42 categories) into `Engine/XGraph/src/Nodes/GeneratedRegistryCatalog.cpp` so runtime builds never depend on external development files.
- **Unified API Discovery**: `RegisterEngineApiBindings` automatically registers callable `Luma::API::Registry()` functions under `xg.api.<ns>.<key>`.

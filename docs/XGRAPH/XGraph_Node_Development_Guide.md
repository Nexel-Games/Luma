# XGraph Node Development Guide

## Adding a Node from Any Engine Module or Plugin

1. Define a `NodeDefinition` with a stable, namespaced `nodeTypeId` (e.g. `myplugin.category.my_action`), `displayName`, `category`, `iconId`, `kind`, `allowedContexts`, `inputPins`, `outputPins`, and `properties`.
2. Register it via `NodeRegistry::Default().RegisterNodeScoped(def, "MyPlugin")` so plugin unload automatically unregisters it via `RegistrationToken`.
3. Bind runtime execution via `NodeRegistry::Default().RegisterRuntimeBinding(nodeTypeId, fn, ImplementationStatus::RuntimeBound)`.
4. Never store mutable runtime state on `NodeDefinition`; store per-graph-instance state in `ctx.State().nodeState[node.nodeId]`.
5. If the node wraps a Unified Engine API function (`Luma::API::Registry()`), `RegisterEngineApiBindings` exposes it automatically under `xg.api.<ns>.<key>`.
6. To update the built-in 702-node catalog from `Luma_XGraph_Node_Registry.json`, run `python Scripts/GenerateXGraphCatalog.py`.

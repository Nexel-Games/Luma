# XGraph Missing Engine APIs

Nodes whose underlying Luma Engine subsystems do not yet exist are **registered** with full pin/property schemas and marked `ImplementationStatus::ApiPending` with explicit `missingDependencies`. `GraphValidator` emits warnings and `ExecutionContext` blocks execution with `XG_API_PENDING` rather than returning fabricated success values.

| Missing Dependency | Affected Node Categories / Families | Node Count |
|---|---|---|
| `LumeniteGI` | Lighting & Lumenite GI (GI/reflection controls) | 13 |
| `LumaNetworking` | Networking, replication, RPC, Network events | 21 |
| `LumaWater` | Water bodies and buoyancy | 11 |
| `LumaSequencer` | Cinematics and sequence playback | 9 |
| `LumaProceduralGen` | Procedural generation, biomes, splines | 11 |
| `LumaNavigation` | Navigation and paths | 8 |
| `LumaAI` | AI controllers, behavior, perception | 14 |
| `LumaVFX` | Luma VFX runtime particle control | 16 |
| `LumaSaveGame` | Save games, persistence, settings | 11 |
| `LumaScriptingBridge` | Live Lua / Python runtime VM bridges | 5 |
| **Total API-Pending** | | **119** |

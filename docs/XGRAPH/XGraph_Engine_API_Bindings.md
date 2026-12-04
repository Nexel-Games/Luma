# XGraph Engine API Bindings

XGraph integrates with Luma Engine's existing subsystems through `Luma::EngineAPI` (`Engine/API`) and direct module APIs:

| Subsystem | Binding Mechanism | Status |
|---|---|---|
| Unified Engine API (`Engine/API`) | `RegisterEngineApiBindings` (`xg.api.*`) | Runtime Bound |
| Scene & Entities (`Engine/Scene`) | `Luma::API::EntityApi`, `TransformApi` | Runtime Bound |
| CRXSH Physics (`Engine/CRXSH`) | `Luma::API::PhysicsApi` (`ApplyForce`, `ApplyImpulse`, `Raycast`, `LinearVelocity`) | Runtime Bound |
| Camera & Lighting | `Luma::API::CameraApi`, `LightingApi` | Runtime Bound |
| Animation Runtime | `Luma::API::AnimationApi` (`Play`, `Stop`) | Runtime Bound |
| Assets | `Luma::API::AssetApi::Resolve` | Runtime Bound |
| Math & Containers | `Luma::Math` (`Vec2/3/4`, `Quat`, `Mat4`, `MathUtils`) | Runtime Bound |

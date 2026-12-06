# Unified Engine API

The Unified Engine API (`Luma::EngineAPI`, headers under `Luma/API/`) is the single
gameplay-facing surface shared by C++ gameplay code, future Lua scripting, and the future
XGraph visual scripting system. Every language-specific binding calls the *same* authoritative
engine operation through this layer — there is never a second implementation of a gameplay
operation per language.

It wraps **existing** engine services (scene/ECS, transform, components, assets, animation,
camera, lighting, material, time, math, logging, events). It introduces no parallel scene,
asset, or logging systems, and it has **no dependency on any editor-only module**, so the
standalone game runtime can consume it.

```
C++ gameplay   Lua gameplay   XGraph nodes
       \            |            /
        \           |           /      language-specific bindings
         +----------+----------+
                    |
            Unified Engine API            <- this module
                    |
     Scene · ECS · Transform · Assets ·
     Animation · Rendering · Material ·
     Time · Events ...  (existing engine)
```

## Module structure

| Area | Header | Purpose |
|---|---|---|
| Umbrella | `Api.h` | Includes everything below. |
| Types | `Types.h` | `ApiType`, `ApiValue` (tagged value), `ColorValue`, `TransformValue`. |
| Results | `Result.h` | `Status`, `Error`, `Result<T>`, `VoidResult`. |
| Handles | `Handles.h` | `EntityHandle`, `ComponentHandle`, `SceneHandle`, `AssetHandle`. |
| Context | `Context.h` | `ApiContext`, `Environment`, `Permission`, `TimeState`, scene-id registry. |
| Registration | `Registration.h` | `FunctionId`, `ApiFunctionDesc`, `FunctionBuilder`, `ApiRegistry`, invocation. |
| Version | `Version.h` | `ApiVersion`, `IsCompatible`. |
| Domains | `Scene.h` `Entity.h` `Transform.h` `Component.h` `Asset.h` `Animation.h` `Camera.h` `Lighting.h` `MeshMaterial.h` `Time.h` `MathApi.h` `Logging.h` `Events.h` | One domain each, free functions in a sub-namespace. |

Each domain is independent; there is no monolithic API class.

## The value type system

`ApiValue` is a tagged union over: `Void, Bool, Int (i64), Float (f64), String, Vec2, Vec3,
Vec4, Mat4, Color, Transform, Entity, Component, Scene, Asset, Array`. Integers and unsigned/
enum/flag values share `Int`; a quaternion is representable as `Vec4`. Math and asset types
reuse the engine's own `Luma::Math` and `Luma::AssetId` — no competing types. Every kind is
representable by Lua and XGraph without exposing native memory. Numeric readers coerce
`Int<->Float`, and `AsVec3` accepts `Color`/`Vec4`.

## Runtime context

Every call runs against an `ApiContext`, which binds exactly one `Scene` and carries:

- **Environment** — `EditorAuthoring`, `PlayInEditor`, `Standalone`, `EditorOnly`. A gameplay
  call on a Play Mode scene cannot reach the authored editor scene: they are different contexts
  over different scenes, with different scene ids, so their handles never cross.
- **Permissions** — a capability bitmask (`ReadScene`, `CreateEntities`, `WriteComponents`,
  `ReadAssets`, `LoadAssets`, `Logging`, `Events`, …). A binding receives only what its
  environment allows.
- **Owning thread** — mutations must run on the context's owning (ECS/renderer) thread; an
  off-thread mutation is rejected with `WrongThread`.
- **TimeState** — frame timing supplied by the host loop (never fabricated).
- Optional services: asset registry, material library, job system, project, entity context.

There is no global "current world"; services are reached through the context.

## Handles

Handles are plain value types with no raw pointers, safe to copy and to pass to a script.

- `EntityHandle` = scene id + raw ECS entity bits (index + version). The version makes a
  recycled index resolve as **stale**, so an old handle never binds to an unrelated new entity.
  Resolution revalidates liveness and scene ownership on every use.
- `ComponentHandle` = owner `EntityHandle` + hashed component type id. It stores no pointer, so
  it stays safe after the component is removed, the entity destroyed, or the scene replaced;
  each is detected on resolve.
- `AssetHandle` = `AssetId`, resolved against the Asset Registry.
- `SceneHandle` = a per-live-scene id (unique within a process; released on scene destruction
  via `ReleaseScene`).

## Function registration, reflection and invocation

Each API function is described **once** via `FunctionBuilder` and registered in an `ApiRegistry`
with: a stable `FunctionId`, display name, namespace, category, description, typed parameters
(with defaults), return type, runtime/editor availability, thread requirement, required
permissions, deprecation info, and `since` version — plus a single callable.

- **Stable ids** — `FunctionId = FNV-1a("<ns>.<key>")`, derived from a stable *key*, not the
  display name, so relabelling a function does not invalidate serialized XGraph references.
  Registration detects id collisions.
- **One description** — the same registration drives C++ typed calls, future Lua binding
  generation, and future XGraph node generation (pins = parameters, categories, type validation).
- **Invocation** — `ApiRegistry::Invoke` validates: function exists, environment permits it,
  thread ownership, required permissions, argument arity, and parameter types (trailing defaults
  filled, `Int<->Float` coerced), then calls the real registered callable. The registered
  callable forwards to the exact same typed domain function the C++ API exposes, so the typed
  and metadata-driven paths are **equivalent by construction** (a test asserts this).

```cpp
Luma::Scene scene;
Luma::API::ApiContext ctx(scene, Luma::API::Environment::PlayInEditor);

// Typed:
auto e = Luma::API::SceneApi::CreateEntity(ctx, "Hero").Value();
Luma::API::TransformApi::SetWorldPosition(ctx, e, {0, 1, 0});

// Metadata-driven (identical effect):
std::vector<Luma::API::ApiValue> args = {Luma::API::ApiValue{"Hero"}};
auto r = Luma::API::Registry().Invoke("Scene", "CreateEntity", ctx, args);
```

## Error handling

No exceptions cross the API boundary. Every fallible call returns `Result<T>` / `VoidResult`
with a `Status` (`InvalidEntity`, `InvalidComponent`, `InvalidAsset`, `InvalidParameter`,
`InvalidContext`, `InvalidOperation`, `UnsupportedOperation`, `MissingDependency`,
`ResourceUnavailable`, `PermissionDenied`, `WrongThread`, `ExecutionFailure`, `NotFound`,
`AlreadyExists`) and a diagnostic message. Failures are never silently reported as success.

## Events

`EventApi::EventBus` is a language-independent event contract: subsystems `Register` an event
type (name + payload type), gameplay `Subscribe` (returning an RAII `Subscription` that
unsubscribes on destruction) and `Dispatch` by id. Subscriptions can be scoped to a scene and
released en masse on scene destruction (`ReleaseScene`) or shutdown (`Clear`). No fabricated
events exist; future systems (physics, input, …) register their real events here.

## Thread ownership

Pure functions (`Math`, time reads) are `Any`-thread. All ECS/component/renderer mutations are
`OwnerThread` and validated before executing. Background work uses the engine Job System (e.g.
`AssetApi::RequestAsync`); the API adds no scheduler of its own.

## Extension for future subsystems

A future system (CRXSH Physics, Input, Character Movement, Runtime Audio, Navigation,
Networking, Save Game, VFX, Water, …) exposes its capabilities by registering its real functions
into `Registry()` and its real events into `Bus()` — the same mechanism the built-ins use. No
empty/placeholder domain APIs are pre-created; a domain appears when its engine system exists.

## Binding integration contracts

- **C++** — call the typed domain functions directly, or `Registry().Invoke`.
- **Lua** (future) — generate one binding per `ApiFunctionDesc`: map `ApiType` to Lua values,
  marshal to `ApiValue`, call `Invoke`, translate `Status` to a Lua error. The registry already
  carries parameter names/types/defaults and execution restrictions.
- **XGraph** (future) — generate one node per `ApiFunctionDesc`: input pins = parameters (with
  defaults), output pin = return type, node category = `category`, execution restrictions =
  runtime/editor + thread. Nodes reference functions by the stable `FunctionId`.

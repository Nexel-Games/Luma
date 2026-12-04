# XGraph Type System

`TypeRegistry` (`Engine/XGraph/include/Luma/XGraph/Types/TypeRegistry.h`) provides centralized type descriptors, inheritance, pin colors, icon mapping, and type parsing:

- **Primitives**: `Bool`, `Byte`, `Int32`, `Int64`, `UInt64`, `Float`, `Double`, `Seconds`, `Degrees`, `Radians`, `Hz`, `String`, `Name`, `Text`, `Enum`.
- **Math** (reusing `Luma::Math` & `Luma::API`): `Vector2`, `Vector3`, `Vector4`, `Rotator`, `Quat`, `Transform`, `Mat4`, `Color`, `LinearColor`, `Bounds3`, `RandomStream`.
- **Object / Actor / Component Hierarchy**: `ObjectRef` → `ActorRef` → `PawnRef` → `CharacterRef`; `ObjectRef` → `ComponentRef` → `SceneComponentRef` → `PrimitiveComponentRef` → `MeshComponentRef` / `CameraComponentRef` / `LightComponentRef` / `PhysicsBodyRef`, etc.
- **Containers & Wildcards**: `Array<T>`, `Set<T>`, `Map<K,V>`, `Optional<T>`, `T`, `K`, `V`, `U`, `Number`, `Any`, `Dynamic`.
- **Special**: `Exec` (execution-only), `Pose` (animation pose graphs only).
- **Conversions**: `TypeConversion` (`TypeConversion.h`) handles lossless implicit widening and explicit conversions.

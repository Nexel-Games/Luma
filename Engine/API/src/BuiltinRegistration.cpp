#include <span>
#include <vector>

#include "Luma/API/Animation.h"
#include "Luma/API/Asset.h"
#include "Luma/API/Camera.h"
#include "Luma/API/Component.h"
#include "Luma/API/Entity.h"
#include "Luma/API/Lighting.h"
#include "Luma/API/Logging.h"
#include "Luma/API/MathApi.h"
#include "Luma/API/MeshMaterial.h"
#include "Luma/API/Registration.h"
#include "Luma/API/Scene.h"
#include "Luma/API/Time.h"
#include "Luma/API/Transform.h"

// Wraps the typed domain functions into metadata-driven registry entries. The
// registered callable forwards to the exact same typed function the C++ API
// exposes, so the typed and metadata-driven invocation paths are equivalent by
// construction (verified by the tests).

namespace Luma::API {
namespace {

using Args = std::span<const ApiValue>;

Result<ApiValue> FromVoid(VoidResult r) {
    if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
    return ApiValue{};
}

template <typename T>
Result<ApiValue> FromValue(Result<T> r) {
    if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
    return ApiValue{r.Value()};
}

ApiValue EntityArray(const std::vector<EntityHandle>& list) {
    ApiArray out;
    out.reserve(list.size());
    for (EntityHandle h : list) out.push_back(ApiValue{h});
    return ApiValue{std::move(out)};
}

bool Reg(ApiRegistry& registry, ApiFunctionDesc desc, usize& count) {
    if (registry.Register(std::move(desc))) {
        ++count;
        return true;
    }
    return false;
}

}  // namespace

usize RegisterBuiltinApi(ApiRegistry& registry) {
    usize n = 0;

    // ---- Scene ----
    Reg(registry,
        FunctionBuilder("Scene", "CreateEntity")
            .Description("Create a new entity with the given name.")
            .Param("name", ApiType::String)
            .Returns(ApiType::Entity)
            .Needs(Permission::CreateEntities)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SceneApi::CreateEntity(ctx, a[0].AsString()));
            })
            .Build(),
        n);
    Reg(registry,
        FunctionBuilder("Scene", "DestroyEntity")
            .Description("Destroy an entity.")
            .Param("entity", ApiType::Entity)
            .Needs(Permission::DestroyEntities)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SceneApi::DestroyEntity(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);
    Reg(registry,
        FunctionBuilder("Scene", "EntityCount")
            .Description("Number of entities in the scene.")
            .Returns(ApiType::Int)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) {
                return Result<ApiValue>(ApiValue{static_cast<i64>(SceneApi::EntityCount(ctx))});
            })
            .Build(),
        n);
    Reg(registry,
        FunctionBuilder("Scene", "FindByName")
            .Description("Every entity whose name matches.")
            .Param("name", ApiType::String)
            .Returns(ApiType::Array)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return Result<ApiValue>(EntityArray(SceneApi::FindByName(ctx, a[0].AsString())));
            })
            .Build(),
        n);
    Reg(registry,
        FunctionBuilder("Scene", "RootEntities")
            .Description("Root entities (no parent).")
            .Returns(ApiType::Array)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) {
                return Result<ApiValue>(EntityArray(SceneApi::RootEntities(ctx)));
            })
            .Build(),
        n);
    Reg(registry,
        FunctionBuilder("Scene", "InstantiatePrefab")
            .Description("Instantiate a prefab asset by path; returns its root entity.")
            .Param("prefabPath", ApiType::String)
            .Returns(ApiType::Entity)
            .Needs(Permission::CreateEntities)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SceneApi::InstantiatePrefab(ctx, a[0].AsString()));
            })
            .Build(),
        n);

    // ---- Entity ----
    Reg(registry,
        FunctionBuilder("Entity", "GetName")
            .Param("entity", ApiType::Entity).Returns(ApiType::String).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(EntityApi::GetName(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "SetName")
            .Param("entity", ApiType::Entity).Param("name", ApiType::String)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(EntityApi::SetName(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "Duplicate")
            .Param("entity", ApiType::Entity).Returns(ApiType::Entity)
            .Needs(Permission::CreateEntities)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(EntityApi::Duplicate(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "GetParent")
            .Param("entity", ApiType::Entity).Returns(ApiType::Entity).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(EntityApi::GetParent(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "SetParent")
            .Param("child", ApiType::Entity).Param("parent", ApiType::Entity)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(EntityApi::SetParent(ctx, a[0].AsEntity(), a[1].AsEntity()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "GetChildren")
            .Param("entity", ApiType::Entity).Returns(ApiType::Array).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return Result<ApiValue>(EntityArray(EntityApi::GetChildren(ctx, a[0].AsEntity())));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "HasComponent")
            .Param("entity", ApiType::Entity).Param("type", ApiType::String).Returns(ApiType::Bool).AnyThread()
            .Needs(Permission::ReadComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(EntityApi::HasComponent(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "SetActive")
            .Param("entity", ApiType::Entity).Param("active", ApiType::Bool)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(EntityApi::SetActive(ctx, a[0].AsEntity(), a[1].AsBool()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Entity", "IsActive")
            .Param("entity", ApiType::Entity).Returns(ApiType::Bool).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(EntityApi::IsActive(ctx, a[0].AsEntity())); })
            .Build(), n);

    // ---- Transform ----
    auto vec3Arg = [](const ApiValue& v) { return v.AsVec3(); };
    Reg(registry,
        FunctionBuilder("Transform", "GetWorldPosition")
            .Param("entity", ApiType::Entity).Returns(ApiType::Vec3).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(TransformApi::GetWorldPosition(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "SetWorldPosition")
            .Param("entity", ApiType::Entity).Param("position", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::SetWorldPosition(ctx, a[0].AsEntity(), vec3Arg(a[1])));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "Translate")
            .Param("entity", ApiType::Entity).Param("delta", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::Translate(ctx, a[0].AsEntity(), vec3Arg(a[1])));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "GetEulerAngles")
            .Param("entity", ApiType::Entity).Returns(ApiType::Vec3).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(TransformApi::GetEulerAngles(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "SetEulerAngles")
            .Param("entity", ApiType::Entity).Param("degrees", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::SetEulerAngles(ctx, a[0].AsEntity(), vec3Arg(a[1])));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "Rotate")
            .Param("entity", ApiType::Entity).Param("deltaDegrees", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::Rotate(ctx, a[0].AsEntity(), vec3Arg(a[1])));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "GetLocalScale")
            .Param("entity", ApiType::Entity).Returns(ApiType::Vec3).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(TransformApi::GetLocalScale(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "SetLocalScale")
            .Param("entity", ApiType::Entity).Param("scale", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::SetLocalScale(ctx, a[0].AsEntity(), vec3Arg(a[1])));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "Forward")
            .Param("entity", ApiType::Entity).Returns(ApiType::Vec3).AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(TransformApi::Forward(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Transform", "LookAt")
            .Param("entity", ApiType::Entity).Param("target", ApiType::Vec3)
            .ParamDefault("up", ApiType::Vec3, ApiValue{Math::Vec3{0, 1, 0}})
            .Needs(Permission::WriteComponents)
            .Invoke([vec3Arg](ApiContext& ctx, Args a) {
                return FromVoid(TransformApi::LookAt(ctx, a[0].AsEntity(), vec3Arg(a[1]), vec3Arg(a[2])));
            }).Build(), n);

    // ---- Component ----
    Reg(registry,
        FunctionBuilder("Component", "Has")
            .Param("entity", ApiType::Entity).Param("type", ApiType::String).Returns(ApiType::Bool).AnyThread()
            .Needs(Permission::ReadComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return Result<ApiValue>(ApiValue{ComponentApi::Has(ctx, a[0].AsEntity(), a[1].AsString())});
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Component", "Add")
            .Param("entity", ApiType::Entity).Param("type", ApiType::String)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(ComponentApi::Add(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Component", "Remove")
            .Param("entity", ApiType::Entity).Param("type", ApiType::String)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(ComponentApi::Remove(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Component", "Get")
            .Param("entity", ApiType::Entity).Param("type", ApiType::String).Returns(ApiType::Component).AnyThread()
            .Needs(Permission::ReadComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(ComponentApi::Get(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Component", "GetProperty")
            .Param("component", ApiType::Component).Param("property", ApiType::String).Returns(ApiType::Void).AnyThread()
            .Needs(Permission::ReadComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                if (!a[0].Has<ComponentHandle>())
                    return Result<ApiValue>::Fail(Status::InvalidParameter, "Expected a component handle");
                return ComponentApi::GetProperty(ctx, a[0].Get<ComponentHandle>(), a[1].AsString());
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Component", "SetProperty")
            .Param("component", ApiType::Component).Param("property", ApiType::String).Param("value", ApiType::Void)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                if (!a[0].Has<ComponentHandle>())
                    return Result<ApiValue>::Fail(Status::InvalidParameter, "Expected a component handle");
                return FromVoid(ComponentApi::SetProperty(ctx, a[0].Get<ComponentHandle>(), a[1].AsString(), a[2]));
            }).Build(), n);

    // ---- Asset ----
    Reg(registry,
        FunctionBuilder("Asset", "Resolve")
            .Param("path", ApiType::String).Returns(ApiType::Asset).AnyThread()
            .Needs(Permission::ReadAssets)
            .Invoke([](ApiContext& ctx, Args a) {
                Result<AssetHandle> r = AssetApi::Resolve(ctx, a[0].AsString());
                if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
                return Result<ApiValue>(ApiValue{r.Value().id});
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Asset", "GetType")
            .Param("asset", ApiType::Asset).Returns(ApiType::Int).AnyThread()
            .Needs(Permission::ReadAssets)
            .Invoke([](ApiContext& ctx, Args a) {
                Result<AssetType> r = AssetApi::GetType(ctx, AssetHandle{a[0].AsAsset()});
                if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
                return Result<ApiValue>(ApiValue{static_cast<i64>(r.Value())});
            }).Build(), n);

    // ---- Animation ----
    Reg(registry,
        FunctionBuilder("Animation", "Play")
            .Param("entity", ApiType::Entity).Param("clip", ApiType::String)
            .RuntimeOnly().Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(AnimationApi::Play(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Animation", "Stop")
            .Param("entity", ApiType::Entity).RuntimeOnly().Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) { return FromVoid(AnimationApi::Stop(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Animation", "SetSpeed")
            .Param("entity", ApiType::Entity).Param("speed", ApiType::Float).Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(AnimationApi::SetSpeed(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            }).Build(), n);

    // ---- Camera ----
    Reg(registry,
        FunctionBuilder("Camera", "GetFieldOfView")
            .Param("entity", ApiType::Entity).Returns(ApiType::Float).AnyThread().Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(CameraApi::GetFieldOfView(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Camera", "SetFieldOfView")
            .Param("entity", ApiType::Entity).Param("fovY", ApiType::Float).Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(CameraApi::SetFieldOfView(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            }).Build(), n);

    // ---- Lighting ----
    Reg(registry,
        FunctionBuilder("Lighting", "GetIntensity")
            .Param("entity", ApiType::Entity).Returns(ApiType::Float).AnyThread().Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(LightingApi::GetIntensity(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Lighting", "SetIntensity")
            .Param("entity", ApiType::Entity).Param("intensity", ApiType::Float).Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(LightingApi::SetIntensity(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Lighting", "SetColor")
            .Param("entity", ApiType::Entity).Param("color", ApiType::Vec3).Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(LightingApi::SetColor(ctx, a[0].AsEntity(), a[1].AsVec3()));
            }).Build(), n);

    // ---- Mesh ----
    Reg(registry,
        FunctionBuilder("Mesh", "GetMesh")
            .Param("entity", ApiType::Entity).Returns(ApiType::String).AnyThread().Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) { return FromValue(MeshApi::GetMesh(ctx, a[0].AsEntity())); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Mesh", "SetMesh")
            .Param("entity", ApiType::Entity).Param("meshPath", ApiType::String).Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(MeshApi::SetMesh(ctx, a[0].AsEntity(), a[1].AsString()));
            }).Build(), n);

    // ---- Time ----
    Reg(registry,
        FunctionBuilder("Time", "DeltaTime").Returns(ApiType::Float).AnyThread()
            .Invoke([](ApiContext& ctx, Args) { return Result<ApiValue>(ApiValue{TimeApi::DeltaTime(ctx)}); })
            .Build(), n);
    Reg(registry,
        FunctionBuilder("Time", "SetTimeScale").Param("scale", ApiType::Float).AnyThread()
            .Invoke([](ApiContext& ctx, Args a) { return FromVoid(TimeApi::SetTimeScale(ctx, a[0].AsFloat())); })
            .Build(), n);

    // ---- Math (pure; any thread, no permissions) ----
    Reg(registry,
        FunctionBuilder("Math", "Dot").Param("a", ApiType::Vec3).Param("b", ApiType::Vec3)
            .Returns(ApiType::Float).AnyThread()
            .Invoke([](ApiContext&, Args a) {
                return Result<ApiValue>(ApiValue{static_cast<f64>(MathApi::Dot(a[0].AsVec3(), a[1].AsVec3()))});
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Math", "Cross").Param("a", ApiType::Vec3).Param("b", ApiType::Vec3)
            .Returns(ApiType::Vec3).AnyThread()
            .Invoke([](ApiContext&, Args a) {
                return Result<ApiValue>(ApiValue{MathApi::Cross(a[0].AsVec3(), a[1].AsVec3())});
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Math", "Normalize").Param("v", ApiType::Vec3).Returns(ApiType::Vec3).AnyThread()
            .Invoke([](ApiContext&, Args a) {
                return Result<ApiValue>(ApiValue{MathApi::Normalize(a[0].AsVec3())});
            }).Build(), n);
    Reg(registry,
        FunctionBuilder("Math", "Distance").Param("a", ApiType::Vec3).Param("b", ApiType::Vec3)
            .Returns(ApiType::Float).AnyThread()
            .Invoke([](ApiContext&, Args a) {
                return Result<ApiValue>(ApiValue{static_cast<f64>(MathApi::Distance(a[0].AsVec3(), a[1].AsVec3()))});
            }).Build(), n);

    // ---- Logging ----
    Reg(registry,
        FunctionBuilder("Log", "Info").Param("message", ApiType::String).AnyThread().Needs(Permission::Logging)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(LogApi::Info(ctx, a[0].AsString()));
            }).Build(), n);

    return n;
}

}  // namespace Luma::API

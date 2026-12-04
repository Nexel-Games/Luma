#include "Luma/LumeX/API/LumeXApi.h"

#include <span>
#include <string>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::API::LumeXApi {
namespace {

using Args = std::span<const ApiValue>;

VoidResult RequireWrite(ApiContext& ctx) {
    if (VoidResult p = ctx.RequirePermission(Permission::WriteComponents); !p) return p;
    return ctx.RequireOwnerThread();
}

Result<ApiValue> FromVoid(VoidResult r) {
    if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
    return ApiValue{};
}

template <typename T>
Result<ApiValue> FromValue(Result<T> r) {
    if (!r) return Result<ApiValue>::Fail(r.GetError().status, r.GetError().message);
    return ApiValue{r.Value()};
}

LumeX::LumeXService* GetService(Scene& scene) {
    auto* sys = LumeX::ActiveLumeXSystem(scene);
    return sys ? sys->ServiceFor(scene) : nullptr;
}

const LumeX::LumeXService* GetServiceConst(const Scene& scene) {
    auto* sys = LumeX::ActiveLumeXSystem(const_cast<Scene&>(scene));
    return sys ? sys->ServiceFor(scene) : nullptr;
}

LumeX::InstanceHandle EnsureRuntimeHandle(Scene& scene, Entity e, LumeX::LumeXComponent& comp,
                                          LumeX::LumeXService& svc) {
    if (comp.runtimeHandle.IsValid()) return comp.runtimeHandle;
    LumeX::SpawnDesc desc;
    desc.systemAsset = LumeX::LumeXSystemAsset::MakeTemplate(
        comp.templatePreset.empty() ? std::string_view{"FX_Fire"}
                                    : std::string_view{comp.templatePreset});
    if (const auto* tr = scene.Registry().try_get<TransformComponent>(e)) {
        desc.worldPosition = tr->position;
        desc.worldRotationEuler = tr->rotationEuler;
        desc.worldScale = tr->scale;
    }
    desc.simulationTarget = comp.simulationTarget;
    desc.autoActivate = comp.autoActivate;
    desc.autoDestroy = comp.autoDestroy;
    desc.enablePooling = comp.enablePooling;
    desc.playbackRate = comp.playbackSpeed;
    desc.randomSeed = comp.randomSeed;
    LumeX::ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);
    comp.runtimeHandle = svc.CreateInstance(desc);
    return comp.runtimeHandle;
}

bool Reg(ApiRegistry& registry, ApiFunctionDesc desc, usize& count) {
    if (registry.Register(std::move(desc))) {
        ++count;
        return true;
    }
    return false;
}

}  // namespace

Result<EntityHandle> SpawnAtLocation(ApiContext& ctx, std::string_view templateOrAsset,
                                     Math::Vec3 position, bool autoActivate, bool autoDestroy) {
    if (VoidResult p = ctx.RequirePermission(Permission::CreateEntities); !p) {
        return Result<EntityHandle>::Fail(p.GetError().status, p.GetError().message);
    }
    if (VoidResult w = RequireWrite(ctx); !w) {
        return Result<EntityHandle>::Fail(w.GetError().status, w.GetError().message);
    }

    Scene& scene = ctx.GetScene();
    Entity e = scene.CreateEntity("LumeXEffect");
    auto& tr = scene.Registry().get_or_emplace<TransformComponent>(e);
    tr.position = position;

    auto& comp = scene.Registry().emplace<LumeX::LumeXComponent>(e);
    comp.templatePreset = std::string(templateOrAsset);
    comp.systemAsset = std::string(templateOrAsset);
    comp.autoActivate = autoActivate;
    comp.autoDestroy = autoDestroy;

    if (auto* svc = GetService(scene)) {
        EnsureRuntimeHandle(scene, e, comp, *svc);
    }
    return ctx.Handle(e);
}

VoidResult Activate(ApiContext& ctx, EntityHandle entity, bool reset) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->Activate(h, reset);
    return VoidResult{};
}

VoidResult Deactivate(ApiContext& ctx, EntityHandle entity, bool immediate) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    if (comp->runtimeHandle.IsValid()) svc->Deactivate(comp->runtimeHandle, immediate);
    return VoidResult{};
}

VoidResult Pause(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    if (comp->runtimeHandle.IsValid()) svc->Pause(comp->runtimeHandle);
    return VoidResult{};
}

VoidResult Resume(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    if (comp->runtimeHandle.IsValid()) svc->Resume(comp->runtimeHandle);
    return VoidResult{};
}

VoidResult Reset(ApiContext& ctx, EntityHandle entity) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    if (comp->runtimeHandle.IsValid()) svc->Reset(comp->runtimeHandle);
    return VoidResult{};
}

VoidResult SetSpawnRate(ApiContext& ctx, EntityHandle entity, u32 emitterIndex, f32 rate) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->SetEmitterSpawnRate(h, emitterIndex, rate);
    return VoidResult{};
}

VoidResult TriggerBurst(ApiContext& ctx, EntityHandle entity, u32 emitterIndex, u32 count) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->TriggerBurst(h, emitterIndex, count);
    return VoidResult{};
}

VoidResult SetFloatParameter(ApiContext& ctx, EntityHandle entity, std::string_view name, f32 value) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->SetParameter(h, std::string(name), Luma::LumeX::ParameterValue{value});
    return VoidResult{};
}

VoidResult SetVec3Parameter(ApiContext& ctx, EntityHandle entity, std::string_view name, Math::Vec3 value) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->SetParameter(h, std::string(name), Luma::LumeX::ParameterValue{value});
    return VoidResult{};
}

VoidResult SetColorParameter(ApiContext& ctx, EntityHandle entity, std::string_view name, Math::Vec4 color) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Entity does not resolve");
    auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return VoidResult::Fail(Status::InvalidComponent, "No LumeXComponent");
    auto* svc = GetService(ctx.GetScene());
    if (!svc) return VoidResult::Fail(Status::ResourceUnavailable, "No active LumeXSystem");
    auto h = EnsureRuntimeHandle(ctx.GetScene(), e, *comp, *svc);
    svc->SetParameter(h, std::string(name), Luma::LumeX::ParameterValue{color});
    return VoidResult{};
}

Result<u32> GetActiveParticleCount(const ApiContext& ctx, EntityHandle entity) {
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return Result<u32>::Fail(Status::InvalidEntity, "Entity does not resolve");
    const auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return Result<u32>::Fail(Status::InvalidComponent, "No LumeXComponent");
    if (const auto* svc = GetServiceConst(ctx.GetScene()); svc && comp->runtimeHandle.IsValid()) {
        return svc->GetActiveParticleCount(comp->runtimeHandle);
    }
    return comp->activeParticles;
}

Result<bool> IsActive(const ApiContext& ctx, EntityHandle entity) {
    Entity e = ctx.Resolve(entity);
    if (e == kNullEntity) return Result<bool>::Fail(Status::InvalidEntity, "Entity does not resolve");
    const auto* comp = ctx.GetScene().Registry().try_get<LumeX::LumeXComponent>(e);
    if (!comp) return Result<bool>::Fail(Status::InvalidComponent, "No LumeXComponent");
    if (const auto* svc = GetServiceConst(ctx.GetScene()); svc && comp->runtimeHandle.IsValid()) {
        return svc->GetState(comp->runtimeHandle) == LumeX::InstanceState::Running;
    }
    return false;
}

usize RegisterLumeXApi(ApiRegistry& registry) {
    if (registry.Find("LumeX", "SpawnAtLocation") != nullptr) return 0;
    usize n = 0;

    Reg(registry,
        FunctionBuilder("LumeX", "SpawnAtLocation")
            .Description("Spawn a LumeX particle system at a world position.")
            .Param("templateOrAsset", ApiType::String)
            .Param("position", ApiType::Vec3)
            .ParamDefault("autoActivate", ApiType::Bool, ApiValue{true})
            .ParamDefault("autoDestroy", ApiType::Bool, ApiValue{false})
            .Returns(ApiType::Entity)
            .Needs(Permission::CreateEntities)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SpawnAtLocation(ctx, a[0].AsString(), a[1].AsVec3(),
                                                 a[2].AsBool(), a[3].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "Activate")
            .Description("Activate a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .ParamDefault("reset", ApiType::Bool, ApiValue{false})
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(Activate(ctx, a[0].AsEntity(), a[1].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "Deactivate")
            .Description("Deactivate a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .ParamDefault("immediate", ApiType::Bool, ApiValue{false})
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(Deactivate(ctx, a[0].AsEntity(), a[1].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "Pause")
            .Description("Pause a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(Pause(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "Resume")
            .Description("Resume a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(Resume(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "Reset")
            .Description("Reset a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(Reset(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "SetSpawnRate")
            .Description("Set the spawn rate of a LumeX emitter.")
            .Param("entity", ApiType::Entity)
            .Param("emitterIndex", ApiType::Int)
            .Param("rate", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetSpawnRate(ctx, a[0].AsEntity(),
                                             static_cast<u32>(a[1].AsInt()),
                                             static_cast<f32>(a[2].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "TriggerBurst")
            .Description("Trigger a particle burst on a LumeX emitter.")
            .Param("entity", ApiType::Entity)
            .Param("emitterIndex", ApiType::Int)
            .Param("count", ApiType::Int)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(TriggerBurst(ctx, a[0].AsEntity(),
                                             static_cast<u32>(a[1].AsInt()),
                                             static_cast<u32>(a[2].AsInt())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "SetFloatParameter")
            .Description("Set a float parameter override on a LumeX effect.")
            .Param("entity", ApiType::Entity)
            .Param("name", ApiType::String)
            .Param("value", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetFloatParameter(ctx, a[0].AsEntity(), a[1].AsString(),
                                                  static_cast<f32>(a[2].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "SetVec3Parameter")
            .Description("Set a Vec3 parameter override on a LumeX effect.")
            .Param("entity", ApiType::Entity)
            .Param("name", ApiType::String)
            .Param("value", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetVec3Parameter(ctx, a[0].AsEntity(), a[1].AsString(),
                                                 a[2].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "SetColorParameter")
            .Description("Set a Vec4 color parameter override on a LumeX effect.")
            .Param("entity", ApiType::Entity)
            .Param("name", ApiType::String)
            .Param("color", ApiType::Vec4)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                const Math::Vec4 c = a[2].Has<Math::Vec4>() ? a[2].Get<Math::Vec4>() : Math::Vec4{};
                return FromVoid(SetColorParameter(ctx, a[0].AsEntity(), a[1].AsString(), c));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "GetActiveParticleCount")
            .Description("Get active particle count for a LumeX effect entity.")
            .Param("entity", ApiType::Entity)
            .Returns(ApiType::Int)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(GetActiveParticleCount(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("LumeX", "IsActive")
            .Description("Return true if a LumeX effect entity is currently active.")
            .Param("entity", ApiType::Entity)
            .Returns(ApiType::Bool)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(IsActive(ctx, a[0].AsEntity()));
            })
            .Build(),
        n);

    return n;
}

}  // namespace Luma::API::LumeXApi

#include "Luma/Waterscape/API/WaterscapeApi.h"

#include <span>

#include "Luma/Waterscape/System/WaterscapeSystem.h"

namespace Luma::API::WaterscapeApi {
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

bool Reg(ApiRegistry& registry, ApiFunctionDesc desc, usize& count) {
    if (registry.Register(std::move(desc))) {
        ++count;
        return true;
    }
    return false;
}

}  // namespace

Result<EntityHandle> FindWaterBody(const ApiContext& ctx, Math::Vec3 point, std::string_view kindFilter) {
    Entity e = Luma::Waterscape::WaterscapeSystem::FindWaterBody(ctx.GetScene(), point, kindFilter);
    return ctx.Handle(e);
}

Result<f32> SampleWaterHeight(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point) {
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return Result<f32>::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    return Luma::Waterscape::WaterscapeSystem::SampleWaterHeight(
        ctx.GetScene(), e, point, ctx.Time().elapsedTime);
}

Result<Math::Vec3> SampleWaterNormal(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point) {
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return Result<Math::Vec3>::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    return Luma::Waterscape::WaterscapeSystem::SampleWaterNormal(
        ctx.GetScene(), e, point, ctx.Time().elapsedTime);
}

Result<Math::Vec3> SampleWaterFlow(const ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point, f32 depth) {
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return Result<Math::Vec3>::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    return Luma::Waterscape::WaterscapeSystem::SampleWaterFlow(
        ctx.GetScene(), e, point, depth, ctx.Time().elapsedTime);
}

Result<bool> IsUnderwater(const ApiContext& ctx, Math::Vec3 point, bool includeCrests) {
    return Luma::Waterscape::WaterscapeSystem::IsUnderwater(
        ctx.GetScene(), point, nullptr, includeCrests, ctx.Time().elapsedTime);
}

Result<bool> IsPointExcluded(const ApiContext& ctx, Math::Vec3 point) {
    return Luma::Waterscape::WaterscapeSystem::IsPointExcluded(ctx.GetScene(), point);
}

VoidResult SetWaterLevel(ApiContext& ctx, EntityHandle waterBody, f32 level) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    if (!Luma::Waterscape::WaterscapeSystem::SetWaterLevel(ctx.GetScene(), e, level)) {
        return VoidResult::Fail(Status::InvalidComponent, "No WaterBodyComponent");
    }
    return VoidResult{};
}

VoidResult SetWaterFlowSpeed(ApiContext& ctx, EntityHandle waterBody, f32 speed) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    if (!Luma::Waterscape::WaterscapeSystem::SetWaterFlowSpeed(ctx.GetScene(), e, speed)) {
        return VoidResult::Fail(Status::InvalidComponent, "No WaterBodyComponent");
    }
    return VoidResult{};
}

VoidResult SetWaveIntensity(ApiContext& ctx, EntityHandle waterBody, f32 intensity) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    if (!Luma::Waterscape::WaterscapeSystem::SetWaveIntensity(ctx.GetScene(), e, intensity)) {
        return VoidResult::Fail(Status::InvalidComponent, "No WaterBodyComponent");
    }
    return VoidResult{};
}

VoidResult AddWaterDisturbance(ApiContext& ctx, EntityHandle waterBody, Math::Vec3 point,
                               f32 strength, f32 radius) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Entity e = ctx.Resolve(waterBody);
    if (e == kNullEntity) return VoidResult::Fail(Status::InvalidEntity, "Water body entity does not resolve");
    auto* sys = Luma::Waterscape::ActiveWaterscapeSystem(ctx.GetScene());
    if (!sys) return VoidResult::Fail(Status::ResourceUnavailable, "No active WaterscapeSystem");
    sys->AddWaterDisturbance(ctx.GetScene(), e, point, strength, radius);
    return VoidResult{};
}

usize RegisterWaterscapeApi(ApiRegistry& registry) {
    if (registry.Find("Waterscape", "FindWaterBody") != nullptr) return 0;
    usize n = 0;

    Reg(registry,
        FunctionBuilder("Waterscape", "FindWaterBody")
            .Description("Find the water body containing a world point.")
            .Param("point", ApiType::Vec3)
            .ParamDefault("kindFilter", ApiType::String, ApiValue{"Any"})
            .Returns(ApiType::Entity)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(FindWaterBody(ctx, a[0].AsVec3(), a[1].AsString()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SampleWaterHeight")
            .Description("Sample water surface height at a world point.")
            .Param("waterBody", ApiType::Entity)
            .Param("point", ApiType::Vec3)
            .Returns(ApiType::Float)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SampleWaterHeight(ctx, a[0].AsEntity(), a[1].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SampleWaterNormal")
            .Description("Sample water surface normal at a world point.")
            .Param("waterBody", ApiType::Entity)
            .Param("point", ApiType::Vec3)
            .Returns(ApiType::Vec3)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SampleWaterNormal(ctx, a[0].AsEntity(), a[1].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SampleWaterFlow")
            .Description("Sample water flow velocity vector at a world point.")
            .Param("waterBody", ApiType::Entity)
            .Param("point", ApiType::Vec3)
            .ParamDefault("depth", ApiType::Float, ApiValue{0.0})
            .Returns(ApiType::Vec3)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SampleWaterFlow(ctx, a[0].AsEntity(), a[1].AsVec3(),
                                                 static_cast<f32>(a[2].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "IsUnderwater")
            .Description("Return true if a world point is below a water surface.")
            .Param("point", ApiType::Vec3)
            .ParamDefault("includeCrests", ApiType::Bool, ApiValue{true})
            .Returns(ApiType::Bool)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(IsUnderwater(ctx, a[0].AsVec3(), a[1].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "IsPointExcluded")
            .Description("Return true if a world point lies inside a water exclusion volume.")
            .Param("point", ApiType::Vec3)
            .Returns(ApiType::Bool)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(IsPointExcluded(ctx, a[0].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SetWaterLevel")
            .Description("Set the surface level of a water body.")
            .Param("waterBody", ApiType::Entity)
            .Param("level", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetWaterLevel(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SetWaterFlowSpeed")
            .Description("Set the flow speed of a water body.")
            .Param("waterBody", ApiType::Entity)
            .Param("speed", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetWaterFlowSpeed(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "SetWaveIntensity")
            .Description("Set the wave intensity of a water body.")
            .Param("waterBody", ApiType::Entity)
            .Param("intensity", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetWaveIntensity(ctx, a[0].AsEntity(), static_cast<f32>(a[1].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Waterscape", "AddWaterDisturbance")
            .Description("Add a ripple disturbance to a water body.")
            .Param("waterBody", ApiType::Entity)
            .Param("point", ApiType::Vec3)
            .Param("strength", ApiType::Float)
            .ParamDefault("radius", ApiType::Float, ApiValue{2.0})
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(AddWaterDisturbance(ctx, a[0].AsEntity(), a[1].AsVec3(),
                                                    static_cast<f32>(a[2].AsFloat()),
                                                    static_cast<f32>(a[3].AsFloat())));
            })
            .Build(),
        n);

    return n;
}

}  // namespace Luma::API::WaterscapeApi

#include "Luma/Lumenite/API/LumeniteApi.h"

#include <span>

#include "Luma/Lumenite/System/LumeniteSystem.h"

namespace Luma::API::LumeniteApi {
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

Result<bool> IsGIEnabled(const ApiContext& ctx) {
    return Luma::Lumenite::LumeniteSystem::IsGIEnabled(ctx.GetScene());
}

VoidResult SetGIEnabled(ApiContext& ctx, bool enabled) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::SetGIEnabled(ctx.GetScene(), enabled);
    return VoidResult{};
}

Result<bool> IsReflectionsEnabled(const ApiContext& ctx) {
    return Luma::Lumenite::LumeniteSystem::IsReflectionsEnabled(ctx.GetScene());
}

VoidResult SetReflectionsEnabled(ApiContext& ctx, bool enabled) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::SetReflectionsEnabled(ctx.GetScene(), enabled);
    return VoidResult{};
}

Result<i32> GetQuality(const ApiContext& ctx) {
    return static_cast<i32>(Luma::Lumenite::LumeniteSystem::GetQuality(ctx.GetScene()));
}

VoidResult SetQuality(ApiContext& ctx, i32 quality) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::SetQuality(
        ctx.GetScene(), static_cast<Luma::Lumenite::LumeniteQuality>(quality));
    return VoidResult{};
}

VoidResult SetIndirectLightingIntensity(ApiContext& ctx, f32 intensity) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::SetIndirectLightingIntensity(ctx.GetScene(), intensity);
    return VoidResult{};
}

VoidResult SetDebugMode(ApiContext& ctx, i32 debugMode) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::SetDebugMode(
        ctx.GetScene(), static_cast<Luma::Lumenite::LumeniteDebugMode>(debugMode));
    return VoidResult{};
}

VoidResult InvalidateRegion(ApiContext& ctx, Math::Vec3 minBounds, Math::Vec3 maxBounds) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::InvalidateRegion(ctx.GetScene(), minBounds, maxBounds);
    return VoidResult{};
}

VoidResult InvalidateAll(ApiContext& ctx) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::InvalidateAll(ctx.GetScene());
    return VoidResult{};
}

VoidResult RequestRefresh(ApiContext& ctx, f32 budgetHint) {
    if (VoidResult w = RequireWrite(ctx); !w) return w;
    Luma::Lumenite::LumeniteSystem::RequestRefresh(ctx.GetScene(), budgetHint);
    return VoidResult{};
}

Result<Math::Vec3> SampleIrradiance(const ApiContext& ctx, Math::Vec3 worldPos, Math::Vec3 normal) {
    return Luma::Lumenite::LumeniteSystem::SampleIrradiance(ctx.GetScene(), worldPos, normal);
}

Result<u32> GetActiveProbeCount(const ApiContext& ctx) {
    const auto diag = Luma::Lumenite::LumeniteSystem::GetDiagnostics(ctx.GetScene());
    return diag.activeProbes;
}

usize RegisterLumeniteApi(ApiRegistry& registry) {
    if (registry.Find("Lumenite", "IsGIEnabled") != nullptr) return 0;
    usize n = 0;

    Reg(registry,
        FunctionBuilder("Lumenite", "IsGIEnabled")
            .Description("Return true if Lumenite dynamic global illumination is enabled.")
            .Returns(ApiType::Bool)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) { return FromValue(IsGIEnabled(ctx)); })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SetGIEnabled")
            .Description("Enable or disable Lumenite global illumination.")
            .Param("enabled", ApiType::Bool)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetGIEnabled(ctx, a[0].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "IsReflectionsEnabled")
            .Description("Return true if Lumenite reflections are enabled.")
            .Returns(ApiType::Bool)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) { return FromValue(IsReflectionsEnabled(ctx)); })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SetReflectionsEnabled")
            .Description("Enable or disable Lumenite reflections.")
            .Param("enabled", ApiType::Bool)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetReflectionsEnabled(ctx, a[0].AsBool()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "GetQuality")
            .Description("Get the current Lumenite quality level index.")
            .Returns(ApiType::Int)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) { return FromValue(GetQuality(ctx)); })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SetQuality")
            .Description("Set the Lumenite quality level index.")
            .Param("quality", ApiType::Int)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetQuality(ctx, static_cast<i32>(a[0].AsInt())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SetIndirectLightingIntensity")
            .Description("Set Lumenite indirect lighting intensity multiplier.")
            .Param("intensity", ApiType::Float)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetIndirectLightingIntensity(ctx, static_cast<f32>(a[0].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SetDebugMode")
            .Description("Set the Lumenite debug visualization mode.")
            .Param("debugMode", ApiType::Int)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(SetDebugMode(ctx, static_cast<i32>(a[0].AsInt())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "InvalidateRegion")
            .Description("Invalidate cached Lumenite GI probes inside an AABB.")
            .Param("minBounds", ApiType::Vec3)
            .Param("maxBounds", ApiType::Vec3)
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(InvalidateRegion(ctx, a[0].AsVec3(), a[1].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "InvalidateAll")
            .Description("Invalidate all cached Lumenite GI lighting.")
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args) { return FromVoid(InvalidateAll(ctx)); })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "RequestRefresh")
            .Description("Request an immediate Lumenite GI lighting refresh.")
            .ParamDefault("budgetHint", ApiType::Float, ApiValue{1.0})
            .Needs(Permission::WriteComponents)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromVoid(RequestRefresh(ctx, static_cast<f32>(a[0].AsFloat())));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "SampleIrradiance")
            .Description("Sample trilinearly interpolated Lumenite indirect irradiance.")
            .Param("worldPos", ApiType::Vec3)
            .ParamDefault("normal", ApiType::Vec3, ApiValue{Math::Vec3{0.0f, 1.0f, 0.0f}})
            .Returns(ApiType::Vec3)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args a) {
                return FromValue(SampleIrradiance(ctx, a[0].AsVec3(), a[1].AsVec3()));
            })
            .Build(),
        n);

    Reg(registry,
        FunctionBuilder("Lumenite", "GetActiveProbeCount")
            .Description("Return the number of active Lumenite GI probes.")
            .Returns(ApiType::Int)
            .AnyThread()
            .Needs(Permission::ReadScene)
            .Invoke([](ApiContext& ctx, Args) { return FromValue(GetActiveProbeCount(ctx)); })
            .Build(),
        n);

    return n;
}

}  // namespace Luma::API::LumeniteApi

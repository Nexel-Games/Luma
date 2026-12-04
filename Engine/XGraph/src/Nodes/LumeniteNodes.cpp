#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "Luma/Lumenite/Components/LumeniteComponents.h"
#include "Luma/Lumenite/System/LumeniteSystem.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"

namespace Luma::XGraph {

namespace {
using Inputs = std::unordered_map<std::string, RuntimeValue>;
using Outputs = std::unordered_map<std::string, RuntimeValue>;

RuntimeValue GetIn(const Inputs& in, std::string_view key, RuntimeValue fallback = {}) {
    auto it = in.find(std::string(key));
    return it != in.end() ? it->second : std::move(fallback);
}

NodeExecutionResult Ok(std::string next = "Then") {
    return {true, std::move(next), false, {}};
}

Entity ResolveTargetEntity(ExecutionContext& ctx, const Inputs& in, std::string_view key) {
    auto h = GetIn(in, key).AsEntity();
    if (!h.IsNull()) return static_cast<Entity>(h.entity);
    if (!ctx.OwnerEntity().IsNull()) return static_cast<Entity>(ctx.OwnerEntity().entity);
    return kNullEntity;
}

template <typename Comp>
Entity FindFirstWith(Scene& scene) {
    auto v = scene.Registry().view<Comp>();
    for (Entity e : v) return e;
    return kNullEntity;
}

Math::Vec3 KelvinToLinearRGB(f32 kelvin) {
    const f32 temp = std::clamp(kelvin, 1000.0f, 40000.0f) / 100.0f;
    f32 r = 255.0f, g = 255.0f, b = 255.0f;
    if (temp <= 66.0f) {
        r = 255.0f;
        g = std::clamp(99.4708025861f * std::log(temp) - 161.1195681661f, 0.0f, 255.0f);
        b = (temp <= 19.0f)
                ? 0.0f
                : std::clamp(138.5177312231f * std::log(temp - 10.0f) - 305.0447927307f, 0.0f, 255.0f);
    } else {
        r = std::clamp(329.698727446f * std::pow(temp - 60.0f, -0.1332047592f), 0.0f, 255.0f);
        g = std::clamp(288.1221695283f * std::pow(temp - 60.0f, -0.0755148492f), 0.0f, 255.0f);
        b = 255.0f;
    }
    return {std::pow(r / 255.0f, 2.2f), std::pow(g / 255.0f, 2.2f), std::pow(b / 255.0f, 2.2f)};
}

Lumenite::LumeniteQuality ParseQualityTier(const RuntimeValue& val) {
    const std::string s = val.AsString("");
    if (s == "Low" || s == "0") return Lumenite::LumeniteQuality::Low;
    if (s == "Medium" || s == "1") return Lumenite::LumeniteQuality::Medium;
    if (s == "High" || s == "2") return Lumenite::LumeniteQuality::High;
    if (s == "Epic" || s == "3") return Lumenite::LumeniteQuality::Epic;
    if (s == "Cinematic" || s == "4") return Lumenite::LumeniteQuality::Cinematic;
    const i64 idx = val.AsInt(2);
    return static_cast<Lumenite::LumeniteQuality>(std::clamp<i64>(idx, 0, 4));
}

}  // namespace

void RegisterLumeniteBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // 1. Set Light Intensity
    bind("xg.lighting_and_lumenite_gi.set_light_intensity",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveTargetEntity(ctx, in, "Light");
             if (scene && !scene->Registry().valid(e)) e = FindFirstWith<LightComponent>(*scene);
             auto* lc = (scene && scene->Registry().valid(e)) ? scene->Registry().try_get<LightComponent>(e) : nullptr;
             if (!lc) { out["Applied"] = RuntimeValue(false); return Ok(); }
             f32 val = static_cast<f32>(GetIn(in, "Value").AsFloat(lc->intensity));
             const bool clampPos = node.GetProperty("clamppositive") ? node.GetProperty("clamppositive")->AsBool(true) : true;
             if (clampPos) val = std::max(0.0f, val);
             lc->intensity = val;
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 2. Set Light Color
    bind("xg.lighting_and_lumenite_gi.set_light_color",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveTargetEntity(ctx, in, "Light");
             if (scene && !scene->Registry().valid(e)) e = FindFirstWith<LightComponent>(*scene);
             auto* lc = (scene && scene->Registry().valid(e)) ? scene->Registry().try_get<LightComponent>(e) : nullptr;
             if (!lc) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const Math::Vec4 c = GetIn(in, "Color").AsVec4({1.0f, 1.0f, 1.0f, 1.0f});
             lc->color = {std::max(0.0f, c.x), std::max(0.0f, c.y), std::max(0.0f, c.z)};
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 3. Set Light Temperature
    bind("xg.lighting_and_lumenite_gi.set_light_temperature",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveTargetEntity(ctx, in, "Light");
             if (scene && !scene->Registry().valid(e)) e = FindFirstWith<LightComponent>(*scene);
             auto* lc = (scene && scene->Registry().valid(e)) ? scene->Registry().try_get<LightComponent>(e) : nullptr;
             if (!lc) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const f64 defK = node.GetProperty("kelvin") ? node.GetProperty("kelvin")->AsFloat(6500.0) : 6500.0;
             const f32 kelvin = static_cast<f32>(GetIn(in, "Kelvin", RuntimeValue(defK)).AsFloat(defK));
             lc->color = KelvinToLinearRGB(kelvin);
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 4. Set Light Radius
    bind("xg.lighting_and_lumenite_gi.set_light_radius",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveTargetEntity(ctx, in, "Light");
             if (scene && !scene->Registry().valid(e)) e = FindFirstWith<LightComponent>(*scene);
             auto* lc = (scene && scene->Registry().valid(e)) ? scene->Registry().try_get<LightComponent>(e) : nullptr;
             if (!lc) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const f32 r = std::max(0.01f, static_cast<f32>(GetIn(in, "Radius").AsFloat(lc->attenuationRadius)));
             lc->attenuationRadius = r;
             lc->range = r;
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 5. Set Light Cast Shadows
    bind("xg.lighting_and_lumenite_gi.set_light_cast_shadows",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveTargetEntity(ctx, in, "Light");
             if (scene && !scene->Registry().valid(e)) e = FindFirstWith<LightComponent>(*scene);
             auto* lc = (scene && scene->Registry().valid(e)) ? scene->Registry().try_get<LightComponent>(e) : nullptr;
             if (!lc) { out["Applied"] = RuntimeValue(false); return Ok(); }
             lc->castShadows = GetIn(in, "Enabled").AsBool(true);
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 6. Set Skylight Intensity
    bind("xg.lighting_and_lumenite_gi.set_skylight_intensity",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Applied"] = RuntimeValue(false); return Ok(); }
             Entity e = ResolveTargetEntity(ctx, in, "Skylight");
             if (!scene->Registry().valid(e) || !scene->Registry().all_of<EnvironmentComponent>(e)) {
                 e = FindFirstWith<EnvironmentComponent>(*scene);
             }
             auto* env = scene->Registry().valid(e) ? scene->Registry().try_get<EnvironmentComponent>(e) : nullptr;
             if (!env) { out["Applied"] = RuntimeValue(false); return Ok(); }
             env->iblIntensity = std::max(0.0f, static_cast<f32>(GetIn(in, "Intensity").AsFloat(env->iblIntensity)));
             Lumenite::LumeniteSystem::InvalidateAll(*scene);
             out["Applied"] = RuntimeValue(true);
             return Ok();
         });

    // 7. Recapture Skylight
    bind("xg.lighting_and_lumenite_gi.recapture_skylight",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Queued"] = RuntimeValue(false); return Ok(); }
             const bool ok = Lumenite::LumeniteSystem::RequestRefresh(*scene, 1.0f);
             out["Queued"] = RuntimeValue(ok);
             return Ok();
         });

    // 8. Set Exposure Compensation
    bind("xg.lighting_and_lumenite_gi.set_exposure_compensation",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const f32 ev = static_cast<f32>(GetIn(in, "EV").AsFloat(0.0));
             bool applied = false;
             for (Entity e : scene->Registry().view<PostProcessComponent>()) {
                 scene->Registry().get<PostProcessComponent>(e).exposure = ev;
                 applied = true;
             }
             if (!applied) {
                 for (Entity e : scene->Registry().view<EnvironmentComponent>()) {
                     scene->Registry().get<EnvironmentComponent>(e).exposure = ev;
                     applied = true;
                 }
             }
             out["Applied"] = RuntimeValue(applied);
             return Ok();
         });

    // 9. Set Lumenite Quality
    bind("xg.lighting_and_lumenite_gi.set_lumenite_quality",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const auto q = ParseQualityTier(GetIn(in, "Tier", RuntimeValue(std::string("High"))));
             out["Applied"] = RuntimeValue(Lumenite::LumeniteSystem::SetQuality(*scene, q));
             return Ok();
         });

    // 10. Enable Lumenite GI
    bind("xg.lighting_and_lumenite_gi.enable_lumenite_gi",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const bool enabled = GetIn(in, "Enabled", RuntimeValue(true)).AsBool(true);
             out["Applied"] = RuntimeValue(Lumenite::LumeniteSystem::SetGIEnabled(*scene, enabled));
             return Ok();
         });

    // 11. Enable Lumenite Reflections
    bind("xg.lighting_and_lumenite_gi.enable_lumenite_reflections",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Applied"] = RuntimeValue(false); return Ok(); }
             const bool enabled = GetIn(in, "Enabled", RuntimeValue(true)).AsBool(true);
             out["Applied"] = RuntimeValue(Lumenite::LumeniteSystem::SetReflectionsEnabled(*scene, enabled));
             return Ok();
         });

    // 12. Invalidate GI Region
    bind("xg.lighting_and_lumenite_gi.invalidate_gi_region",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) { out["Queued"] = RuntimeValue(false); return Ok(); }
             const Math::Vec3 center = GetIn(in, "Bounds").AsVec3({0.0f, 0.0f, 0.0f});
             const f32 budget = node.GetProperty("budgethint")
                                    ? static_cast<f32>(node.GetProperty("budgethint")->AsFloat(1.0))
                                    : 1.0f;
             Lumenite::LumeniteSystem::InvalidateRegion(
                 *scene, center - Math::Vec3{10.0f, 10.0f, 10.0f},
                 center + Math::Vec3{10.0f, 10.0f, 10.0f});
             Lumenite::LumeniteSystem::RequestRefresh(*scene, budget);
             out["Queued"] = RuntimeValue(true);
             return Ok();
         });

    // 13. Get Lighting Quality
    bind("xg.lighting_and_lumenite_gi.get_lighting_quality",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
             Scene* scene = ctx.GetScene();
             if (!scene) {
                 out["Tier"] = RuntimeValue(std::string("High"));
                 out["GI"] = RuntimeValue(std::string("Disabled"));
                 return Ok("");
             }
             const auto diag = Lumenite::LumeniteSystem::GetDiagnostics(*scene);
             const auto q = Lumenite::LumeniteSystem::GetQuality(*scene);
             out["Tier"] = RuntimeValue(std::string(Lumenite::ToString(q)));
             out["GI"] = RuntimeValue(std::string(Lumenite::ToString(diag.activeBackend)));
             return Ok("");
         });
}

}  // namespace Luma::XGraph

#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include "Luma/Scene/Scene.h"
#include "Luma/Waterscape/Components/WaterComponents.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"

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

Entity ResolveWaterEntity(ExecutionContext& ctx, const Inputs& in, std::string_view key) {
    auto h = GetIn(in, key).AsEntity();
    if (!h.IsNull()) return static_cast<Entity>(h.entity);
    if (!ctx.OwnerEntity().IsNull()) return static_cast<Entity>(ctx.OwnerEntity().entity);
    return kNullEntity;
}

API::EntityHandle ToHandle(ExecutionContext& ctx, Entity e) {
    if (e == kNullEntity || !ctx.Api()) return {};
    return API::EntityHandle{ctx.Api()->GetSceneHandle().id, static_cast<u32>(e)};
}

f64 CurrentWaterTime(Scene& scene) {
    if (auto* sys = Waterscape::ActiveWaterscapeSystem(scene)) {
        return sys->ElapsedTime(scene);
    }
    return 0.0;
}
}  // namespace

void RegisterWaterscapeBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // 1. Find Water Body
    bind("xg.water_bodies_and_buoyancy.find_water_body", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) { out["Body"] = RuntimeValue(API::EntityHandle{}); return Ok(""); }
        std::string filter = node.GetProperty("type") ? node.GetProperty("type")->AsString("Any") : "Any";
        Entity e = Waterscape::WaterscapeSystem::FindWaterBody(*scene, GetIn(in, "Point").AsVec3(), filter);
        out["Body"] = RuntimeValue(ToHandle(ctx, e));
        return Ok("");
    });

    // 2. Sample Water Height
    bind("xg.water_bodies_and_buoyancy.sample_water_height", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        if (!scene || body == kNullEntity || !scene->Registry().valid(body)) {
            out["Height"] = RuntimeValue(0.0);
            out["Valid"] = RuntimeValue(false);
            return Ok("");
        }
        f32 h = Waterscape::WaterscapeSystem::SampleWaterHeight(*scene, body, GetIn(in, "Point").AsVec3(), CurrentWaterTime(*scene));
        out["Height"] = RuntimeValue(static_cast<f64>(h));
        out["Valid"] = RuntimeValue(true);
        return Ok("");
    });

    // 3. Sample Water Normal
    bind("xg.water_bodies_and_buoyancy.sample_water_normal", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        if (!scene || body == kNullEntity || !scene->Registry().valid(body)) {
            out["Normal"] = RuntimeValue(Math::Vec3{0, 1, 0});
            out["Valid"] = RuntimeValue(false);
            return Ok("");
        }
        Math::Vec3 n = Waterscape::WaterscapeSystem::SampleWaterNormal(*scene, body, GetIn(in, "Point").AsVec3(), CurrentWaterTime(*scene));
        out["Normal"] = RuntimeValue(n);
        out["Valid"] = RuntimeValue(true);
        return Ok("");
    });

    // 4. Sample Water Flow
    bind("xg.water_bodies_and_buoyancy.sample_water_flow", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        if (!scene || body == kNullEntity || !scene->Registry().valid(body)) {
            out["Velocity"] = RuntimeValue(Math::Vec3{0, 0, 0});
            return Ok("");
        }
        f32 depth = node.GetProperty("depth") ? static_cast<f32>(node.GetProperty("depth")->AsFloat(0.0)) : 0.0f;
        Math::Vec3 v = Waterscape::WaterscapeSystem::SampleWaterFlow(*scene, body, GetIn(in, "Point").AsVec3(), depth, CurrentWaterTime(*scene));
        out["Velocity"] = RuntimeValue(v);
        return Ok("");
    });

    // 5. Is Underwater
    bind("xg.water_bodies_and_buoyancy.is_underwater", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) {
            out["Submerged"] = RuntimeValue(false);
            out["Body"] = RuntimeValue(API::EntityHandle{});
            return Ok("");
        }
        bool includeCrests = node.GetProperty("includecrests") ? node.GetProperty("includecrests")->AsBool(true) : true;
        Entity hit = kNullEntity;
        bool sub = Waterscape::WaterscapeSystem::IsUnderwater(*scene, GetIn(in, "Point").AsVec3(), &hit, includeCrests, CurrentWaterTime(*scene));
        out["Submerged"] = RuntimeValue(sub);
        out["Body"] = RuntimeValue(ToHandle(ctx, hit));
        return Ok("");
    });

    // 6. Set Water Level
    bind("xg.water_bodies_and_buoyancy.set_water_level", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Set Water Level requires an active Scene.", "XG_NO_SCENE");
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        bool ok = Waterscape::WaterscapeSystem::SetWaterLevel(*scene, body, static_cast<f32>(GetIn(in, "Level").AsFloat(0.0)));
        out["Applied"] = RuntimeValue(ok);
        return Ok("Then");
    });

    // 7. Set Water Flow Speed
    bind("xg.water_bodies_and_buoyancy.set_water_flow_speed", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Set Water Flow Speed requires an active Scene.", "XG_NO_SCENE");
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        bool ok = Waterscape::WaterscapeSystem::SetWaterFlowSpeed(*scene, body, static_cast<f32>(GetIn(in, "Speed").AsFloat(1.0)));
        out["Applied"] = RuntimeValue(ok);
        return Ok("Then");
    });

    // 8. Set Wave Intensity
    bind("xg.water_bodies_and_buoyancy.set_wave_intensity", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Set Wave Intensity requires an active Scene.", "XG_NO_SCENE");
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        bool ok = Waterscape::WaterscapeSystem::SetWaveIntensity(*scene, body, static_cast<f32>(GetIn(in, "Intensity").AsFloat(1.0)));
        out["Applied"] = RuntimeValue(ok);
        return Ok("Then");
    });

    // 9. Add Water Disturbance
    bind("xg.water_bodies_and_buoyancy.add_water_disturbance", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Add Water Disturbance requires an active Scene.", "XG_NO_SCENE");
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        auto* sys = Waterscape::ActiveWaterscapeSystem(*scene);
        f32 radius = node.GetProperty("radius") ? static_cast<f32>(node.GetProperty("radius")->AsFloat(2.0)) : 2.0f;
        bool ok = sys && sys->AddWaterDisturbance(*scene, body, GetIn(in, "Point").AsVec3(),
                                                  static_cast<f32>(GetIn(in, "Strength").AsFloat(1.0)), radius);
        out["Submitted"] = RuntimeValue(ok);
        return Ok("Then");
    });

    // 10. Apply Buoyancy
    bind("xg.water_bodies_and_buoyancy.apply_buoyancy", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Apply Buoyancy requires an active Scene.", "XG_NO_SCENE");
        Entity physEnt = ResolveWaterEntity(ctx, in, "Body");
        auto waterHandle = GetIn(in, "Water").AsEntity();
        Entity waterEnt = !waterHandle.IsNull() ? static_cast<Entity>(waterHandle.entity) : kNullEntity;
        auto* sys = Waterscape::ActiveWaterscapeSystem(*scene);
        Waterscape::WaterscapeSystem localFallback;
        Waterscape::WaterscapeSystem& runner = sys ? *sys : localFallback;

        if (physEnt != kNullEntity && scene->Registry().valid(physEnt)) {
            if (!scene->Registry().all_of<Waterscape::BuoyancyComponent>(physEnt)) {
                auto& b = scene->Registry().emplace<Waterscape::BuoyancyComponent>(physEnt);
                if (const auto* dp = node.GetProperty("density")) b.fluidDensity = static_cast<f32>(dp->AsFloat(1000.0));
                if (const auto* damp = node.GetProperty("damping")) b.linearWaterDrag = static_cast<f32>(damp->AsFloat(1.0));
            }
        }
        auto res = runner.ApplyBuoyancyToEntity(*scene, physEnt, waterEnt, ctx.DeltaSeconds());
        out["Applied"] = RuntimeValue(res.applied);
        out["Force"] = RuntimeValue(res.netForce);
        return Ok("Then");
    });

    // 11. Set Underwater Post Process
    bind("xg.water_bodies_and_buoyancy.set_underwater_post_process", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Set Underwater Post Process requires an active Scene.", "XG_NO_SCENE");
        Entity body = ResolveWaterEntity(ctx, in, "Body");
        if (body == kNullEntity || !scene->Registry().valid(body)) {
            out["Applied"] = RuntimeValue(false);
            return Ok("Then");
        }
        auto& fx = scene->Registry().get_or_emplace<Waterscape::UnderwaterEffectsComponent>(body);
        if (const auto* br = node.GetProperty("blendradius")) fx.blendRadius = static_cast<f32>(br->AsFloat(100.0));
        fx.enabled = true;
        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });
}

}  // namespace Luma::XGraph

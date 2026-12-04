#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <string>

#include "Luma/LumeX/Assets/LumeXAssets.h"
#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/LumeX/System/LumeXSceneSystem.h"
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

Entity ResolveLumeXEntity(ExecutionContext& ctx, const Inputs& in, std::string_view key) {
    auto h = GetIn(in, key).AsEntity();
    if (!h.IsNull()) return static_cast<Entity>(h.entity);
    if (!ctx.OwnerEntity().IsNull()) return static_cast<Entity>(ctx.OwnerEntity().entity);
    return kNullEntity;
}

API::EntityHandle ToHandle(ExecutionContext& ctx, Entity e) {
    if (e == kNullEntity || !ctx.Api()) return {};
    return API::EntityHandle{ctx.Api()->GetSceneHandle().id, static_cast<u32>(e)};
}

LumeX::LumeXService* GetService(Scene* scene) {
    if (!scene) return nullptr;
    if (auto* sys = LumeX::ActiveLumeXSystem(*scene)) {
        return sys->ServiceFor(*scene);
    }
    return nullptr;
}
}  // namespace

void RegisterLumeXBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // 1. Spawn VFX At Location
    bind("xg.luma_vfx_runtime_particle_control.spawn_vfx_at_location",
         [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             if (!scene || !svc) { out["Instance"] = RuntimeValue(API::EntityHandle{}); return Ok(); }
             const std::string preset = GetIn(in, "Effect").AsString("FX_Fire");
             const Math::Vec3 pos = GetIn(in, "Transform").AsVec3({0.0f, 0.0f, 0.0f});
             Entity e = scene->CreateEntity("LumeXSpawned");
             scene->Registry().get<TransformComponent>(e).position = pos;
             auto& comp = scene->Registry().emplace<LumeX::LumeXComponent>(e);
             comp.templatePreset = preset;
             comp.autoDestroy = node.GetProperty("autodestroy") ? node.GetProperty("autodestroy")->AsBool(true) : true;
             comp.enablePooling = node.GetProperty("pooling") ? node.GetProperty("pooling")->AsBool(true) : true;
             LumeX::SpawnDesc desc;
             desc.systemAsset = LumeX::LumeXSystemAsset::MakeTemplate(preset);
             desc.worldPosition = pos;
             desc.autoDestroy = comp.autoDestroy;
             desc.enablePooling = comp.enablePooling;
             comp.runtimeHandle = svc->CreateInstance(desc);
             out["Instance"] = RuntimeValue(ToHandle(ctx, e));
             return Ok();
         });

    // 2. Spawn VFX Attached
    bind("xg.luma_vfx_runtime_particle_control.spawn_vfx_attached",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             if (!scene || !svc) { out["Instance"] = RuntimeValue(API::EntityHandle{}); return Ok(); }
             const std::string preset = GetIn(in, "Effect").AsString("FX_Fire");
             Entity e = scene->CreateEntity("LumeXAttached");
             auto& comp = scene->Registry().emplace<LumeX::LumeXComponent>(e);
             comp.templatePreset = preset;
             LumeX::SpawnDesc desc;
             desc.systemAsset = LumeX::LumeXSystemAsset::MakeTemplate(preset);
             comp.runtimeHandle = svc->CreateInstance(desc);
             out["Instance"] = RuntimeValue(ToHandle(ctx, e));
             return Ok();
         });

    // 3. Activate VFX
    bind("xg.luma_vfx_runtime_particle_control.activate_vfx",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     svc->Activate(c->runtimeHandle, GetIn(in, "Reset").AsBool(false));
                     ok = true;
                 }
             }
             out["Active"] = RuntimeValue(ok);
             return Ok();
         });

    // 4. Deactivate VFX
    bind("xg.luma_vfx_runtime_particle_control.deactivate_vfx",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     svc->Deactivate(c->runtimeHandle, GetIn(in, "Immediate").AsBool(false));
                     ok = true;
                 }
             }
             out["Inactive"] = RuntimeValue(ok);
             return Ok();
         });

    // 5. Destroy VFX
    bind("xg.luma_vfx_runtime_particle_control.destroy_vfx",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     svc->DestroyInstance(c->runtimeHandle);
                     c->runtimeHandle = {};
                     ok = true;
                 }
             }
             out["Destroyed"] = RuntimeValue(ok);
             return Ok();
         });

    // 6. Set VFX Float
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_float",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetParameter(c->runtimeHandle, GetIn(in, "Name").AsString("Param"),
                                            static_cast<f32>(GetIn(in, "Value").AsFloat(0.0)));
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 7. Set VFX Vector
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_vector",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetParameter(c->runtimeHandle, GetIn(in, "Name").AsString("Param"),
                                            GetIn(in, "Value").AsVec3());
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 8. Set VFX Color
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_color",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetParameter(c->runtimeHandle, GetIn(in, "Name").AsString("Color"),
                                            GetIn(in, "Color").AsVec4({1, 1, 1, 1}));
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 9. Set VFX Actor
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_actor",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetParameter(c->runtimeHandle, GetIn(in, "Name").AsString("Actor"),
                                            GetIn(in, "Actor").AsString(""));
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 10. Set VFX Texture
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_texture",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetParameter(c->runtimeHandle, GetIn(in, "Name").AsString("Texture"),
                                            GetIn(in, "Texture").AsString(""));
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 11. Set VFX Spawn Rate
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_spawn_rate",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->SetEmitterSpawnRate(c->runtimeHandle, 0,
                                                   static_cast<f32>(GetIn(in, "Rate").AsFloat(25.0)));
                 }
             }
             out["Applied"] = RuntimeValue(ok);
              out["Set"] = RuntimeValue(ok);
             return Ok();
         });

    // 12. Spawn VFX Burst
    bind("xg.luma_vfx_runtime_particle_control.spawn_vfx_burst",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     ok = svc->TriggerBurst(c->runtimeHandle, 0,
                                            static_cast<u32>(std::max<i64>(0, GetIn(in, "Count").AsInt(10))));
                 }
             }
             out["Triggered"] = RuntimeValue(ok);
             out["Spawned"] = RuntimeValue(ok);
             return Ok();
         });

    // 13. Get VFX Bounds
    bind("xg.luma_vfx_runtime_particle_control.get_vfx_bounds",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             Math::Vec3 center{0.0f, 0.0f, 0.0f};
             if (scene && scene->Registry().valid(e)) {
                 if (const auto* tr = scene->Registry().try_get<TransformComponent>(e)) center = tr->position;
             }
             out["Bounds"] = RuntimeValue(center);
             return Ok("");
         });

    // 14. Get VFX Particle Count
    bind("xg.luma_vfx_runtime_particle_control.get_vfx_particle_count",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             i64 count = 0;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (const auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     count = static_cast<i64>(svc->GetActiveParticleCount(c->runtimeHandle));
                 }
             }
             out["Count"] = RuntimeValue(count);
             return Ok("");
         });

    // 15. Set VFX Visibility
    bind("xg.luma_vfx_runtime_particle_control.set_vfx_visibility",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool ok = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     const bool vis = GetIn(in, "Visible", RuntimeValue(true)).AsBool(true);
                     c->visible = vis;
                     ok = svc->SetVisibility(c->runtimeHandle, vis);
                 }
             }
             out["Applied"] = RuntimeValue(ok);
             return Ok();
         });

    // 16. Send VFX Event
    bind("xg.luma_vfx_runtime_particle_control.send_vfx_event",
         [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
             Scene* scene = ctx.GetScene();
             auto* svc = GetService(scene);
             Entity e = ResolveLumeXEntity(ctx, in, "Instance");
             bool sent = false;
             if (scene && svc && scene->Registry().valid(e)) {
                 if (auto* c = scene->Registry().try_get<LumeX::LumeXComponent>(e)) {
                     LumeX::LumeXEvent ev;
                     ev.type = LumeX::LumeXEventType::Custom;
                     ev.name = GetIn(in, "Name").AsString("CustomEvent");
                     sent = svc->SendEvent(c->runtimeHandle, ev);
                 }
             }
             out["Sent"] = RuntimeValue(sent);
             return Ok();
         });
}

}  // namespace Luma::XGraph

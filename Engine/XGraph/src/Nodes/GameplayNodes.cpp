#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include "BindingHelpers.h"
#include "Luma/API/Entity.h"
#include "Luma/API/Transform.h"
#include "Luma/CRXSH/Engine/PhysicsApi.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/Math/MathUtils.h"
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
}  // namespace

void RegisterGameplayBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Actors, Objects & Components (via Luma::API::EntityApi / TransformApi) ---
    bind("xg.actors_objects_and_components.spawn_actor", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api() || !ctx.GetScene()) {
            return ctx.Fail(node, "Spawn Actor requires an active Scene / ApiContext.", "XG_NO_SCENE");
        }
        std::string name = GetIn(in, "Name").AsString("Actor");
        auto res = API::EntityApi::Create(*ctx.Api(), name);
        if (!res) {
            return ctx.Fail(node, res.GetError().message, "XG_API_ERR");
        }
        API::TransformValue tr = GetIn(in, "Transform").AsTransform();
        API::TransformApi::SetWorldPosition(*ctx.Api(), res.Value(), tr.position);
        API::TransformApi::SetEulerAngles(*ctx.Api(), res.Value(), tr.eulerDegrees);
        API::TransformApi::SetLocalScale(*ctx.Api(), res.Value(), tr.scale);
        out["Actor"] = RuntimeValue(res.Value());
        out["Success"] = RuntimeValue(true);
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.destroy_actor", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Destroy Actor requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::EntityApi::Destroy(*ctx.Api(), target);
        out["Destroyed"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.get_actor_location", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) {
            out["Location"] = RuntimeValue(Math::Vec3{0, 0, 0});
            out["Position"] = RuntimeValue(Math::Vec3{0, 0, 0});
            return Ok("");
        }
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::TransformApi::GetWorldPosition(*ctx.Api(), target);
        const RuntimeValue position = RuntimeValue(res.Ok() ? res.Value() : Math::Vec3{0, 0, 0});
        out["Location"] = position;
        out["Position"] = position;
        return Ok("");
    });

    bind("xg.actors_objects_and_components.set_actor_location", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Actor Location requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::TransformApi::SetWorldPosition(*ctx.Api(), target, GetIn(in, "Position").AsVec3());
        out["Moved"] = RuntimeValue(res.Ok());
        // No sweep is performed, so there is never a blocking hit to report.
        out["Hit"] = RuntimeValue(RuntimeStruct{}, "HitResult");
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.get_actor_rotation", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Rotation"] = RuntimeValue(Math::Quat::Identity()); return Ok(""); }
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::TransformApi::GetEulerAngles(*ctx.Api(), target);
        // The pin is a Quat, so expose the orientation as one (the rotator /
        // quaternion nodes read this shape).
        out["Rotation"] = RuntimeValue(Binding::EulerToQuat(res.Ok() ? res.Value() : Math::Vec3{0, 0, 0}));
        return Ok("");
    });

    bind("xg.actors_objects_and_components.set_actor_rotation", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Actor Rotation requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        // Accept either shape: a Quat from the rotation nodes, or raw Euler degrees.
        const RuntimeValue rotation = GetIn(in, "Rotation");
        const Math::Vec3 euler = rotation.typeId == "Quat"
                                    ? Binding::QuatToEuler(rotation.AsQuat(Math::Quat::Identity()))
                                    : rotation.AsVec3();
        auto res = API::TransformApi::SetEulerAngles(*ctx.Api(), target, euler);
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.get_actor_transform", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        API::TransformValue tr;
        if (ctx.Api()) {
            auto target = GetIn(in, "Actor").AsEntity();
            if (target.IsNull()) target = ctx.OwnerEntity();
            if (auto p = API::TransformApi::GetWorldPosition(*ctx.Api(), target); p.Ok()) tr.position = p.Value();
            if (auto r = API::TransformApi::GetEulerAngles(*ctx.Api(), target); r.Ok()) tr.eulerDegrees = r.Value();
            if (auto s = API::TransformApi::GetLocalScale(*ctx.Api(), target); s.Ok()) tr.scale = s.Value();
        }
        out["Transform"] = RuntimeValue(tr);
        return Ok("");
    });

    bind("xg.actors_objects_and_components.set_actor_transform", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Actor Transform requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        API::TransformValue tr = GetIn(in, "Transform").AsTransform();
        bool ok = API::TransformApi::SetWorldPosition(*ctx.Api(), target, tr.position).Ok() &&
                  API::TransformApi::SetEulerAngles(*ctx.Api(), target, tr.eulerDegrees).Ok() &&
                  API::TransformApi::SetLocalScale(*ctx.Api(), target, tr.scale).Ok();
        out["Applied"] = RuntimeValue(ok);
        out["Hit"] = RuntimeValue(RuntimeStruct{}, "HitResult");
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.add_actor_world_offset", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Add Actor World Offset requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::TransformApi::Translate(*ctx.Api(), target, GetIn(in, "Delta").AsVec3());
        out["Moved"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.attach_actor", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Attach Actor requires an ApiContext.", "XG_NO_SCENE");
        auto res = API::EntityApi::SetParent(*ctx.Api(), GetIn(in, "Child").AsEntity(), GetIn(in, "Parent").AsEntity());
        out["Attached"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.detach_actor", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Detach Actor requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::EntityApi::RemoveParent(*ctx.Api(), target);
        out["Detached"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.set_actor_hidden", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Actor Hidden requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::EntityApi::SetActive(*ctx.Api(), target, !GetIn(in, "Hidden").AsBool(false));
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.set_actor_enabled", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Actor Enabled requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Actor").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::EntityApi::SetActive(*ctx.Api(), target, GetIn(in, "Enabled").AsBool(true));
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    bind("xg.actors_objects_and_components.get_components", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        RuntimeArray arr;
        if (ctx.Api()) {
            auto target = GetIn(in, "Actor").AsEntity();
            if (target.IsNull()) target = ctx.OwnerEntity();
            for (const auto& t : API::EntityApi::ComponentTypes(*ctx.Api(), target)) {
                arr.push_back(RuntimeValue(t, "ComponentRef"));
            }
        }
        out["Components"] = RuntimeValue(std::move(arr));
        return Ok("");
    });

    // --- Input Action Events ---
    for (const char* ev : {
        "xg.input_action_events.input_action_started",
        "xg.input_action_events.input_action_triggered",
        "xg.input_action_events.input_action_ongoing",
        "xg.input_action_events.input_action_completed",
        "xg.input_action_events.input_action_canceled"
    }) {
        bind(ev, [](ExecutionContext&, const NodeInstance& node, const Inputs&, Outputs& out) {
            out["Value"] = RuntimeValue(Math::Vec2{1.0f, 0.0f});
            // Event-specific payload pins: these events carry no real input
            // device or timing information until the input system dispatches,
            // so report neutral defaults rather than leaving the pins null.
            if (node.nodeTypeId == "xg.input_action_events.input_action_started") {
                out["Device"] = RuntimeValue(i64{0});
            } else if (node.nodeTypeId == "xg.input_action_events.input_action_triggered") {
                out["Elapsed"] = RuntimeValue(0.0);
            } else if (node.nodeTypeId == "xg.input_action_events.input_action_canceled") {
                out["Reason"] = RuntimeValue(std::string{}, "CancelReason");
            }
            return Ok("Triggered");
        });
    }
    for (const char* ev : {
        "xg.input_action_events.input_context_changed",
        "xg.input_action_events.input_device_connected",
        "xg.input_action_events.input_device_disconnected"
    }) {
        bind(ev, [](ExecutionContext&, const NodeInstance& node, const Inputs&, Outputs& out) {
            // Device / context payload pins: the input system has not dispatched
            // a real device or context change here, so report a neutral id.
            if (node.nodeTypeId == "xg.input_action_events.input_context_changed") {
                out["Context"] = RuntimeValue(i64{0});
            } else {
                out["Device"] = RuntimeValue(i64{0});
            }
            return Ok("Triggered");
        });
    }

    // --- Character Movement ---
    bind("xg.character_movement_and_control.add_movement_input", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Add Movement Input requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Pawn").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        // A 2D Direction (e.g. a "Move" action value) is a ground-plane vector
        // (x = right, y = forward), so map it to (x, 0, y). A 3D Direction is used
        // as-is. This lets a controller graph feed a Move Vector2 straight in.
        const RuntimeValue dirValue = GetIn(in, "Direction");
        Math::Vec3 dir;
        if (const auto* v2 = std::get_if<Math::Vec2>(&dirValue.data))
            dir = Math::Vec3{v2->x, 0.0f, v2->y};
        else
            dir = dirValue.AsVec3();
        f32 scale = static_cast<f32>(GetIn(in, "Scale").AsFloat(1.0));
        bool accepted = false;
        if (auto* scene = ctx.GetScene()) {
            Entity ent = static_cast<Entity>(target.entity);
            if (scene->Registry().valid(ent) && scene->Registry().all_of<PhysicsCharacterControllerComponent>(ent)) {
                auto& physical = scene->Registry().get<PhysicsCharacterControllerComponent>(ent);
                physical.moveInput = Math::Vec3{dir.x * scale, 0.0f, dir.z * scale};
                const f32 length = Math::Length(physical.moveInput);
                if (length > 1.0f) physical.moveInput = physical.moveInput * (1.0f / length);
                accepted = true;
            }
            if (scene->Registry().valid(ent) && scene->Registry().all_of<CharacterControllerComponent>(ent)) {
                auto& cc = scene->Registry().get<CharacterControllerComponent>(ent);
                cc.inputRight = dir.x * scale;
                cc.inputForward = dir.z * scale;
                accepted = true;
            }
        }
        if (!accepted) {
            auto posRes = API::TransformApi::GetWorldPosition(*ctx.Api(), target);
            if (posRes.Ok()) {
                API::TransformApi::SetWorldPosition(*ctx.Api(), target, posRes.Value() + dir * (scale * static_cast<f32>(ctx.DeltaSeconds())));
                accepted = true;
            }
        }
        out["Accepted"] = RuntimeValue(accepted);
        return Ok("Then");
    });

    // --- CRXSH Physics (via Luma::API::PhysicsApi) ---
    bind("xg.crxsh_physics_and_constraints.apply_force", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
        if (!ctx.Api()) return ctx.Fail(node, "Apply Force requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Body").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::PhysicsApi::ApplyForce(*ctx.Api(), target, GetIn(in, "Force").AsVec3());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_PHYSICS_ERR");
        return Ok("Then");
    });

    bind("xg.crxsh_physics_and_constraints.apply_impulse", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs&) {
        if (!ctx.Api()) return ctx.Fail(node, "Apply Impulse requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Body").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::PhysicsApi::ApplyImpulse(*ctx.Api(), target, GetIn(in, "Impulse").AsVec3());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_PHYSICS_ERR");
        return Ok("Then");
    });

    bind("xg.crxsh_physics_and_constraints.set_linear_velocity", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Linear Velocity requires an ApiContext.", "XG_NO_SCENE");
        auto target = GetIn(in, "Body").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::PhysicsApi::SetLinearVelocity(*ctx.Api(), target, GetIn(in, "Velocity").AsVec3());
        if (!res) return ctx.Fail(node, res.GetError().message, "XG_PHYSICS_ERR");
        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });

    bind("xg.crxsh_physics_and_constraints.get_linear_velocity", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Velocity"] = RuntimeValue(Math::Vec3{0, 0, 0}); return Ok(""); }
        auto target = GetIn(in, "Body").AsEntity();
        if (target.IsNull()) target = ctx.OwnerEntity();
        auto res = API::PhysicsApi::GetLinearVelocity(*ctx.Api(), target);
        out["Velocity"] = RuntimeValue(res.Ok() ? res.Value() : Math::Vec3{0, 0, 0});
        return Ok("");
    });

    bind("xg.collision_tracing_and_queries.line_trace_single", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Line Trace Single requires an ApiContext.", "XG_NO_SCENE");
        Math::Vec3 start = GetIn(in, "Start").AsVec3();
        Math::Vec3 end = GetIn(in, "End").AsVec3();
        Math::Vec3 delta = end - start;
        f32 dist = Math::Length(delta);
        Math::Vec3 dir = dist > 1e-6f ? (delta * (1.0f / dist)) : Math::Vec3{0, 0, 1};
        auto res = API::PhysicsApi::Raycast(*ctx.Api(), start, dir, dist);
        out["Hit"] = RuntimeValue(res.Ok() && res.Value().hit);
        API::EntityHandle hitEntity = (res.Ok() && res.Value().hit)
            ? API::EntityHandle{ctx.Api()->GetSceneHandle().id, static_cast<u32>(res.Value().entity)}
            : API::EntityHandle{};
        out["HitActor"] = RuntimeValue(hitEntity);
        out["Location"] = RuntimeValue(res.Ok() ? res.Value().point : end);
        out["Normal"] = RuntimeValue(res.Ok() ? res.Value().normal : Math::Vec3{0, 1, 0});
        return Ok("Then");
    });
}

}  // namespace Luma::XGraph

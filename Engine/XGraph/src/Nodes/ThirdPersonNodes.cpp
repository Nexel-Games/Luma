#include "Luma/XGraph/Nodes/BuiltinNodes.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "Luma/API/Animation.h"
#include "Luma/API/Camera.h"
#include "Luma/API/Entity.h"
#include "Luma/API/Transform.h"
#include "Luma/CRXSH/Engine/PhysicsApi.h"
#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Input/Engine/InputComponent.h"
#include "Luma/Input/Runtime/CursorControl.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Input/Runtime/RuntimeInput.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Quat.h"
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

API::EntityHandle ResolveTarget(ExecutionContext& ctx, const Inputs& in, std::string_view key) {
    auto e = GetIn(in, key).AsEntity();
    if (e.IsNull()) e = ctx.OwnerEntity();
    return e;
}

// The local player slot whose input this graph reads: the owner's InputComponent
// playerIndex when it has one, else player 0 (the single-player default).
i32 PlayerIndexFor(ExecutionContext& ctx) {
    if (Scene* scene = ctx.GetScene()) {
        const Entity e = static_cast<Entity>(ctx.OwnerEntity().entity);
        if (scene->Registry().valid(e) && scene->Registry().all_of<Input::InputComponent>(e))
            return scene->Registry().get<Input::InputComponent>(e).playerIndex;
    }
    return 0;
}

RuntimeStruct MakeHitStruct(const API::ApiContext& api, const PhysicsRayHit& hit, const Math::Vec3& fallbackPt) {
    RuntimeStruct rs;
    API::EntityHandle he = hit.hit
        ? API::EntityHandle{api.GetSceneHandle().id, static_cast<u32>(hit.entity)}
        : API::EntityHandle{};
    rs["Actor"] = RuntimeValue(he);
    rs["Point"] = RuntimeValue(hit.hit ? hit.point : fallbackPt);
    rs["Normal"] = RuntimeValue(hit.hit ? hit.normal : Math::Vec3{0, 1, 0});
    rs["Distance"] = RuntimeValue(static_cast<f64>(hit.distance));
    return rs;
}
}  // namespace

void RegisterThirdPersonBindings(NodeRegistry& reg) {
    auto bind = [&](std::string_view id, NodeExecuteFn fn) {
        reg.RegisterRuntimeBinding(id, std::move(fn), ImplementationStatus::RuntimeBound);
    };

    // --- Input Action Events (Remaining) ---
    for (const char* ev : {
        "xg.input_action_events.input_device_connected",
        "xg.input_action_events.input_device_disconnected",
        "xg.input_action_events.input_context_changed"
    }) {
        bind(ev, [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs&) {
            return Ok("Triggered");
        });
    }

    // --- Input Queries & Configuration ---
    // Reads a live, asset-defined action from the play-mode input system
    // (Input::ActiveInput(), fed by InputSceneSystem from the entity's .linput),
    // so bindings come from the Input Action Asset, not hardcoded keys. The value
    // shape follows the action (Vector2 for Move/Look, Bool for buttons, etc.).
    bind("xg.input_queries_and_configuration.get_action_value", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        const std::string action = GetIn(in, "Action").AsString();
        const i32 player = PlayerIndexFor(ctx);
        if (!Input::ActiveInput().HasPlayer(player)) {
            out["Value"] = RuntimeValue(Math::Vec2{0.0f, 0.0f});
            out["Valid"] = RuntimeValue(false);
            return Ok("");
        }
        const Input::InputValue value = Input::ActiveInput().ReadValue(player, action);
        switch (value.Type()) {
            case Input::InputValueType::Vector3: out["Value"] = RuntimeValue(value.ReadVector3()); break;
            case Input::InputValueType::Vector2: out["Value"] = RuntimeValue(value.ReadVector2()); break;
            case Input::InputValueType::Bool: out["Value"] = RuntimeValue(value.ReadBool()); break;
            default: out["Value"] = RuntimeValue(static_cast<f64>(value.ReadFloat())); break;
        }
        out["Valid"] = RuntimeValue(true);
        return Ok("");
    });
    bind("xg.input_queries_and_configuration.is_action_down", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        const std::string action = GetIn(in, "Action").AsString();
        const i32 player = PlayerIndexFor(ctx);
        out["Down"] = RuntimeValue(Input::ActiveInput().IsPressed(player, action));
        return Ok("");
    });
    bind("xg.input_queries_and_configuration.get_action_held_duration", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        std::string key = "__input_held_" + GetIn(in, "Action").AsString();
        auto it = ctx.State().variables.find(key);
        out["Seconds"] = RuntimeValue(it != ctx.State().variables.end() ? it->second.AsFloat(0.0) : 0.0);
        return Ok("");
    });
    bind("xg.input_queries_and_configuration.add_mapping_context", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__input_ctx_" + GetIn(in, "Context").AsString()] = RuntimeValue(true);
        out["Added"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.remove_mapping_context", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__input_ctx_" + GetIn(in, "Context").AsString()] = RuntimeValue(false);
        out["Removed"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.enable_player_input", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__player_input_enabled_" + std::to_string(GetIn(in, "Player").AsInt(0))] = RuntimeValue(true);
        out["Enabled"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.disable_player_input", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__player_input_enabled_" + std::to_string(GetIn(in, "Player").AsInt(0))] = RuntimeValue(false);
        out["Disabled"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.set_input_mode", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__input_mode_" + std::to_string(GetIn(in, "Player").AsInt(0))] = GetIn(in, "Mode");
        // Translate the focus mode into a desired cursor state the host applies to
        // the window: "Game Only" captures the mouse (hidden + relative motion);
        // any UI-inclusive mode frees it. Mode names vary, so match leniently.
        std::string mode = GetIn(in, "Mode").AsString();
        for (char& c : mode) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool gameOnly = mode.find("game") != std::string::npos && mode.find("ui") == std::string::npos;
        Input::DesiredCursor().pointerLocked = gameOnly;
        Input::DesiredCursor().cursorVisible = !gameOnly;
        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.get_player_controller", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Controller"] = RuntimeValue(ctx.OwnerEntity());
        return Ok("");
    });
    bind("xg.input_queries_and_configuration.get_local_player_index", [](ExecutionContext&, const NodeInstance&, const Inputs&, Outputs& out) {
        out["Player"] = RuntimeValue(i64{0});
        return Ok("");
    });
    bind("xg.input_queries_and_configuration.set_cursor_visible", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        const bool visible = GetIn(in, "Visible").AsBool(true);
        ctx.State().variables["__cursor_visible"] = RuntimeValue(visible);
        // Hiding the cursor captures it for mouse-look; showing it releases.
        Input::DesiredCursor().cursorVisible = visible;
        Input::DesiredCursor().pointerLocked = !visible;
        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.set_mouse_position", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        ctx.State().variables["__mouse_pos"] = GetIn(in, "Screen");
        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.input_queries_and_configuration.get_pointer_position", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        auto it = ctx.State().variables.find("__mouse_pos");
        out["Screen"] = RuntimeValue(it != ctx.State().variables.end() ? it->second.AsVec2() : Math::Vec2{0, 0});
        out["Valid"] = RuntimeValue(true);
        return Ok("");
    });

    // --- Character Movement & Control ---
    bind("xg.character_movement_and_control.jump", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Jump requires an ApiContext.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Character");
        Scene* scene = ctx.GetScene();
        const Entity entity = static_cast<Entity>(target.entity);
        if (scene && scene->Registry().valid(entity)) {
            if (auto* character = scene->Registry().try_get<PhysicsCharacterControllerComponent>(entity)) {
                PhysicsSceneSystem* physics = ActivePhysicsSystem(*scene);
                const bool canJump = physics && physics->IsCharacterGrounded(*scene, entity);
                character->jumpRequested = canJump;
                ctx.State().variables["__char_jumping_" + std::to_string(target.entity)] = RuntimeValue(canJump);
                out["Started"] = RuntimeValue(canJump);
                return Ok("Then");
            }
        }
        auto res = API::PhysicsApi::ApplyImpulse(*ctx.Api(), target, Math::Vec3{0.0f, 6.0f, 0.0f});
        ctx.State().variables["__char_jumping_" + std::to_string(target.entity)] = RuntimeValue(res.Ok());
        out["Started"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.stop_jumping", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto target = ResolveTarget(ctx, in, "Character");
        ctx.State().variables["__char_jumping_" + std::to_string(target.entity)] = RuntimeValue(false);
        out["Stopped"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.crouch", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto target = ResolveTarget(ctx, in, "Character");
        ctx.State().variables["__char_crouching_" + std::to_string(target.entity)] = RuntimeValue(true);
        out["Crouched"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.uncrouch", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto target = ResolveTarget(ctx, in, "Character");
        ctx.State().variables["__char_crouching_" + std::to_string(target.entity)] = RuntimeValue(false);
        out["Upright"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.launch_character", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Launch Character requires an ApiContext.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Character");
        auto res = API::PhysicsApi::SetLinearVelocity(*ctx.Api(), target, GetIn(in, "Velocity").AsVec3());
        out["Launched"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.get_velocity", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Velocity"] = RuntimeValue(Math::Vec3{0, 0, 0}); return Ok(""); }
        auto target = ResolveTarget(ctx, in, "Actor");
        auto res = API::PhysicsApi::GetLinearVelocity(*ctx.Api(), target);
        if (res.Ok()) {
            out["Velocity"] = RuntimeValue(res.Value());
            return Ok("");
        }
        if (auto* scene = ctx.GetScene()) {
            Entity ent = static_cast<Entity>(target.entity);
            if (scene->Registry().valid(ent) && scene->Registry().all_of<PhysicsCharacterControllerComponent>(ent)) {
                const auto& cc = scene->Registry().get<PhysicsCharacterControllerComponent>(ent);
                out["Velocity"] = RuntimeValue(cc.moveInput * cc.walkSpeed);
                return Ok("");
            }
            if (scene->Registry().valid(ent) && scene->Registry().all_of<CharacterControllerComponent>(ent)) {
                const auto& cc = scene->Registry().get<CharacterControllerComponent>(ent);
                out["Velocity"] = RuntimeValue(Math::Vec3{cc.inputRight * cc.moveSpeed, 0.0f, cc.inputForward * cc.moveSpeed});
                return Ok("");
            }
        }
        out["Velocity"] = RuntimeValue(Math::Vec3{0, 0, 0});
        return Ok("");
    });
    bind("xg.character_movement_and_control.set_max_walk_speed", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.GetScene()) return ctx.Fail(node, "Set Max Walk Speed requires an active Scene.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Character");
        f32 speed = static_cast<f32>(GetIn(in, "Speed").AsFloat(3.5));
        Entity e = static_cast<Entity>(target.entity);
        bool applied = false;
        if (ctx.GetScene()->Registry().valid(e)) {
            auto& registry = ctx.GetScene()->Registry();
            if (auto* physical = registry.try_get<PhysicsCharacterControllerComponent>(e))
                physical->walkSpeed = std::max(0.0f, speed);
            auto& cc = registry.get_or_emplace<CharacterControllerComponent>(e);
            cc.moveSpeed = std::max(0.0f, speed);
            applied = true;
        }
        out["Applied"] = RuntimeValue(applied);
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.is_grounded", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        bool grounded = true;
        if (ctx.Api()) {
            auto target = ResolveTarget(ctx, in, "Character");
            if (auto* scene = ctx.GetScene()) {
                const Entity entity = static_cast<Entity>(target.entity);
                if (scene->Registry().valid(entity) && scene->Registry().all_of<PhysicsCharacterControllerComponent>(entity)) {
                    if (PhysicsSceneSystem* physics = ActivePhysicsSystem(*scene))
                        grounded = physics->IsCharacterGrounded(*scene, entity);
                    else
                        grounded = false;
                    out["Grounded"] = RuntimeValue(grounded);
                    return Ok("");
                }
            }
            if (auto vel = API::PhysicsApi::GetLinearVelocity(*ctx.Api(), target); vel.Ok()) {
                grounded = std::abs(vel.Value().y) < 0.05f;
            } else {
                auto it = ctx.State().variables.find("__char_jumping_" + std::to_string(target.entity));
                if (it != ctx.State().variables.end() && it->second.AsBool(false)) grounded = false;
            }
        }
        out["Grounded"] = RuntimeValue(grounded);
        return Ok("");
    });
    bind("xg.character_movement_and_control.is_falling", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        bool falling = false;
        if (ctx.Api()) {
            auto target = ResolveTarget(ctx, in, "Character");
            if (auto vel = API::PhysicsApi::GetLinearVelocity(*ctx.Api(), target); vel.Ok()) {
                falling = vel.Value().y < -0.05f;
            }
        }
        out["Falling"] = RuntimeValue(falling);
        return Ok("");
    });
    bind("xg.character_movement_and_control.get_control_rotation", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        Math::Vec3 euler{0, 0, 0};
        if (ctx.Api()) {
            auto target = ResolveTarget(ctx, in, "Controller");
            if (auto r = API::TransformApi::GetEulerAngles(*ctx.Api(), target); r.Ok()) euler = r.Value();
        }
        out["Rotation"] = RuntimeValue(Math::Quat::FromAxisAngle({0, 1, 0}, Math::Radians(euler.y)));
        return Ok("");
    });
    bind("xg.character_movement_and_control.add_controller_yaw", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Add Controller Yaw requires an ApiContext.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Controller");
        f32 delta = static_cast<f32>(GetIn(in, "Delta").AsFloat(0.0));
        auto res = API::TransformApi::Rotate(*ctx.Api(), target, Math::Vec3{0.0f, delta, 0.0f});
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.add_controller_pitch", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Add Controller Pitch requires an ApiContext.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Controller");
        f32 delta = static_cast<f32>(GetIn(in, "Delta").AsFloat(0.0));
        auto res = API::TransformApi::Rotate(*ctx.Api(), target, Math::Vec3{delta, 0.0f, 0.0f});
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.possess_pawn", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto pawn = GetIn(in, "Pawn").AsEntity();
        ctx.SetOwnerEntity(pawn);
        out["Success"] = RuntimeValue(!pawn.IsNull());
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.unpossess_pawn", [](ExecutionContext& ctx, const NodeInstance&, const Inputs&, Outputs& out) {
        ctx.SetOwnerEntity(API::EntityHandle{});
        out["Released"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.character_movement_and_control.set_view_target", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set View Target requires an ApiContext.", "XG_NO_SCENE");
        auto res = API::CameraApi::SetPrimary(*ctx.Api(), GetIn(in, "Target").AsEntity());
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });

    // --- 3rd-Person Camera ---
    bind("xg.camera_and_projection.set_camera_projection", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Set Camera Projection requires an ApiContext.", "XG_NO_SCENE");
        auto target = ResolveTarget(ctx, in, "Camera");
        std::string mode = GetIn(in, "Mode").AsString("Perspective");
        auto proj = (mode == "Orthographic") ? API::CameraApi::Projection::Orthographic
                                             : API::CameraApi::Projection::Perspective;
        auto res = API::CameraApi::SetProjection(*ctx.Api(), target, proj);
        out["Applied"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
    bind("xg.camera_and_projection.world_to_screen", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Visible"] = RuntimeValue(false); return Ok(""); }
        auto cam = API::CameraApi::GetPrimary(*ctx.Api());
        if (!cam.Ok()) { out["Visible"] = RuntimeValue(false); return Ok(""); }
        auto res = API::CameraApi::WorldToScreen(*ctx.Api(), cam.Value(), GetIn(in, "World").AsVec3(), {1920.0f, 1080.0f});
        out["Visible"] = RuntimeValue(res.Ok());
        out["Screen"] = RuntimeValue(res.Ok() ? Math::Vec2{res.Value().x, res.Value().y} : Math::Vec2{0, 0});
        out["Depth"] = RuntimeValue(res.Ok() ? static_cast<f64>(res.Value().z) : 0.0);
        return Ok("");
    });
    bind("xg.camera_and_projection.screen_to_world_ray", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["Valid"] = RuntimeValue(false); return Ok(""); }
        auto cam = API::CameraApi::GetPrimary(*ctx.Api());
        if (!cam.Ok()) { out["Valid"] = RuntimeValue(false); return Ok(""); }
        auto dir = API::CameraApi::ScreenToWorldRay(*ctx.Api(), cam.Value(), GetIn(in, "Screen").AsVec2(), {1920.0f, 1080.0f});
        auto pos = API::TransformApi::GetWorldPosition(*ctx.Api(), cam.Value());
        out["Valid"] = RuntimeValue(dir.Ok());
        out["Origin"] = RuntimeValue(pos.Ok() ? pos.Value() : Math::Vec3{0, 0, 0});
        out["Direction"] = RuntimeValue(dir.Ok() ? dir.Value() : Math::Vec3{0, 0, 1});
        return Ok("");
    });
    // Spring-arm third-person camera. Each Tick: orbit (yaw/pitch) from mouse
    // motion, then place `Arm` (the camera entity; defaults to the graph owner)
    // on a boom behind the follow target and look back at it. `Target` is
    // optional — when unset it follows the first player-controlled
    // CharacterController. Per-camera yaw/pitch persist in graph state. Reads
    // Input::Runtime() (populated during Play in editor and standalone), so the
    // whole third-person camera rig is authorable in XGraph yet runs packaged.
    bind("xg.camera_and_projection.set_spring_arm_length", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        Scene* scene = ctx.GetScene();
        if (!scene) return ctx.Fail(node, "Set Spring Arm Length requires an active Scene.", "XG_NO_SCENE");
        auto& registry = scene->Registry();

        const API::EntityHandle armH = ResolveTarget(ctx, in, "Arm");
        const Entity camEntity = static_cast<Entity>(armH.entity);
        // A non-positive length is a degenerate boom (camera at the pivot); fall
        // back to the default follow distance so an unset pin still trails.
        f32 armLength = static_cast<f32>(GetIn(in, "Length").AsFloat(4.5));
        if (!(armLength > 0.0f)) armLength = 4.5f;

        // Resolve the follow target: explicit "Target" pin, else the first
        // player-controlled CharacterController (else any CharacterController).
        Entity target = entt::null;
        if (auto t = GetIn(in, "Target").AsEntity(); !t.IsNull())
            target = static_cast<Entity>(t.entity);
        if (!registry.valid(target)) {
            Entity fallback = entt::null;
            for (Entity e : registry.view<CharacterControllerComponent, TransformComponent>()) {
                if (e == camEntity) continue;
                if (registry.get<CharacterControllerComponent>(e).playerControlled) { fallback = e; break; }
                if (!registry.valid(fallback)) fallback = e;
            }
            target = fallback;
        }
        if (!registry.valid(camEntity) || !registry.valid(target) ||
            !registry.all_of<TransformComponent>(camEntity) ||
            !registry.all_of<TransformComponent>(target)) {
            out["Applied"] = RuntimeValue(false);
            return Ok("Then");
        }

        // Orbit state (degrees), persisted per camera in graph variables.
        const std::string yawKey = "__spring_yaw_" + std::to_string(armH.entity);
        const std::string pitchKey = "__spring_pitch_" + std::to_string(armH.entity);
        auto& vars = ctx.State().variables;
        f32 yaw = vars.count(yawKey) ? static_cast<f32>(vars[yawKey].AsFloat(0.0)) : 0.0f;
        f32 pitch = vars.count(pitchKey) ? static_cast<f32>(vars[pitchKey].AsFloat(-12.0)) : -12.0f;

        // Look input comes from the player's "Look" action (Input Action Asset),
        // so the binding is rebindable (mouse delta, right stick, ...) — not a
        // hardcoded device read. Falls back to raw mouse delta when no input asset
        // is active (e.g. a scene with no InputComponent, or a unit test).
        const i32 player = PlayerIndexFor(ctx);
        const Math::Vec2 look = Input::ActiveInput().HasPlayer(player)
                                    ? Input::ActiveInput().ReadValue(player, "Look").ReadVector2()
                                    : Input::Runtime().MouseDelta();
        constexpr f32 kSensitivity = 0.15f;
        yaw -= look.x * kSensitivity;
        pitch = std::clamp(pitch - look.y * kSensitivity, -70.0f, 70.0f);
        vars[yawKey] = RuntimeValue(static_cast<f64>(yaw));
        vars[pitchKey] = RuntimeValue(static_cast<f64>(pitch));

        // Boom. Transform convention RotateY(yaw)*RotateX(pitch) looks down -Z, so
        // forward = (-cos(p)sin(y), sin(p), -cos(p)cos(y)); the camera sits one arm
        // length back along -forward, above the pivot, looking at it.
        constexpr f32 kHeight = 1.6f;
        const f32 yawR = Math::Radians(yaw);
        const f32 pitchR = Math::Radians(pitch);
        const f32 cp = std::cos(pitchR);
        const Math::Vec3 forward{-cp * std::sin(yawR), std::sin(pitchR), -cp * std::cos(yawR)};
        const Math::Vec3 pivot =
            registry.get<TransformComponent>(target).position + Math::Vec3{0.0f, kHeight, 0.0f};
        TransformComponent& camTf = registry.get<TransformComponent>(camEntity);
        camTf.position = pivot - forward * armLength;
        camTf.rotationEuler = Math::Vec3{pitch, yaw, 0.0f};

        out["Applied"] = RuntimeValue(true);
        return Ok("Then");
    });

    // --- Collision Tracing (via Luma::API::PhysicsApi::Raycast) ---
    bind("xg.collision_tracing_and_queries.line_trace", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) { out["HasHit"] = RuntimeValue(false); return Ok(""); }
        Math::Vec3 start = GetIn(in, "Start").AsVec3();
        Math::Vec3 end = GetIn(in, "End").AsVec3();
        Math::Vec3 delta = end - start;
        f32 dist = Math::Length(delta);
        Math::Vec3 dir = dist > 1e-6f ? (delta * (1.0f / dist)) : Math::Vec3{0, -1, 0};
        auto res = API::PhysicsApi::Raycast(*ctx.Api(), start, dir, dist);
        bool hit = res.Ok() && res.Value().hit;
        out["HasHit"] = RuntimeValue(hit);
        out["Hit"] = RuntimeValue(MakeHitStruct(*ctx.Api(), hit ? res.Value() : PhysicsRayHit{}, end), "HitResult");
        return Ok("");
    });
    bind("xg.collision_tracing_and_queries.break_hit_result", [](ExecutionContext&, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto hv = GetIn(in, "Hit");
        if (auto* rs = std::get_if<RuntimeStruct>(&hv.data)) {
            if (rs->contains("Actor")) out["Actor"] = rs->at("Actor");
            if (rs->contains("Point")) out["Point"] = rs->at("Point");
            if (rs->contains("Normal")) out["Normal"] = rs->at("Normal");
            if (rs->contains("Distance")) out["Distance"] = rs->at("Distance");
            if (rs->contains("Component")) out["Component"] = rs->at("Component");
            if (rs->contains("Material")) out["Material"] = rs->at("Material");
        }
        return Ok("");
    });

    // --- 3rd-Person Animation ---
    bind("xg.animation_runtime_and_skeleton.set_animation_parameter", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto mesh = ResolveTarget(ctx, in, "Mesh");
        std::string pname = GetIn(in, "Name").AsString();
        RuntimeValue val = GetIn(in, "Value");
        ctx.State().variables["__anim_param_" + std::to_string(mesh.entity) + "_" + pname] = val;
        if (ctx.Api() && pname == "Speed") {
            API::AnimationApi::SetBlueprintSpeed(*ctx.Api(), mesh, static_cast<f32>(val.AsFloat(1.0)));
        }
        out["Assigned"] = RuntimeValue(true);
        return Ok("Then");
    });
    bind("xg.animation_runtime_and_skeleton.get_animation_parameter", [](ExecutionContext& ctx, const NodeInstance&, const Inputs& in, Outputs& out) {
        auto mesh = ResolveTarget(ctx, in, "Mesh");
        std::string pname = GetIn(in, "Name").AsString();
        auto it = ctx.State().variables.find("__anim_param_" + std::to_string(mesh.entity) + "_" + pname);
        out["Found"] = RuntimeValue(it != ctx.State().variables.end());
        if (it != ctx.State().variables.end()) out["Value"] = it->second;
        return Ok("");
    });
    bind("xg.animation_runtime_and_skeleton.attach_to_socket", [](ExecutionContext& ctx, const NodeInstance& node, const Inputs& in, Outputs& out) {
        if (!ctx.Api()) return ctx.Fail(node, "Attach To Socket requires an ApiContext.", "XG_NO_SCENE");
        auto res = API::EntityApi::SetParent(*ctx.Api(), GetIn(in, "Actor").AsEntity(), GetIn(in, "Mesh").AsEntity());
        out["Attached"] = RuntimeValue(res.Ok());
        return Ok("Then");
    });
}

}  // namespace Luma::XGraph

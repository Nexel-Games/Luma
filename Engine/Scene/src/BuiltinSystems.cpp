#include "Luma/Scene/BuiltinSystems.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "Luma/Core/Log.h"
#include "Luma/Input/Runtime/KeyActionMap.h"
#include "Luma/Input/Runtime/InputState.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/Components.h"

namespace Luma {
namespace {

// Picks the camera the game renders through: the first camera flagged `primary`,
// else the first camera, else kNullEntity.
Entity PrimaryCamera(Scene& scene) {
    auto& reg = scene.Registry();
    Entity fallback = kNullEntity;
    for (Entity e : reg.view<const CameraComponent>()) {
        if (reg.get<const CameraComponent>(e).primary) return e;
        if (fallback == kNullEntity) fallback = e;
    }
    return fallback;
}

// Moves/rotates entities that carry a ControllerComponent from player input.
// Only Update (variable step) is implemented: mouse-look and free movement are
// frame-rate events, not fixed-step physics.
class ControllerSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Controller"; }

    void OnPlayBegin(Scene& scene) override {
        auto& reg = scene.Registry();
        // Make a scene with a camera but no controller playable out of the box:
        // attach a default controller to the primary camera. This runs on the
        // play copy, so the authored scene is never modified.
        for (Entity e : reg.view<const ControllerComponent>()) {
            (void)e;
            return;  // the scene already authors its own controllers
        }
        // A player-controlled character already consumes the movement keys
        // (CharacterControllerSystem); a fly camera on top would move with it.
        for (Entity e : reg.view<const CharacterControllerComponent>()) {
            if (reg.get<const CharacterControllerComponent>(e).playerControlled) return;
        }
        Entity cam = PrimaryCamera(scene);
        if (cam == kNullEntity || !reg.all_of<TransformComponent>(cam)) return;
        reg.emplace<ControllerComponent>(cam);
        LUMA_LOG_INFO("Scene",
                      "No ControllerComponent in the scene; attached a default fly "
                      "controller to the primary camera for Play.");
    }

    void Update(Scene& scene, f64 seconds) override {
        using namespace Math;
        const Input::InputState& in = Input::Runtime();
        const Input::KeyActionMap& map = Input::KeyActionMap::Default();
        // Clamp so a hitch (the first Play frame after loading, a debugger stop)
        // does not teleport the controlled entity.
        const f32 dt = std::min(static_cast<f32>(seconds), 0.1f);
        auto& reg = scene.Registry();

        for (Entity e : reg.view<TransformComponent, ControllerComponent>()) {
            const ControllerComponent& c = reg.get<ControllerComponent>(e);
            if (!c.enabled) continue;
            TransformComponent& tf = reg.get<TransformComponent>(e);

            // --- Look (mouse) ---
            const bool look = !c.holdRightMouseToLook || in.MouseDown(Input::MouseButton::Right);
            if (look) {
                const Vec2 d = in.MouseDelta();
                tf.rotationEuler.y -= d.x * c.lookSensitivity;  // yaw
                const f32 pitchDelta = d.y * c.lookSensitivity * (c.invertY ? 1.0f : -1.0f);
                tf.rotationEuler.x = std::clamp(tf.rotationEuler.x + pitchDelta, -89.0f, 89.0f);
            }

            // --- Move (keyboard), in the entity's own orientation ---
            const f32 fwdAxis = map.Axis(in, "MoveForward");
            const f32 rightAxis = map.Axis(in, "MoveRight");
            const f32 upAxis = map.Axis(in, "MoveUp");
            if (fwdAxis == 0.0f && rightAxis == 0.0f && upAxis == 0.0f) continue;

            const Mat4 world = tf.Matrix();
            Vec3 right = Normalize(Vec3(world.m[0], world.m[1], world.m[2]));
            Vec3 forward = Normalize(Vec3(-world.m[8], -world.m[9], -world.m[10]));
            Vec3 up(0.0f, 1.0f, 0.0f);  // world up, so Up/Down is always vertical
            if (c.moveOnGroundPlane) {
                forward = Normalize(Vec3(forward.x, 0.0f, forward.z));
                right = Normalize(Vec3(right.x, 0.0f, right.z));
            }

            const f32 speed =
                c.moveSpeed * (map.Action(in, "Sprint") ? c.sprintMultiplier : 1.0f);
            const Vec3 move =
                (forward * fwdAxis + right * rightAxis + up * upAxis) * (speed * dt);
            tf.position = tf.position + move;
        }
    }
};

}  // namespace

RegistrationSet RegisterBuiltinSceneSystems(SceneSystemRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register(std::make_unique<ControllerSystem>(), /*order*/ 100));
    return set;
}

}  // namespace Luma

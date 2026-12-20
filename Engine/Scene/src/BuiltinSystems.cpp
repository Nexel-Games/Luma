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

// Moves/rotates entities that carry a ControllerComponent from player input.
// Only Update (variable step) is implemented: mouse-look and free movement are
// frame-rate events, not fixed-step physics.
//
// A controller is applied only where the scene authors one: Play never attaches
// a default fly controller to the camera. The game view reflects the camera as
// authored, so editor-style right-click look / WASD fly never bleed into it. A
// developer makes the camera movable by adding a ControllerComponent (or a
// player-controlled character) themselves.
class ControllerSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Controller"; }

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

// Moves a camera so it trails a named target during Play (third-person / top-down),
// with optional target-space offset, look-at and frame-rate-independent smoothing.
// No parenting required: the camera's Transform is driven directly. Runs in Update
// after movement so it tracks the target's latest position.
class CameraFollowSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.CameraFollow"; }

    void Update(Scene& scene, f64 seconds) override {
        using namespace Math;
        auto& reg = scene.Registry();
        const f32 dt = std::clamp(static_cast<f32>(seconds), 0.0f, 0.1f);

        for (Entity e : reg.view<TransformComponent, CameraFollowComponent>()) {
            const CameraFollowComponent& f = reg.get<CameraFollowComponent>(e);
            if (!f.enabled || f.targetName.empty()) continue;

            const TransformComponent* targetTf = FindByName(reg, f.targetName);
            if (targetTf == nullptr) continue;
            TransformComponent& tf = reg.get<TransformComponent>(e);

            // Offset, optionally rotated by the target's yaw (RotateY convention).
            Vec3 off = f.offset;
            if (f.offsetInTargetSpace) {
                const f32 a = Radians(targetTf->rotationEuler.y);
                const f32 c = std::cos(a), s = std::sin(a);
                off = Vec3{off.x * c + off.z * s, off.y, -off.x * s + off.z * c};
            }
            const Vec3 desired = targetTf->position + off;

            // Frame-rate-independent exponential approach (snap when smoothing<=0).
            const f32 t = (f.positionSmoothing <= 0.0f || dt <= 0.0f)
                              ? 1.0f
                              : 1.0f - std::exp(-f.positionSmoothing * dt);
            tf.position = tf.position + (desired - tf.position) * t;

            if (f.lookAtTarget) {
                const Vec3 aim = targetTf->position + f.lookAtOffset;
                Vec3 d = aim - tf.position;
                const f32 len = std::sqrt(Dot(d, d));
                if (len > 1e-4f) {
                    d = d * (1.0f / len);
                    // Matches TransformComponent's RotateY(yaw)*RotateX(pitch) basis:
                    // forward = (-cosP*sinY, sinP, -cosP*cosY).
                    const f32 deg = 180.0f / kPi;
                    tf.rotationEuler.x = std::asin(std::clamp(d.y, -1.0f, 1.0f)) * deg;
                    tf.rotationEuler.y = std::atan2(-d.x, -d.z) * deg;
                    tf.rotationEuler.z = 0.0f;
                }
            }
        }
    }

private:
    static const TransformComponent* FindByName(entt::registry& reg, const std::string& name) {
        for (Entity e : reg.view<NameComponent, TransformComponent>()) {
            if (reg.get<NameComponent>(e).name == name) return &reg.get<TransformComponent>(e);
        }
        return nullptr;
    }
};

}  // namespace

RegistrationSet RegisterBuiltinSceneSystems(SceneSystemRegistry& registry) {
    RegistrationSet set;
    set.Add(registry.Register(std::make_unique<ControllerSystem>(), /*order*/ 100));
    set.Add(registry.Register(std::make_unique<CameraFollowSystem>(), /*order*/ 110));
    return set;
}

}  // namespace Luma

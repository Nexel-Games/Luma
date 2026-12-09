#include "Luma/Scene/SceneSystems.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <tuple>
#include "Luma/Core/Log.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/NavigationSceneSystem.h"
#include "Luma/Scene/BuiltinSystems.h"
#include "Luma/Scene/SceneSerializer.h"

namespace Luma {
namespace {

class AnimationPlayerSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.AnimationPlayer"; }

    void Update(Scene& scene, f64 seconds) override {
        if (!std::isfinite(seconds) || seconds < 0.0) {
            LUMA_USER_ERROR("Animation", "Animation system received an invalid delta time");
            return;
        }
        for (Entity entity : scene.Registry().view<AnimationPlayerComponent>()) {
            AnimationPlayerComponent& player =
                scene.Registry().get<AnimationPlayerComponent>(entity);
            if (!player.playing || player.clip.empty()) {
                continue;
            }
            if (!std::isfinite(player.speed) || !std::isfinite(player.timeSeconds)) {
                LUMA_USER_ERROR("Animation", "Invalid playback settings on entity {}",
                                entt::to_integral(entity));
                player.playing = false;
                continue;
            }
            const f64 nextTime = player.timeSeconds + seconds * player.speed;
            if (!std::isfinite(nextTime)) {
                LUMA_USER_ERROR("Animation", "Playback time overflow on entity {}",
                                entt::to_integral(entity));
                player.playing = false;
                continue;
            }
            player.timeSeconds = nextTime;
        }
    }
};

// The active camera's horizontal forward/right basis, for camera-relative
// character movement. Returns false when there is no usable camera (the caller
// then keeps legacy world-space input). The primary camera wins; otherwise the
// last camera seen. Mirrors the renderer's convention: forward = -Z column,
// right = +X column of the camera's world transform, flattened to the ground.
bool ActiveCameraGroundBasis(Scene& scene, Math::Vec3& forward, Math::Vec3& right) {
    auto& reg = scene.Registry();
    const TransformComponent* camTf = nullptr;
    for (Entity e : reg.view<CameraComponent, TransformComponent>()) {
        camTf = &reg.get<TransformComponent>(e);
        if (reg.get<CameraComponent>(e).primary) break;  // prefer primary; else last seen
    }
    if (!camTf) return false;
    const Math::Mat4 w = camTf->Matrix();
    Math::Vec3 f{-w.m[8], 0.0f, -w.m[10]};
    Math::Vec3 r{w.m[0], 0.0f, w.m[2]};
    const f32 fl = std::sqrt(f.x * f.x + f.z * f.z);
    const f32 rl = std::sqrt(r.x * r.x + r.z * r.z);
    if (fl < 1e-4f || rl < 1e-4f) return false;  // camera looking straight up/down
    forward = Math::Vec3{f.x / fl, 0.0f, f.z / fl};
    right = Math::Vec3{r.x / rl, 0.0f, r.z / rl};
    return true;
}

class CharacterControllerSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.CharacterController"; }

    void FixedUpdate(Scene& scene, f64 seconds) override {
        if (!std::isfinite(seconds) || seconds < 0.0) return;
        // Resolve the camera basis once per step; WASD becomes camera-relative so
        // "forward" is "away from the camera" for a real third-person feel.
        Math::Vec3 camForward{}, camRight{};
        const bool haveCamera = ActiveCameraGroundBasis(scene, camForward, camRight);
        for (Entity entity : scene.Registry().view<CharacterControllerComponent, TransformComponent>()) {
            auto& controller = scene.Registry().get<CharacterControllerComponent>(entity);
            auto& transform = scene.Registry().get<TransformComponent>(entity);
            if (!controller.playerControlled || !std::isfinite(controller.moveSpeed) ||
                controller.moveSpeed < 0.0f) continue;
            f32 forward = std::clamp(controller.inputForward, -1.0f, 1.0f);
            f32 right = std::clamp(controller.inputRight, -1.0f, 1.0f);
            const f32 magnitude = std::sqrt(forward * forward + right * right);
            if (magnitude > 1.0f) {
                forward /= magnitude;
                right /= magnitude;
            }
            // Legacy world axes (forward=+Z, right=+X) when there is no camera, so
            // existing scenes are unchanged; otherwise rotate into camera space.
            const Math::Vec3 wf = haveCamera ? camForward : Math::Vec3{0.0f, 0.0f, 1.0f};
            const Math::Vec3 wr = haveCamera ? camRight : Math::Vec3{1.0f, 0.0f, 0.0f};
            const Math::Vec3 move{wr.x * right + wf.x * forward, 0.0f,
                                  wr.z * right + wf.z * forward};
            // Publish the world-space move direction for this step. When a physics
            // system governs this capsule it consumes desiredMove (applying gravity
            // and collision) and owns the position; otherwise the simple mover
            // integrates the transform directly, as before (no collision).
            controller.desiredMove = move;
            if (!controller.physicsGoverned) {
                transform.position.x += move.x * controller.moveSpeed * static_cast<f32>(seconds);
                transform.position.z += move.z * controller.moveSpeed * static_cast<f32>(seconds);
            }
            // Face the movement direction (same convention as before, applied to
            // the resolved world-space move vector).
            if (magnitude > 0.0001f)
                transform.rotationEuler.y = std::atan2(move.x, move.z) * (180.0f / Math::kPi);
        }
    }
};

class NavigationSceneSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Navigation"; }
    void OnPlayBegin(Scene& scene) override { BuildNavigation(scene); }
    void OnPlayEnd(Scene& scene) override { ClearNavigation(scene); }
};

class PathFollowingSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.PathFollowing"; }
    void FixedUpdate(Scene& scene, f64 seconds) override {
        if (!std::isfinite(seconds) || seconds < 0.0) return;
        auto& registry = scene.Registry();
        for (auto [entity, agent, follower, transform] : registry.view<NavigationAgentComponent, PathFollowingComponent, TransformComponent>().each()) {
            if (!agent.moveRequested || follower.paused || !agent.hasValidPath) continue;
            if (follower.currentWaypoint >= agent.pathPoints.size()) {
                agent.moveRequested = false; agent.hasValidPath = false;
                agent.remainingDistance = 0.0f; agent.movementStatus = NavigationMovementStatus::Completed;
                continue;
            }
            const Math::Vec3 target = agent.pathPoints[follower.currentWaypoint];
            Math::Vec3 delta = target - transform.position;
            delta.y = 0.0f;
            const f32 distance = std::sqrt(Math::Dot(delta, delta));
            if (distance <= agent.acceptanceRadius) { ++follower.currentWaypoint; continue; }
            if (registry.all_of<CharacterControllerComponent>(entity)) {
                auto& movement = registry.get<CharacterControllerComponent>(entity);
                movement.inputRight = delta.x / distance;
                movement.inputForward = delta.z / distance;
                movement.moveSpeed = agent.maxMovementSpeed;
                movement.playerControlled = true; // accepts system-provided input
                agent.movementStatus = NavigationMovementStatus::Moving;
            } else {
                agent.movementStatus = NavigationMovementStatus::Failed;
                agent.moveRequested = false; agent.hasValidPath = false;
                continue;
            }
            agent.remainingDistance = distance;
            if (distance >= follower.lastRemainingDistance - 0.001f) follower.secondsWithoutProgress += static_cast<f32>(seconds);
            else follower.secondsWithoutProgress = 0.0f;
            follower.lastRemainingDistance = distance;
            if (follower.secondsWithoutProgress >= follower.stuckTimeout) {
                agent.movementStatus = NavigationMovementStatus::Failed;
                agent.moveRequested = false; agent.hasValidPath = false;
            }
        }
    }
};

// Spawns the player character for each Start Position actor at play start, so the
// authored scene never holds a placed character. Runs first (very low order) so
// the input / animation / physics systems' OnPlayBegin pick up the fresh actor.
// The character is built as serialized component data and instantiated through
// the component registry, keeping this decoupled from the Input / XGraph modules
// that own some of those components.
class StartPositionSpawnSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.StartPositionSpawn"; }

    void OnPlayBegin(Scene& scene) override {
        auto& reg = scene.Registry();
        struct Spawn { StartPositionComponent sp; Math::Vec3 pos; Math::Vec3 rot; };
        std::vector<Spawn> spawns;
        for (auto [e, sp, tc] : reg.view<StartPositionComponent, TransformComponent>().each()) {
            if (sp.spawnOnPlay && !sp.characterMesh.empty())
                spawns.push_back({sp, tc.position, tc.rotationEuler});
        }
        for (const Spawn& s : spawns) {
            const Entity ch = scene.CreateEntity("PlayerCharacter");
            SerialValue comps = SerialValue::MakeObject();
            comps["Transform"] = MakeTransform(s.pos, s.rot);

            SerialValue mesh = SerialValue::MakeObject();
            mesh["skeletal"] = true;
            mesh["mesh"] = s.sp.characterMesh;
            comps["MeshRenderer"] = std::move(mesh);

            if (!s.sp.animationBlueprint.empty()) {
                SerialValue abp = SerialValue::MakeObject();
                abp["blueprint"] = s.sp.animationBlueprint;
                abp["playing"] = true;
                abp["speed"] = 1.0;
                comps["AnimationBlueprint"] = std::move(abp);
            }

            SerialValue cc = SerialValue::MakeObject();
            cc["playerControlled"] = true;
            cc["moveSpeed"] = static_cast<f64>(s.sp.moveSpeed);
            cc["usePhysics"] = true;
            comps["CharacterController"] = std::move(cc);

            if (!s.sp.inputAsset.empty()) {
                SerialValue in = SerialValue::MakeObject();
                in["inputAsset"] = s.sp.inputAsset;
                in["defaultActionMap"] = s.sp.defaultActionMap;
                in["autoEnableInput"] = true;
                in["inputEnabled"] = true;
                comps["Input"] = std::move(in);
            }

            if (!s.sp.controllerGraph.empty()) {
                SerialValue xg = SerialValue::MakeObject();
                xg["graph"] = s.sp.controllerGraph;
                xg["enabled"] = true;
                xg["runOnBeginPlay"] = true;
                xg["runOnTick"] = true;
                comps["XGraph"] = std::move(xg);
            }

            SceneSerializer::ReadComponents(scene, ch, comps, nullptr);
        }
    }

private:
    static SerialValue MakeVec3(const Math::Vec3& v) {
        SerialValue a = SerialValue::MakeArray();
        a.PushBack(static_cast<f64>(v.x));
        a.PushBack(static_cast<f64>(v.y));
        a.PushBack(static_cast<f64>(v.z));
        return a;
    }
    static SerialValue MakeTransform(const Math::Vec3& pos, const Math::Vec3& rot) {
        SerialValue t = SerialValue::MakeObject();
        t["position"] = MakeVec3(pos);
        t["rotationEuler"] = MakeVec3(rot);
        t["scale"] = MakeVec3(Math::Vec3{1.0f, 1.0f, 1.0f});
        return t;
    }
};

}  // namespace

void SceneSystemRegistry::Entry::End(Scene& scene) {
    if (!std::erase(sessions, &scene)) return;
    try {
        system->OnPlayEnd(scene);
    } catch (const std::exception& e) {
        LUMA_LOG_ERROR("Scene", "System '{}' failed to stop: {}", id, e.what());
    } catch (...) {
        LUMA_LOG_ERROR("Scene", "System '{}' failed to stop with an unknown exception", id);
    }
}

RegistrationToken SceneSystemRegistry::Register(std::unique_ptr<ISceneSystem> system, i32 order,
                                               std::string* error) {
    auto reject = [&](std::string why) {
        if (error) *error = why;
        LUMA_LOG_ERROR("Scene", "{}", why);
        return RegistrationToken{};
    };
    if (!system) return reject("Missing scene system");
    const std::string id(system->Id());
    if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") != std::string::npos)
        return reject("Invalid scene system id: " + id);
    for (const auto& item : m_entries)
        if (item->id == id) return reject("Duplicate scene system: " + id);
    auto entry = std::make_shared<Entry>(Entry{std::move(system), id, order, {}});
    m_entries.push_back(entry);
    std::sort(m_entries.begin(), m_entries.end(), [](const auto& a, const auto& b) {
        return std::tie(a->order, a->id) < std::tie(b->order, b->id);
    });
    return RegistrationToken(m_alive, [this, weak = std::weak_ptr(entry)] {
        if (auto active = weak.lock()) {
            std::erase(m_entries, active);
            while (!active->sessions.empty()) active->End(*active->sessions.back());
        }
    });
}

bool SceneSystemRegistry::Contains(std::string_view id) const {
    for (const auto& item : m_entries) {
        if (item->id == id) return true;
    }
    return false;
}

SceneSystemRegistry& SceneSystems() {
    static SceneSystemRegistry registry;
    static RegistrationToken animationPlayer =
        registry.Register(std::make_unique<AnimationPlayerSystem>(), 0);
    static RegistrationToken characterController =
        registry.Register(std::make_unique<CharacterControllerSystem>(), 10);
    static RegistrationToken navigation =
        registry.Register(std::make_unique<NavigationSceneSystem>(), -10);
    static RegistrationToken pathFollowing =
        registry.Register(std::make_unique<PathFollowingSystem>(), 5);
    // Runs first so the input / animation / physics systems see the spawned actor.
    static RegistrationToken startPositionSpawn =
        registry.Register(std::make_unique<StartPositionSpawnSystem>(), -100);
    // Built-in systems register on first access, like any other client, so both
    // Play-in-Editor and the standalone runtime run them.
    static RegistrationSet builtins = RegisterBuiltinSceneSystems(registry);
    return registry;
}

bool SimulationSettings::Valid() const {
    return std::isfinite(fixedTimeStep) && fixedTimeStep >= 0.0001 && fixedTimeStep <= 1.0 &&
           maxSubsteps >= 1 && maxSubsteps <= 128;
}

bool SceneRunner::Begin(const Scene& authoring, SimulationSettings settings, std::string* error) {
    if (m_scene || !settings.Valid()) {
        if (error) *error = m_scene ? "Play is already running" : "Invalid simulation settings";
        return false;
    }
    auto copy = std::make_unique<Scene>();
    if (!SceneSerializer::Clone(authoring, *copy, error)) return false;
    m_scene = std::move(copy);
    m_settings = settings;
    m_accumulator = 0;
    m_paused = false;
    m_systems.assign(m_registry.m_entries.begin(), m_registry.m_entries.end());
    for (const auto& weak : m_systems) {
        if (auto entry = weak.lock()) {
            entry->sessions.push_back(m_scene.get());
            std::string failure;
            try {
                entry->system->OnPlayBegin(*m_scene);
            } catch (const std::exception& e) {
                failure = "System '" + entry->id + "' failed to start: " + e.what();
            } catch (...) {
                failure = "System '" + entry->id + "' failed to start with an unknown exception";
            }
            if (!failure.empty()) {
                if (error) *error = failure;
                LUMA_LOG_ERROR("Scene", "{}", failure);
                End();
                return false;
            }
        }
    }
    return true;
}

void SceneRunner::End() {
    if (!m_scene) return;
    for (auto it = m_systems.rbegin(); it != m_systems.rend(); ++it)
        if (auto entry = it->lock()) entry->End(*m_scene);
    m_systems.clear();
    m_scene.reset();
    m_paused = false;
}

bool SceneRunner::RunUpdate(f64 seconds, bool fixed) {
    for (const auto& weak : m_systems) {
        if (auto entry = weak.lock()) {
            try {
                if (fixed) entry->system->FixedUpdate(*m_scene, seconds);
                else entry->system->Update(*m_scene, seconds);
            } catch (const std::exception& e) {
                LUMA_USER_ERROR("Scene", "Play paused: system '{}' failed: {}", entry->id, e.what());
                m_paused = true;
                return false;
            } catch (...) {
                LUMA_USER_ERROR("Scene", "Play paused: system '{}' threw an unknown exception", entry->id);
                m_paused = true;
                return false;
            }
        }
    }
    return true;
}

void SceneRunner::Tick(f64 seconds) {
    if (!m_scene || m_paused || !std::isfinite(seconds) || seconds < 0) return;
    const f64 step = m_settings.fixedTimeStep;
    m_accumulator += seconds;
    for (i32 i = 0; i < m_settings.maxSubsteps && m_accumulator >= step; ++i) {
        if (!RunUpdate(step, true)) return;
        m_accumulator -= step;
    }
    if (m_accumulator >= step) m_accumulator = std::fmod(m_accumulator, step);
    RunUpdate(seconds, false);
}

void SceneRunner::SetPaused(bool paused) {
    if (m_scene) m_paused = paused;
}

void SceneRunner::Step() {
    if (m_scene && m_paused) {
        if (!RunUpdate(m_settings.fixedTimeStep, true)) return;
        RunUpdate(m_settings.fixedTimeStep, false);
    }
}

}  // namespace Luma

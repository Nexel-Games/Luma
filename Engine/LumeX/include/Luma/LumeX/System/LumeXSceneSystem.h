#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>

#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma::LumeX {

class LumeXSceneSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.LumeX"; }

    void OnPlayBegin(Scene& scene) override;
    void OnPlayEnd(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void Update(Scene& scene, f64 seconds) override;

    // Steps LumeX preview instances in Editor Authoring mode.
    void StepAuthoring(Scene& scene, f64 dt);
    void CollectRenderSprites(const Scene& scene, std::vector<RenderParticleSprite>& outSprites) const;
    static void CollectActiveSceneSprites(const Scene& scene,
                                          std::vector<RenderParticleSprite>& outSprites);
    // GPU-simulated emitters for the frame (SimulationTarget::GPU instances).
    void CollectGpuEmitters(const Scene& scene, std::vector<GpuEmitterParams>& out) const;
    static void CollectActiveSceneGpuEmitters(const Scene& scene,
                                              std::vector<GpuEmitterParams>& out);

    LumeXService* ServiceFor(const Scene& scene);

private:
    // What each entity's instance was spawned from, so a changed System Asset
    // or Template Preset (picker, drag-drop, undo) and a re-saved .lumex file
    // replace the running instance instead of leaving the old effect playing.
    struct TrackedInstance {
        InstanceHandle handle{};
        std::string systemAsset;
        std::string templatePreset;
        std::filesystem::path file;
        std::filesystem::file_time_type stamp{};
        u32 watchCountdown = 0;
    };
    using TrackedMap = std::unordered_map<Entity, TrackedInstance>;

    void SyncInstance(LumeXService& svc, TrackedMap& tracked, Entity e, LumeXComponent& comp,
                      const TransformComponent& tr, bool playMode);
    static void ReleaseStale(Scene& scene, LumeXService& svc, TrackedMap& tracked);

    std::unordered_map<const Scene*, LumeXService> m_services;
    std::unordered_map<const Scene*, TrackedMap> m_tracked;
};

LumeXSceneSystem* ActiveLumeXSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterLumeXSystem(SceneSystemRegistry& registry);

}  // namespace Luma::LumeX

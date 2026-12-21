#include "Luma/LumeX/System/LumeXSceneSystem.h"

#include <filesystem>

#include "Luma/LumeX/Assets/LumeXAssetLoader.h"
#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Scene/Components.h"

namespace Luma::LumeX {

namespace {
std::unordered_map<const Scene*, LumeXSceneSystem*>& ActiveMap() {
    static std::unordered_map<const Scene*, LumeXSceneSystem*> map;
    return map;
}
}  // namespace

LumeXSceneSystem* ActiveLumeniteLumeXLookup(Scene& scene) {
    auto& m = ActiveMap();
    auto it = m.find(&scene);
    return it != m.end() ? it->second : nullptr;
}

LumeXSceneSystem* ActiveLumeXSystem(Scene& scene) {
    return ActiveLumeniteLumeXLookup(scene);
}

RegistrationToken RegisterLumeXSystem(SceneSystemRegistry& registry) {
    return registry.Register(std::make_unique<LumeXSceneSystem>(), 110);
}

LumeXService* LumeXSceneSystem::ServiceFor(const Scene& scene) {
    auto it = m_services.find(&scene);
    return it != m_services.end() ? &it->second : nullptr;
}

namespace {
// Re-saving a .lumex in the LumeX editor hot-reloads placed instances; the
// file is polled every few authoring frames rather than stat'd every frame.
constexpr u32 kFileWatchInterval = 20;
}  // namespace

void LumeXSceneSystem::SyncInstance(LumeXService& svc, TrackedMap& tracked, Entity e,
                                    LumeXComponent& comp, const TransformComponent& tr,
                                    bool playMode) {
    TrackedInstance& slot = tracked[e];

    // An instance created elsewhere (scripting API) is adopted, not replaced.
    if (comp.runtimeHandle.IsValid() && !slot.handle.IsValid()) {
        slot.handle = comp.runtimeHandle;
        slot.systemAsset = comp.systemAsset;
        slot.templatePreset = comp.templatePreset;
        if (auto file = ResolveLumeXAssetFile(comp.systemAsset)) {
            std::error_code ec;
            slot.file = *file;
            slot.stamp = std::filesystem::last_write_time(*file, ec);
        }
    }

    bool respawn = !comp.runtimeHandle.IsValid() || comp.runtimeHandle != slot.handle ||
                   slot.systemAsset != comp.systemAsset ||
                   slot.templatePreset != comp.templatePreset;
    if (!respawn && !playMode && !comp.systemAsset.empty()) {
        if (slot.watchCountdown == 0) {
            slot.watchCountdown = kFileWatchInterval;
            // Re-resolve too: the asset may have been created or moved since.
            const auto file = ResolveLumeXAssetFile(comp.systemAsset);
            std::error_code ec;
            if (file.value_or(std::filesystem::path{}) != slot.file) {
                respawn = true;
            } else if (file && std::filesystem::last_write_time(*file, ec) != slot.stamp) {
                respawn = true;
            }
        } else {
            --slot.watchCountdown;
        }
    }
    if (!respawn) return;

    if (slot.handle.IsValid()) svc.DestroyInstance(slot.handle);
    if (comp.runtimeHandle.IsValid() && comp.runtimeHandle != slot.handle)
        svc.DestroyInstance(comp.runtimeHandle);

    SpawnDesc desc;
    std::filesystem::path file;
    desc.systemAsset = LoadLumeXComponentSystem(comp, &file);
    desc.systemAsset.warmupTime = comp.warmupSeconds;
    desc.systemAsset.randomSeed = comp.randomSeed;
    // The component's Max Particles / Looping drive template presets; an
    // authored asset keeps its own emitter settings (Niagara: the asset wins).
    if (file.empty() && !desc.systemAsset.emitters.empty()) {
        desc.systemAsset.emitters[0].maxParticles = comp.maxParticles;
        desc.systemAsset.emitters[0].looping = comp.looping;
    }
    desc.worldPosition = tr.position;
    desc.worldRotationEuler = tr.rotationEuler;
    desc.worldScale = tr.scale;
    desc.simulationTarget = comp.simulationTarget;
    desc.autoActivate = comp.autoActivate;
    desc.autoDestroy = playMode && comp.autoDestroy;
    desc.enablePooling = comp.enablePooling;
    desc.playbackRate = comp.playbackSpeed;
    desc.randomSeed = comp.randomSeed;
    ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);
    comp.runtimeHandle = svc.CreateInstance(desc);

    slot.handle = comp.runtimeHandle;
    slot.systemAsset = comp.systemAsset;
    slot.templatePreset = comp.templatePreset;
    slot.file = file;
    slot.watchCountdown = kFileWatchInterval;
    std::error_code ec;
    slot.stamp = file.empty() ? std::filesystem::file_time_type{}
                              : std::filesystem::last_write_time(file, ec);
}

// Destroys instances whose entity was deleted, lost its LumeX component or
// was disabled, so they stop simulating.
void LumeXSceneSystem::ReleaseStale(Scene& scene, LumeXService& svc, TrackedMap& tracked) {
    for (auto it = tracked.begin(); it != tracked.end();) {
        LumeXComponent* comp = scene.IsValid(it->first)
                                         ? scene.Registry().try_get<LumeXComponent>(it->first)
                                         : nullptr;
        if (!comp || !comp->enabled) {
            if (it->second.handle.IsValid()) svc.DestroyInstance(it->second.handle);
            if (comp) comp->runtimeHandle = {};
            it = tracked.erase(it);
        } else {
            ++it;
        }
    }
}

void LumeXSceneSystem::OnPlayBegin(Scene& scene) {
    auto& svc = m_services[&scene];
    auto& tracked = m_tracked[&scene];
    ActiveMap()[&scene] = this;

    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        if (!comp.enabled) continue;
        comp.runtimeHandle = {};  // play scene is a copy: never adopt editor handles
        SyncInstance(svc, tracked, e, comp, view.get<TransformComponent>(e), true);
        svc.SyncParameterOverrides(comp.runtimeHandle, comp.userParameters.values);
        svc.SetQualityLevel(comp.runtimeHandle, comp.qualityLevel);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
    }
}

void LumeXSceneSystem::OnPlayEnd(Scene& scene) {
    m_services.erase(&scene);
    m_tracked.erase(&scene);
    auto& m = ActiveMap();
    if (auto it = m.find(&scene); it != m.end() && it->second == this) m.erase(it);
}

void LumeXSceneSystem::FixedUpdate(Scene& scene, f64 seconds) {
    auto it = m_services.find(&scene);
    if (it == m_services.end()) return;
    LumeXService& svc = it->second;
    auto& tracked = m_tracked[&scene];

    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        const auto& tr = view.get<TransformComponent>(e);
        if (!comp.enabled) continue;
        // Gameplay may swap the asset at runtime (SetAsset); a one-shot that
        // auto-destroyed stays gone until its asset changes.
        if (comp.runtimeHandle.IsValid() || tracked.find(e) == tracked.end() ||
            tracked[e].systemAsset != comp.systemAsset ||
            tracked[e].templatePreset != comp.templatePreset)
            SyncInstance(svc, tracked, e, comp, tr, true);
        if (!comp.runtimeHandle.IsValid()) continue;
        svc.SetWorldTransform(comp.runtimeHandle, tr.position, tr.rotationEuler, tr.scale);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
        svc.SetPlaybackRate(comp.runtimeHandle, comp.playbackSpeed);
        svc.SyncParameterOverrides(comp.runtimeHandle, comp.userParameters.values);
    }
    ReleaseStale(scene, svc, tracked);

    svc.Tick(static_cast<f32>(seconds));

    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        if (!comp.runtimeHandle.IsValid()) continue;
        const auto st = svc.GetStatistics(comp.runtimeHandle);
        comp.activeParticles = st.activeParticles;
        comp.activeEmitters = st.activeEmitters;
    }
}

void LumeXSceneSystem::Update(Scene& /*scene*/, f64 /*seconds*/) {}

void LumeXSceneSystem::StepAuthoring(Scene& scene, f64 dt) {
    auto& svc = m_services[&scene];
    auto& tracked = m_tracked[&scene];
    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        const auto& tr = view.get<TransformComponent>(e);
        if (!comp.enabled) continue;
        SyncInstance(svc, tracked, e, comp, tr, false);
        svc.SetWorldTransform(comp.runtimeHandle, tr.position, tr.rotationEuler, tr.scale);
        svc.SetQualityLevel(comp.runtimeHandle, comp.qualityLevel);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
        svc.SetPlaybackRate(comp.runtimeHandle, comp.playbackSpeed);
        svc.SyncParameterOverrides(comp.runtimeHandle, comp.userParameters.values);
    }
    ReleaseStale(scene, svc, tracked);
    svc.Tick(static_cast<f32>(dt));
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        if (!comp.runtimeHandle.IsValid()) continue;
        const auto st = svc.GetStatistics(comp.runtimeHandle);
        comp.activeParticles = st.activeParticles;
        comp.activeEmitters = st.activeEmitters;
    }
}

void LumeXSceneSystem::CollectRenderSprites(const Scene& scene,
                                            std::vector<RenderParticleSprite>& outSprites) const {
    auto it = m_services.find(&scene);
    if (it == m_services.end()) return;
    const LumeXService& svc = it->second;
    auto view = scene.Registry().view<const LumeXComponent>();
    for (Entity e : view) {
        const auto& comp = view.get<const LumeXComponent>(e);
        if (!comp.enabled || !comp.visible || !comp.runtimeHandle.IsValid()) continue;
        svc.CollectRenderSprites(comp.runtimeHandle, outSprites);
    }
}

void LumeXSceneSystem::CollectActiveSceneSprites(const Scene& scene,
                                                 std::vector<RenderParticleSprite>& outSprites) {
    if (const auto* sys = ActiveLumeniteLumeXLookup(const_cast<Scene&>(scene))) {
        sys->CollectRenderSprites(scene, outSprites);
    }
}

void LumeXSceneSystem::CollectGpuEmitters(const Scene& scene,
                                          std::vector<GpuEmitterParams>& out) const {
    auto it = m_services.find(&scene);
    if (it == m_services.end()) return;
    const LumeXService& svc = it->second;
    auto view = scene.Registry().view<const LumeXComponent>();
    for (Entity e : view) {
        const auto& comp = view.get<const LumeXComponent>(e);
        if (!comp.enabled || !comp.visible || !comp.runtimeHandle.IsValid()) continue;
        svc.CollectGpuEmitters(comp.runtimeHandle, out);
    }
}

void LumeXSceneSystem::CollectActiveSceneGpuEmitters(const Scene& scene,
                                                     std::vector<GpuEmitterParams>& out) {
    if (const auto* sys = ActiveLumeniteLumeXLookup(const_cast<Scene&>(scene))) {
        sys->CollectGpuEmitters(scene, out);
    }
}

}  // namespace Luma::LumeX

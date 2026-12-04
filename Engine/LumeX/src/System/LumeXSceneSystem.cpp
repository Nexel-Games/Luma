#include "Luma/LumeX/System/LumeXSceneSystem.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "Luma/LumeX/Components/LumeXComponents.h"
#include "Luma/Scene/Components.h"
#include "Luma/Serialization/Json.h"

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

void LumeXSceneSystem::OnPlayBegin(Scene& scene) {
    auto& svc = m_services[&scene];
    ActiveMap()[&scene] = this;

    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        const auto& tr = view.get<TransformComponent>(e);
        if (!comp.enabled) continue;

        SpawnDesc desc;
        bool loadedAsset = false;
        if (!comp.systemAsset.empty() && std::filesystem::exists(comp.systemAsset)) {
            std::ifstream in(comp.systemAsset, std::ios::binary);
            if (in) {
                std::ostringstream ss;
                ss << in.rdbuf();
                std::string err;
                if (auto parsed = ParseJson(ss.str(), &err)) {
                    loadedAsset = LumeXSystemAsset::Deserialize(*parsed, desc.systemAsset);
                }
            }
        }
        if (!loadedAsset) {
            desc.systemAsset = LumeXSystemAsset::MakeTemplate(
                comp.templatePreset.empty() ? std::string_view{"FX_Fire"}
                                            : std::string_view{comp.templatePreset});
        }
        desc.systemAsset.warmupTime = comp.warmupSeconds;
        desc.systemAsset.randomSeed = comp.randomSeed;
        if (!desc.systemAsset.emitters.empty()) {
            desc.systemAsset.emitters[0].maxParticles = comp.maxParticles;
            desc.systemAsset.emitters[0].looping = comp.looping;
        }
        desc.worldPosition = tr.position;
        desc.worldRotationEuler = tr.rotationEuler;
        desc.worldScale = tr.scale;
        desc.simulationTarget = comp.simulationTarget;
        desc.autoActivate = comp.autoActivate;
        desc.autoDestroy = comp.autoDestroy;
        desc.enablePooling = comp.enablePooling;
        desc.playbackRate = comp.playbackSpeed;
        desc.randomSeed = comp.randomSeed;
        ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);
        comp.runtimeHandle = svc.CreateInstance(desc);
        svc.SetQualityLevel(comp.runtimeHandle, comp.qualityLevel);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
    }
}

void LumeXSceneSystem::OnPlayEnd(Scene& scene) {
    m_services.erase(&scene);
    auto& m = ActiveMap();
    if (auto it = m.find(&scene); it != m.end() && it->second == this) m.erase(it);
}

void LumeXSceneSystem::FixedUpdate(Scene& scene, f64 seconds) {
    auto it = m_services.find(&scene);
    if (it == m_services.end()) return;
    LumeXService& svc = it->second;

    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        const auto& tr = view.get<TransformComponent>(e);
        if (!comp.runtimeHandle.IsValid()) continue;
        svc.SetWorldTransform(comp.runtimeHandle, tr.position, tr.rotationEuler, tr.scale);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
    }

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
    auto view = scene.Registry().view<LumeXComponent, TransformComponent>();
    for (Entity e : view) {
        auto& comp = view.get<LumeXComponent>(e);
        const auto& tr = view.get<TransformComponent>(e);
        if (!comp.enabled) continue;
        if (!comp.runtimeHandle.IsValid()) {
            SpawnDesc desc;
            bool loadedAsset = false;
            if (!comp.systemAsset.empty() && std::filesystem::exists(comp.systemAsset)) {
                std::ifstream in(comp.systemAsset, std::ios::binary);
                if (in) {
                    std::ostringstream ss;
                    ss << in.rdbuf();
                    std::string err;
                    if (auto parsed = ParseJson(ss.str(), &err)) {
                        loadedAsset = LumeXSystemAsset::Deserialize(*parsed, desc.systemAsset);
                    }
                }
            }
            if (!loadedAsset) {
                desc.systemAsset = LumeXSystemAsset::MakeTemplate(
                    comp.templatePreset.empty() ? std::string_view{"FX_Fire"}
                                                : std::string_view{comp.templatePreset});
            }
            desc.systemAsset.warmupTime = comp.warmupSeconds;
            desc.systemAsset.randomSeed = comp.randomSeed;
            desc.worldPosition = tr.position;
            desc.worldRotationEuler = tr.rotationEuler;
            desc.worldScale = tr.scale;
            desc.simulationTarget = comp.simulationTarget;
            desc.autoActivate = comp.autoActivate;
            desc.autoDestroy = false;
            desc.enablePooling = comp.enablePooling;
            desc.playbackRate = comp.playbackSpeed;
            desc.randomSeed = comp.randomSeed;
            ResolveLumeXVectorFields(desc.systemAsset, desc.resolvedVectorFields);
            comp.runtimeHandle = svc.CreateInstance(desc);
        }
        svc.SetWorldTransform(comp.runtimeHandle, tr.position, tr.rotationEuler, tr.scale);
        svc.SetQualityLevel(comp.runtimeHandle, comp.qualityLevel);
        svc.SetVisibility(comp.runtimeHandle, comp.visible);
    }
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

}  // namespace Luma::LumeX

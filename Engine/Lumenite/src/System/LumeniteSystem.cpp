#include "Luma/Lumenite/System/LumeniteSystem.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "Luma/Scene/Components.h"

namespace Luma::Lumenite {

namespace {

constexpr f32 kPi = 3.14159265358979323846f;

std::unordered_map<const Scene*, LumeniteSystem*>& ActiveMap() {
    static std::unordered_map<const Scene*, LumeniteSystem*> map;
    return map;
}

bool& HardwareRTSupportedFlag() {
    static bool supported = false;
    return supported;
}

std::string& HardwareDeviceName() {
    static std::string name = "Software Radiance Probes / Vulkan Compute";
    return name;
}

u64 HashBytes(const void* data, usize size, u64 seed = 14695981039346656037ull) {
    const auto* bytes = static_cast<const u8*>(data);
    u64 h = seed;
    for (usize i = 0; i < size; ++i) {
        h ^= static_cast<u64>(bytes[i]);
        h *= 1099511628211ull;
    }
    return h;
}

u64 HashEntityState(const TransformComponent& tr, const MeshRendererComponent* mr, const LightComponent* lc) {
    u64 h = HashBytes(&tr.position, sizeof(tr.position));
    h = HashBytes(&tr.rotationEuler, sizeof(tr.rotationEuler), h);
    h = HashBytes(&tr.scale, sizeof(tr.scale), h);
    if (mr) {
        h = HashBytes(&mr->primitive, sizeof(mr->primitive), h);
        h = HashBytes(&mr->affectGI, sizeof(mr->affectGI), h);
        h = HashBytes(&mr->emissiveGIBoost, sizeof(mr->emissiveGIBoost), h);
        if (!mr->mesh.empty()) h = HashBytes(mr->mesh.data(), mr->mesh.size(), h);
        for (const auto& mat : mr->materials) {
            if (!mat.empty()) h = HashBytes(mat.data(), mat.size(), h);
        }
    }
    if (lc) {
        h = HashBytes(&lc->type, sizeof(lc->type), h);
        h = HashBytes(&lc->color, sizeof(lc->color), h);
        h = HashBytes(&lc->intensity, sizeof(lc->intensity), h);
        h = HashBytes(&lc->attenuationRadius, sizeof(lc->attenuationRadius), h);
        h = HashBytes(&lc->affectGI, sizeof(lc->affectGI), h);
        h = HashBytes(&lc->indirectLightingIntensity, sizeof(lc->indirectLightingIntensity), h);
    }
    return h;
}

struct SurfaceProxy {
    Math::Vec3 minB;
    Math::Vec3 maxB;
    Math::Vec3 albedo{0.75f, 0.75f, 0.75f};
    Math::Vec3 emissive{0.0f, 0.0f, 0.0f};
};

struct LightProxy {
    LightType type = LightType::Point;
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 direction{0.0f, -1.0f, 0.0f};
    Math::Vec3 color{1.0f, 1.0f, 1.0f};
    f32 intensity = 1.0f;
    f32 radius = 14.0f;
    f32 cosOuter = 0.7f;
    bool castShadows = true;
};

bool IntersectRayAABB(const Math::Vec3& ro, const Math::Vec3& rd,
                      const Math::Vec3& minB, const Math::Vec3& maxB,
                      f32 maxT, f32& outT, Math::Vec3& outNormal) {
    f32 tMin = 0.001f;
    f32 tMax = maxT;
    Math::Vec3 hitNormal{0.0f, 0.0f, 0.0f};

    for (int axis = 0; axis < 3; ++axis) {
        const f32 o = (&ro.x)[axis];
        const f32 d = (&rd.x)[axis];
        const f32 bMin = (&minB.x)[axis];
        const f32 bMax = (&maxB.x)[axis];

        if (std::abs(d) < 1e-6f) {
            if (o < bMin || o > bMax) return false;
            continue;
        }
        const f32 invD = 1.0f / d;
        f32 t1 = (bMin - o) * invD;
        f32 t2 = (bMax - o) * invD;
        f32 sign = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            sign = 1.0f;
        }
        if (t1 > tMin) {
            tMin = t1;
            hitNormal = {0.0f, 0.0f, 0.0f};
            (&hitNormal.x)[axis] = sign;
        }
        tMax = std::min(tMax, t2);
        if (tMin > tMax) return false;
    }

    if (tMin <= 0.001f || tMin >= maxT) return false;
    outT = tMin;
    outNormal = hitNormal;
    return true;
}

bool IsOccluded(const std::vector<SurfaceProxy>& surfaces, const Math::Vec3& origin,
                const Math::Vec3& dir, f32 maxDist) {
    for (const auto& s : surfaces) {
        f32 t = 0.0f;
        Math::Vec3 n;
        if (IntersectRayAABB(origin, dir, s.minB, s.maxB, maxDist, t, n)) {
            return true;
        }
    }
    return false;
}

bool IsExcludedPoint(const Scene& scene, const Math::Vec3& pt, bool checkProbes, bool checkDiffuse) {
    auto view = scene.Registry().view<const LumeniteExclusionVolumeComponent, const TransformComponent>();
    for (Entity e : view) {
        const auto& ex = view.get<const LumeniteExclusionVolumeComponent>(e);
        const auto& tr = view.get<const TransformComponent>(e);
        if (!ex.active) continue;
        if (checkProbes && !ex.excludeProbes) continue;
        if (checkDiffuse && !ex.excludeIndirectDiffuse) continue;
        if (std::abs(pt.x - tr.position.x) <= ex.halfExtents.x &&
            std::abs(pt.y - tr.position.y) <= ex.halfExtents.y &&
            std::abs(pt.z - tr.position.z) <= ex.halfExtents.z) {
            return true;
        }
    }
    return false;
}

u32 RayCountForQuality(LumeniteQuality q) {
    switch (q) {
        case LumeniteQuality::Low: return 8;
        case LumeniteQuality::Medium: return 16;
        case LumeniteQuality::High: return 24;
        case LumeniteQuality::Epic: return 32;
        case LumeniteQuality::Cinematic: return 48;
    }
    return 24;
}

Math::Vec3 FibonacciSphereDir(u32 idx, u32 total) {
    const f32 goldenAngle = kPi * (3.0f - std::sqrt(5.0f));
    const f32 y = 1.0f - (static_cast<f32>(idx) + 0.5f) / static_cast<f32>(std::max(1u, total)) * 2.0f;
    const f32 r = std::sqrt(std::max(0.0f, 1.0f - y * y));
    const f32 theta = goldenAngle * static_cast<f32>(idx);
    return {std::cos(theta) * r, y, std::sin(theta) * r};
}

}  // namespace

LumeniteSystem* ActiveLumeniteSystem(Scene& scene) {
    auto& m = ActiveMap();
    auto it = m.find(&scene);
    return it != m.end() ? it->second : nullptr;
}

RegistrationToken RegisterLumeniteSystem(SceneSystemRegistry& registry) {
    return registry.Register(std::make_unique<LumeniteSystem>(), 120);
}

LumeniteSystem::SceneState& LumeniteSystem::StateFor(const Scene& scene) {
    static std::unordered_map<const Scene*, SceneState> states;
    return states[&scene];
}

LumeniteCapabilities LumeniteSystem::QueryCapabilities() {
    LumeniteCapabilities caps;
    caps.hardwareRayTracingSupported = HardwareRTSupportedFlag();
    caps.computeShadersSupported = true;
    caps.probeVolumesSupported = true;
    caps.screenSpaceGISupported = true;
    caps.deviceName = HardwareDeviceName();
    return caps;
}

void LumeniteSystem::SetHardwareRayTracingSupported(bool supported, std::string deviceName) {
    HardwareRTSupportedFlag() = supported;
    if (!deviceName.empty()) HardwareDeviceName() = std::move(deviceName);
}

void LumeniteSystem::SetViewPosition(const Scene& scene, Math::Vec3 position) {
    StateFor(scene).viewPosition = position;
}

namespace {
struct VolumeSelection {
    Entity actor = kNullEntity;
    i32 priority = 0;
    float weight = 0;
};

VolumeSelection SelectVolume(const Scene& scene, Math::Vec3 eye) {
    VolumeSelection result;
    const auto view = scene.Registry().view<const LumeniteVolumeComponent, const TransformComponent>();
    for (Entity e : view) {
        const auto& volume = view.get<const LumeniteVolumeComponent>(e);
        if (!volume.enabled) continue;
        float weight = 1;
        if (!volume.infiniteExtent) {
            const auto& transform = view.get<const TransformComponent>(e);
            const auto axes = transform.Matrix();
            const auto delta = eye - transform.position;
            float distanceSquared = 0;
            for (int axis = 0; axis < 3; ++axis) {
                const Math::Vec3 basis{axes.m[4*axis], axes.m[4*axis+1], axes.m[4*axis+2]};
                const float scale = std::sqrt(Math::Dot(basis, basis));
                if (scale < 1e-6f) { weight = 0; break; }
                const float half[] = {volume.halfExtents.x, volume.halfExtents.y, volume.halfExtents.z};
                const float outside = std::max(0.0f, std::abs(Math::Dot(delta, basis)) / scale - std::abs(half[axis])*scale);
                distanceSquared += outside * outside;
            }
            if (distanceSquared > 0) weight *= std::max(0.f, 1.f - std::sqrt(distanceSquared) / std::max(1e-6f, volume.blendRadius));
        }
        if (weight <= 0) continue;
        if (result.actor == kNullEntity || volume.priority > result.priority ||
            (volume.priority == result.priority && (weight > result.weight ||
             (weight == result.weight && entt::to_integral(e) < entt::to_integral(result.actor))))) {
            result = {e, volume.priority, weight};
        }
    }
    return result;
}
}

LumeniteSettingsComponent LumeniteSystem::ResolveSettings(const Scene& scene) {
    LumeniteSettingsComponent s;
    const auto& registry = scene.Registry();
    auto globals = registry.view<const LumeniteSettingsComponent>(entt::exclude<LumeniteVolumeComponent>);
    for (Entity e : globals) {
        s = globals.get<const LumeniteSettingsComponent>(e);
        break;
    }
    const auto selection = SelectVolume(scene, StateFor(scene).viewPosition);
    if (selection.actor != kNullEntity) {
        const auto& volume = registry.get<LumeniteVolumeComponent>(selection.actor);
        const float baseIntensity = s.indirectLightingIntensity;
        const float baseDistance = s.indirectLightingDistance;
        if (const auto* local = registry.try_get<LumeniteSettingsComponent>(selection.actor)) s = *local;
        const float targetIntensity = s.indirectLightingIntensity * volume.indirectLightingIntensity;
        const float targetDistance = s.indirectLightingDistance * volume.indirectLightingDistance / LumeniteVolumeComponent{}.indirectLightingDistance;
        s.indirectLightingIntensity = baseIntensity + (targetIntensity-baseIntensity)*selection.weight;
        s.indirectLightingDistance = baseDistance + (targetDistance-baseDistance)*selection.weight;
    } else if (globals.begin() == globals.end() && !registry.view<const LumeniteVolumeComponent>().empty()) {
        s.giEnabled = false;
    }

    const LumeniteProbeVolumeComponent defaults;
    auto probeView = registry.view<const LumeniteProbeVolumeComponent>();
    for (Entity e : probeView) {
        const auto& probe = probeView.get<const LumeniteProbeVolumeComponent>(e);
        if (!probe.enabled) continue;
        s.probeSpacing = std::clamp(s.probeSpacing * probe.probeSpacing / defaults.probeSpacing, 0.5f, 25.f);
        s.maxTraceDistance = std::clamp(s.maxTraceDistance * probe.maxTraceDistance / defaults.maxTraceDistance, 1.f, 500.f);
        s.updateBudget = static_cast<u32>(std::clamp(static_cast<float>(s.updateBudget) * probe.updateBudget / defaults.updateBudget, 1.f, 4096.f));
        s.dynamicGeometryParticipation &= probe.dynamicGeometryParticipation;
        s.emissiveContribution *= probe.emissiveContribution;
        break;
    }

    // Apply PostProcessComponent GI overrides if present
    const PostProcessComponent* bestPP = nullptr;
    auto ppView = scene.Registry().view<const PostProcessComponent>();
    for (Entity e : ppView) {
        const auto& pp = ppView.get<const PostProcessComponent>(e);
        if (pp.enabled && (!bestPP || pp.priority > bestPP->priority)) bestPP = &pp;
    }
    if (bestPP) {
        if (!bestPP->lumeniteGIEnabled) s.giEnabled = false;
        s.indirectLightingIntensity *= bestPP->lumeniteIndirectIntensity;
    }

    return s;
}

bool LumeniteSystem::SetGIEnabled(Scene& scene, bool enabled) {
    auto view = scene.Registry().view<LumeniteSettingsComponent>();
    bool found = false;
    for (Entity e : view) {
        view.get<LumeniteSettingsComponent>(e).giEnabled = enabled;
        found = true;
    }
    if (!found) {
        Entity e = scene.CreateEntity("LumeniteSettings");
        scene.Registry().emplace<LumeniteSettingsComponent>(e).giEnabled = enabled;
    }
    return true;
}

bool LumeniteSystem::IsGIEnabled(const Scene& scene) {
    return ResolveSettings(scene).giEnabled;
}

bool LumeniteSystem::SetReflectionsEnabled(Scene& scene, bool enabled) {
    auto view = scene.Registry().view<LumeniteSettingsComponent>();
    bool found = false;
    for (Entity e : view) {
        view.get<LumeniteSettingsComponent>(e).reflectionsEnabled = enabled;
        found = true;
    }
    if (!found) {
        Entity e = scene.CreateEntity("LumeniteSettings");
        scene.Registry().emplace<LumeniteSettingsComponent>(e).reflectionsEnabled = enabled;
    }
    return true;
}

bool LumeniteSystem::IsReflectionsEnabled(const Scene& scene) {
    return ResolveSettings(scene).reflectionsEnabled;
}

bool LumeniteSystem::SetQuality(Scene& scene, LumeniteQuality quality) {
    auto view = scene.Registry().view<LumeniteSettingsComponent>();
    bool found = false;
    for (Entity e : view) {
        auto& s = view.get<LumeniteSettingsComponent>(e);
        s.quality = quality;
        switch (quality) {
            case LumeniteQuality::Low:
                s.giResolutionScale = 0.25f;
                s.updateBudget = 32;
                break;
            case LumeniteQuality::Medium:
                s.giResolutionScale = 0.5f;
                s.updateBudget = 48;
                break;
            case LumeniteQuality::High:
                s.giResolutionScale = 0.5f;
                s.updateBudget = 64;
                break;
            case LumeniteQuality::Epic:
                s.giResolutionScale = 0.75f;
                s.updateBudget = 128;
                break;
            case LumeniteQuality::Cinematic:
                s.giResolutionScale = 1.0f;
                s.updateBudget = 256;
                break;
        }
        found = true;
    }
    if (!found) {
        Entity e = scene.CreateEntity("LumeniteSettings");
        scene.Registry().emplace<LumeniteSettingsComponent>(e);
        SetQuality(scene, quality);
    }
    InvalidateAll(scene);
    return true;
}

LumeniteQuality LumeniteSystem::GetQuality(const Scene& scene) {
    return ResolveSettings(scene).quality;
}

bool LumeniteSystem::SetIndirectLightingIntensity(Scene& scene, f32 intensity) {
    const f32 clamped = std::max(0.0f, intensity);
    auto view = scene.Registry().view<LumeniteSettingsComponent>();
    bool found = false;
    for (Entity e : view) {
        view.get<LumeniteSettingsComponent>(e).indirectLightingIntensity = clamped;
        found = true;
    }
    if (!found) {
        Entity e = scene.CreateEntity("LumeniteSettings");
        scene.Registry().emplace<LumeniteSettingsComponent>(e).indirectLightingIntensity = clamped;
    }
    return true;
}

bool LumeniteSystem::SetDebugMode(Scene& scene, LumeniteDebugMode mode) {
    auto view = scene.Registry().view<LumeniteSettingsComponent>();
    bool found = false;
    for (Entity e : view) {
        view.get<LumeniteSettingsComponent>(e).debugMode = mode;
        found = true;
    }
    if (!found) {
        Entity e = scene.CreateEntity("LumeniteSettings");
        scene.Registry().emplace<LumeniteSettingsComponent>(e).debugMode = mode;
    }
    return true;
}

void LumeniteSystem::InvalidateRegion(Scene& scene, const Math::Vec3& minBounds, const Math::Vec3& maxBounds) {
    SceneState& state = StateFor(scene);
    DirtyBox box;
    box.minB = {std::min(minBounds.x, maxBounds.x), std::min(minBounds.y, maxBounds.y),
                std::min(minBounds.z, maxBounds.z)};
    box.maxB = {std::max(minBounds.x, maxBounds.x), std::max(minBounds.y, maxBounds.y),
                std::max(minBounds.z, maxBounds.z)};
    state.dirtyRegions.push_back(box);

    for (auto& p : state.probes) {
        if (p.position.x >= box.minB.x && p.position.x <= box.maxB.x &&
            p.position.y >= box.minB.y && p.position.y <= box.maxB.y &&
            p.position.z >= box.minB.z && p.position.z <= box.maxB.z) {
            p.dirty = true;
        }
    }
}

void LumeniteSystem::InvalidateAll(Scene& scene) {
    SceneState& state = StateFor(scene);
    for (auto& p : state.probes) p.dirty = true;
}

bool LumeniteSystem::RequestRefresh(Scene& scene, f32 budgetHint) {
    SceneState& state = StateFor(scene);
    state.budgetMultiplier = std::clamp(budgetHint, 0.1f, 16.0f);
    InvalidateAll(scene);
    return true;
}

void LumeniteSystem::SetSurfaceAppearance(Scene& scene, Entity entity, const LumeniteSurfaceOverride& surface) {
    if (!scene.Registry().valid(entity)) return;
    SceneState& state = StateFor(scene);
    state.surfaceOverrides[static_cast<u32>(entity)] = surface;
    InvalidateAll(scene);
}

LumeniteDiagnostics LumeniteSystem::GetDiagnostics(const Scene& scene) {
    return StateFor(scene).diagnostics;
}

void LumeniteSystem::EnsureProbeGrid(const Scene& scene, SceneState& state,
                                     const LumeniteSettingsComponent& settings) {
    Math::Vec3 volCenter{0.0f, 2.0f, 0.0f};
    Math::Vec3 volHalfExtents{15.0f, 8.0f, 15.0f};
    f32 spacing = std::max(0.5f, settings.probeSpacing);
    bool hasProbeVol = false;

    auto pvView = scene.Registry().view<const LumeniteProbeVolumeComponent, const TransformComponent>();
    for (Entity e : pvView) {
        const auto& pv = pvView.get<const LumeniteProbeVolumeComponent>(e);
        if (!pv.enabled) continue;
        const auto& tr = pvView.get<const TransformComponent>(e);
        volCenter = tr.position;
        volHalfExtents = pv.halfExtents;
        // Spacing already includes the active settings and probe-volume controls.
        hasProbeVol = true;
        break;
    }

    if (!hasProbeVol) {
        const auto selected = SelectVolume(scene, state.viewPosition);
        if (selected.actor != kNullEntity) {
            const auto& volume = scene.Registry().get<LumeniteVolumeComponent>(selected.actor);
            if (!volume.infiniteExtent) {
                volCenter = scene.Registry().get<TransformComponent>(selected.actor).position;
                volHalfExtents = volume.halfExtents;
            }
        }
    }

    const u32 dx = std::clamp(static_cast<u32>(std::ceil((volHalfExtents.x * 2.0f) / spacing)) + 1u, 2u, 24u);
    const u32 dy = std::clamp(static_cast<u32>(std::ceil((volHalfExtents.y * 2.0f) / spacing)) + 1u, 2u, 16u);
    const u32 dz = std::clamp(static_cast<u32>(std::ceil((volHalfExtents.z * 2.0f) / spacing)) + 1u, 2u, 24u);
    const Math::Vec3 origin = volCenter - Math::Vec3{
        0.5f * static_cast<f32>(dx - 1) * spacing,
        0.5f * static_cast<f32>(dy - 1) * spacing,
        0.5f * static_cast<f32>(dz - 1) * spacing,
    };

    const bool gridChanged = !state.initialized || state.dimX != dx || state.dimY != dy || state.dimZ != dz ||
                             std::abs(state.spacing - spacing) > 1e-3f ||
                             std::abs(state.origin.x - origin.x) > 1e-3f ||
                             std::abs(state.origin.y - origin.y) > 1e-3f ||
                             std::abs(state.origin.z - origin.z) > 1e-3f;
    if (!gridChanged) return;

    state.initialized = true;
    state.origin = origin;
    state.spacing = spacing;
    state.dimX = dx;
    state.dimY = dy;
    state.dimZ = dz;
    state.probes.clear();
    state.probes.resize(static_cast<usize>(dx) * dy * dz);

    for (u32 z = 0; z < dz; ++z) {
        for (u32 y = 0; y < dy; ++y) {
            for (u32 x = 0; x < dx; ++x) {
                const usize idx = (static_cast<usize>(z) * dy + y) * dx + x;
                Probe& p = state.probes[idx];
                p.position = origin + Math::Vec3{
                    static_cast<f32>(x) * spacing,
                    static_cast<f32>(y) * spacing,
                    static_cast<f32>(z) * spacing,
                };
                p.valid = !IsExcludedPoint(scene, p.position, true, false);
                p.dirty = p.valid;
            }
        }
    }
}

void LumeniteSystem::DetectSceneChanges(const Scene& scene, SceneState& state,
                                        const LumeniteSettingsComponent& settings) {
    const f32 pad = std::max(2.0f, settings.maxTraceDistance * 0.5f);
    auto trView = scene.Registry().view<const TransformComponent>();
    for (Entity e : trView) {
        const auto& tr = trView.get<const TransformComponent>(e);
        const auto* mr = scene.Registry().try_get<MeshRendererComponent>(e);
        const auto* lc = scene.Registry().try_get<LightComponent>(e);
        if (!mr && !lc) continue;
        if (mr && !settings.dynamicGeometryParticipation) continue;

        const u64 h = HashEntityState(tr, mr, lc);
        const u32 eid = static_cast<u32>(e);
        auto [it, inserted] = state.entityHashes.try_emplace(eid, h);
        if (!inserted && it->second != h) {
            it->second = h;
            const f32 r = lc ? std::max(pad, lc->attenuationRadius) : pad;
            InvalidateRegion(const_cast<Scene&>(scene),
                             tr.position - Math::Vec3{r, r, r},
                             tr.position + Math::Vec3{r, r, r});
        }
    }
}

void LumeniteSystem::UpdateDirtyProbes(const Scene& scene, SceneState& state,
                                       const LumeniteSettingsComponent& settings) {
    // Collect scene surfaces
    std::vector<SurfaceProxy> surfaces;
    auto meshView = scene.Registry().view<const MeshRendererComponent, const TransformComponent>();
    for (Entity e : meshView) {
        const auto& mr = meshView.get<const MeshRendererComponent>(e);
        if (!mr.affectGI) continue;
        const auto& tr = meshView.get<const TransformComponent>(e);

        Math::Vec3 half{0.5f, 0.5f, 0.5f};
        Math::Vec3 albedo{0.75f, 0.75f, 0.75f};
        Math::Vec3 emissive{0.0f, 0.0f, 0.0f};
        if (auto it = state.surfaceOverrides.find(static_cast<u32>(e)); it != state.surfaceOverrides.end()) {
            albedo = it->second.albedo;
            emissive = it->second.emissive * mr.emissiveGIBoost;
            if (it->second.hasCustomHalfExtents) half = it->second.localHalfExtents;
        }
        const Math::Vec3 scaledHalf{
            std::max(0.05f, half.x * std::abs(tr.scale.x)),
            std::max(0.05f, half.y * std::abs(tr.scale.y)),
            std::max(0.05f, half.z * std::abs(tr.scale.z)),
        };
        surfaces.push_back({tr.position - scaledHalf, tr.position + scaledHalf, albedo, emissive});
    }

    // Collect active GI lights
    std::vector<LightProxy> lights;
    auto lightView = scene.Registry().view<const LightComponent, const TransformComponent>();
    for (Entity e : lightView) {
        const auto& lc = lightView.get<const LightComponent>(e);
        if (!lc.affectGI || lc.intensity <= 0.0f || lc.indirectLightingIntensity <= 0.0f) continue;
        const auto& tr = lightView.get<const TransformComponent>(e);
        const Math::Mat4 mtx = tr.Matrix();
        const Math::Vec3 fwd = Math::Normalize(Math::Vec3{-mtx.m[8], -mtx.m[9], -mtx.m[10]});
        LightProxy lp;
        lp.type = lc.type;
        lp.position = tr.position;
        lp.direction = fwd;
        lp.color = lc.color;
        lp.intensity = lc.intensity * lc.indirectLightingIntensity;
        lp.radius = std::max(0.5f, lc.attenuationRadius);
        lp.cosOuter = std::cos(Math::Radians(lc.outerAngleDeg));
        lp.castShadows = lc.castShadows;
        lights.push_back(lp);
    }

    // Sky ambient fallback for escaping rays
    Math::Vec3 skyAmbient{0.08f, 0.11f, 0.16f};
    auto envView = scene.Registry().view<const EnvironmentComponent>();
    for (Entity e : envView) {
        const auto& env = envView.get<const EnvironmentComponent>(e);
        if (env.skyEnabled) {
            skyAmbient = env.skyTint * (0.12f * env.iblIntensity);
        } else {
            skyAmbient = {0.0f, 0.0f, 0.0f};
        }
        break;
    }

    const u32 rayCount = RayCountForQuality(settings.quality);
    const f32 maxDist = std::max(1.0f, std::min(settings.indirectLightingDistance, settings.maxTraceDistance));
    u32 budget = static_cast<u32>(std::max(1.0f, static_cast<f32>(settings.updateBudget) * state.budgetMultiplier));
    state.budgetMultiplier = 1.0f;

    auto evalDirectAtSurface = [&](const Math::Vec3& hitPos, const Math::Vec3& hitNormal) -> Math::Vec3 {
        const Math::Vec3 offsetPos = hitPos + hitNormal * 0.03f;
        Math::Vec3 direct{0.0f, 0.0f, 0.0f};
        for (const auto& l : lights) {
            Math::Vec3 L;
            f32 dist = maxDist;
            f32 atten = 1.0f;
            if (l.type == LightType::Directional) {
                L = l.direction * -1.0f;
                dist = maxDist;
            } else {
                const Math::Vec3 toL = l.position - offsetPos;
                const f32 d = std::sqrt(Math::Dot(toL, toL));
                if (d >= l.radius || d < 1e-4f) continue;
                L = toL * (1.0f / d);
                dist = d - 0.05f;
                const f32 normD = d / l.radius;
                const f32 falloff = std::max(0.0f, 1.0f - normD * normD);
                atten = (falloff * falloff) / std::max(1.0f, d * d * 0.25f);
                if (l.type == LightType::Spot) {
                    const f32 cosAng = Math::Dot(L * -1.0f, l.direction);
                    if (cosAng < l.cosOuter) continue;
                }
            }
            const f32 ndotl = std::max(0.0f, Math::Dot(hitNormal, L));
            if (ndotl <= 0.0f) continue;
            if (l.castShadows && dist > 0.05f && IsOccluded(surfaces, offsetPos, L, dist)) continue;
            direct = direct + l.color * (l.intensity * ndotl * atten);
        }
        return direct;
    };

    u32 updated = 0;
    u32 pending = 0;
    for (auto& p : state.probes) {
        p.valid = !IsExcludedPoint(scene, p.position, true, false);
        if (!p.valid) {
            p.irradiance = {0.0f, 0.0f, 0.0f};
            p.dirty = false;
            continue;
        }
        if (!p.dirty) continue;
        if (updated >= budget) {
            ++pending;
            continue;
        }

        Math::Vec3 accumIrradiance{0.0f, 0.0f, 0.0f};
        Math::Vec3 accumDir{0.0f, 0.0f, 0.0f};
        for (u32 r = 0; r < rayCount; ++r) {
            const Math::Vec3 dir = FibonacciSphereDir(r, rayCount);
            f32 bestT = maxDist;
            Math::Vec3 bestN{0.0f, 1.0f, 0.0f};
            const SurfaceProxy* bestSurf = nullptr;
            for (const auto& s : surfaces) {
                f32 t = 0.0f;
                Math::Vec3 n;
                if (IntersectRayAABB(p.position, dir, s.minB, s.maxB, bestT, t, n)) {
                    bestT = t;
                    bestN = n;
                    bestSurf = &s;
                }
            }

            Math::Vec3 rad{0.0f, 0.0f, 0.0f};
            if (bestSurf) {
                const Math::Vec3 hitPos = p.position + dir * bestT;
                const Math::Vec3 direct = evalDirectAtSurface(hitPos, bestN);
                // Multi-bounce: include previous probe irradiance at hitPos attenuated by surface albedo
                const Math::Vec3 prevBounce = SampleIrradiance(scene, hitPos + bestN * 0.1f, bestN);
                const Math::Vec3 totalIn = direct + prevBounce * 0.5f;
                rad = Math::Vec3{bestSurf->albedo.x * totalIn.x,
                                 bestSurf->albedo.y * totalIn.y,
                                 bestSurf->albedo.z * totalIn.z} +
                      bestSurf->emissive * settings.emissiveContribution;
            } else {
                rad = skyAmbient;
            }
            accumIrradiance = accumIrradiance + rad;
            const f32 lum = rad.x * 0.2126f + rad.y * 0.7152f + rad.z * 0.0722f;
            accumDir = accumDir + dir * lum;
        }

        const Math::Vec3 raw = accumIrradiance * (1.0f / static_cast<f32>(rayCount));
        if (settings.temporalAccumulation && p.lastUpdatedFrame > 0) {
            const f32 prevLum = p.history.x * 0.2126f + p.history.y * 0.7152f + p.history.z * 0.0722f;
            const f32 newLum = raw.x * 0.2126f + raw.y * 0.7152f + raw.z * 0.0722f;
            const f32 diff = std::abs(newLum - prevLum) / std::max(0.1f, prevLum);
            const f32 alpha = (diff > settings.historyRejection) ? 1.0f : 0.35f;
            p.irradiance = p.history + (raw - p.history) * alpha;
        } else {
            p.irradiance = raw;
        }
        p.history = p.irradiance;
        const f32 dirLen = std::sqrt(Math::Dot(accumDir, accumDir));
        p.directionalBias = dirLen > 1e-5f ? (accumDir * (1.0f / dirLen)) : Math::Vec3{0.0f, 1.0f, 0.0f};
        p.dirty = false;
        p.lastUpdatedFrame = state.frameIndex;
        ++updated;
    }

    // Optional spatial filtering across 6 neighbors
    if (settings.spatialFiltering && updated > 0 && state.probes.size() > 1) {
        std::vector<Math::Vec3> filtered(state.probes.size());
        for (u32 z = 0; z < state.dimZ; ++z) {
            for (u32 y = 0; y < state.dimY; ++y) {
                for (u32 x = 0; x < state.dimX; ++x) {
                    const usize idx = (static_cast<usize>(z) * state.dimY + y) * state.dimX + x;
                    if (!state.probes[idx].valid) {
                        filtered[idx] = {0.0f, 0.0f, 0.0f};
                        continue;
                    }
                    Math::Vec3 sum = state.probes[idx].irradiance * 2.0f;
                    f32 w = 2.0f;
                    auto addN = [&](i32 nx, i32 ny, i32 nz) {
                        if (nx < 0 || ny < 0 || nz < 0 ||
                            nx >= static_cast<i32>(state.dimX) ||
                            ny >= static_cast<i32>(state.dimY) ||
                            nz >= static_cast<i32>(state.dimZ)) return;
                        const usize nIdx = (static_cast<usize>(nz) * state.dimY + static_cast<usize>(ny)) * state.dimX +
                                           static_cast<usize>(nx);
                        if (state.probes[nIdx].valid) {
                            sum = sum + state.probes[nIdx].irradiance;
                            w += 1.0f;
                        }
                    };
                    addN(static_cast<i32>(x) - 1, static_cast<i32>(y), static_cast<i32>(z));
                    addN(static_cast<i32>(x) + 1, static_cast<i32>(y), static_cast<i32>(z));
                    addN(static_cast<i32>(x), static_cast<i32>(y) - 1, static_cast<i32>(z));
                    addN(static_cast<i32>(x), static_cast<i32>(y) + 1, static_cast<i32>(z));
                    addN(static_cast<i32>(x), static_cast<i32>(y), static_cast<i32>(z) - 1);
                    addN(static_cast<i32>(x), static_cast<i32>(y), static_cast<i32>(z) + 1);
                    filtered[idx] = sum * (1.0f / w);
                }
            }
        }
        for (usize i = 0; i < state.probes.size(); ++i) {
            state.probes[i].irradiance = filtered[i];
        }
    }

    if (pending == 0) state.dirtyRegions.clear();

    u32 activeCount = 0;
    for (const auto& p : state.probes) {
        if (p.valid) ++activeCount;
    }
    state.diagnostics.totalProbes = static_cast<u32>(state.probes.size());
    state.diagnostics.activeProbes = activeCount;
    state.diagnostics.dirtyProbesUpdatedThisFrame = updated;
    state.diagnostics.pendingDirtyProbes = pending;
    state.diagnostics.dirtyRegionsCount = static_cast<u32>(state.dirtyRegions.size());
    state.diagnostics.memoryKB = static_cast<f32>(state.probes.size() * sizeof(Probe)) / 1024.0f;
}

void LumeniteSystem::StepScene(const Scene& scene, f64 /*dt*/) {
    const auto t0 = std::chrono::steady_clock::now();
    SceneState& state = StateFor(scene);
    ++state.frameIndex;

    const LumeniteSettingsComponent settings = ResolveSettings(scene);
    bool hasProbeVol = false;
    for (Entity e : scene.Registry().view<const LumeniteProbeVolumeComponent>()) {
        if (scene.Registry().get<const LumeniteProbeVolumeComponent>(e).enabled) {
            hasProbeVol = true;
            break;
        }
    }
    const LumeniteCapabilities caps = QueryCapabilities();
    const LumeniteBackend backend = caps.ResolveBackend(settings.hardwareAccelerationMode, settings.giEnabled,
                                                        hasProbeVol || !state.probes.empty());

    state.diagnostics.giEnabled = settings.giEnabled;
    state.diagnostics.reflectionsEnabled = settings.reflectionsEnabled;
    state.diagnostics.quality = settings.quality;
    state.diagnostics.activeBackend = backend;
    state.diagnostics.frameIndex = state.frameIndex;

    if (!settings.giEnabled || backend == LumeniteBackend::Disabled) {
        state.diagnostics.dirtyProbesUpdatedThisFrame = 0;
        state.diagnostics.cpuUpdateMs = 0.0f;
        return;
    }

    EnsureProbeGrid(scene, state, settings);
    u64 bake = HashBytes(&settings.quality, sizeof(settings.quality));
    for (float value : {settings.maxTraceDistance, settings.indirectLightingDistance, settings.emissiveContribution,
                        settings.historyRejection, float(settings.temporalAccumulation), float(settings.spatialFiltering),
                        float(settings.dynamicGeometryParticipation)}) bake = HashBytes(&value, sizeof(value), bake);
    if (state.bakeSettingsHash != bake) {
        for (auto& p : state.probes) p.dirty = p.valid;
        state.bakeSettingsHash = bake;
    }
    DetectSceneChanges(scene, state, settings);
    UpdateDirtyProbes(scene, state, settings);

    const auto t1 = std::chrono::steady_clock::now();
    state.diagnostics.cpuUpdateMs = std::chrono::duration<f32, std::milli>(t1 - t0).count();
}

void LumeniteSystem::OnPlayBegin(Scene& scene) {
    ActiveMap()[&scene] = this;
    InvalidateAll(scene);
    StepScene(scene, 0.0);
}

void LumeniteSystem::OnPlayEnd(Scene& scene) {
    auto& m = ActiveMap();
    if (auto it = m.find(&scene); it != m.end() && it->second == this) m.erase(it);
}

void LumeniteSystem::FixedUpdate(Scene& scene, f64 seconds) {
    StepScene(scene, seconds);
}

void LumeniteSystem::Update(Scene& /*scene*/, f64 /*seconds*/) {}

Math::Vec3 LumeniteSystem::SampleIrradiance(const Scene& scene, const Math::Vec3& worldPos,
                                            const Math::Vec3& normal) {
    const LumeniteSettingsComponent settings = ResolveSettings(scene);
    if (!settings.giEnabled) return {0.0f, 0.0f, 0.0f};
    if (IsExcludedPoint(scene, worldPos, false, true)) return {0.0f, 0.0f, 0.0f};

    const SceneState& state = StateFor(scene);
    if (state.probes.empty() || state.dimX == 0 || state.dimY == 0 || state.dimZ == 0) {
        return {0.0f, 0.0f, 0.0f};
    }

    const Math::Vec3 rel = (worldPos - state.origin) * (1.0f / std::max(0.1f, state.spacing));
    const f32 fx = std::clamp(rel.x, 0.0f, static_cast<f32>(state.dimX - 1));
    const f32 fy = std::clamp(rel.y, 0.0f, static_cast<f32>(state.dimY - 1));
    const f32 fz = std::clamp(rel.z, 0.0f, static_cast<f32>(state.dimZ - 1));

    const u32 x0 = static_cast<u32>(std::floor(fx));
    const u32 y0 = static_cast<u32>(std::floor(fy));
    const u32 z0 = static_cast<u32>(std::floor(fz));
    const u32 x1 = std::min(x0 + 1, state.dimX - 1);
    const u32 y1 = std::min(y0 + 1, state.dimY - 1);
    const u32 z1 = std::min(z0 + 1, state.dimZ - 1);
    const f32 tx = fx - static_cast<f32>(x0);
    const f32 ty = fy - static_cast<f32>(y0);
    const f32 tz = fz - static_cast<f32>(z0);

    Math::Vec3 sum{0.0f, 0.0f, 0.0f};
    f32 totalW = 0.0f;
    for (u32 dz = 0; dz <= 1; ++dz) {
        const f32 wz = dz ? tz : (1.0f - tz);
        const u32 z = dz ? z1 : z0;
        for (u32 dy = 0; dy <= 1; ++dy) {
            const f32 wy = dy ? ty : (1.0f - ty);
            const u32 y = dy ? y1 : y0;
            for (u32 dx = 0; dx <= 1; ++dx) {
                const f32 wx = dx ? tx : (1.0f - tx);
                const u32 x = dx ? x1 : x0;
                const usize idx = (static_cast<usize>(z) * state.dimY + y) * state.dimX + x;
                const Probe& p = state.probes[idx];
                if (!p.valid) continue;
                const f32 dirWeight = 0.65f + 0.35f * std::max(0.0f, Math::Dot(normal, p.directionalBias));
                const f32 w = wx * wy * wz * dirWeight;
                sum = sum + p.irradiance * w;
                totalW += w;
            }
        }
    }

    if (totalW <= 1e-5f) return {0.0f, 0.0f, 0.0f};
    return sum * (settings.indirectLightingIntensity / totalW);
}

void LumeniteSystem::BuildRenderData(const Scene& scene, LumeniteRenderData& out) {
    const LumeniteSettingsComponent settings = ResolveSettings(scene);
    const SceneState& state = StateFor(scene);

    out.enabled = settings.giEnabled;
    out.quality = settings.quality;
    out.backend = state.diagnostics.activeBackend;
    out.debugMode = settings.debugMode;
    out.indirectIntensity = settings.indirectLightingIntensity;
    out.indirectDistance = settings.indirectLightingDistance;
    out.maxTraceDistance = settings.maxTraceDistance;
    out.emissiveContribution = settings.emissiveContribution;
    out.resolutionScale = settings.giResolutionScale;
    out.temporalAccumulation = settings.temporalAccumulation;
    out.historyRejection = settings.historyRejection;
    out.spatialFiltering = settings.spatialFiltering;

    out.probeOrigin = state.origin;
    out.probeSpacing = state.spacing;
    out.probeDimX = state.dimX;
    out.probeDimY = state.dimY;
    out.probeDimZ = state.dimZ;
    out.probeIrradiance.resize(state.probes.size());
    for (usize i = 0; i < state.probes.size(); ++i) {
        const Probe& p = state.probes[i];
        out.probeIrradiance[i] = {p.irradiance.x, p.irradiance.y, p.irradiance.z, p.valid ? 1.0f : 0.0f};
    }
}

}  // namespace Luma::Lumenite

#include "Luma/Waterscape/System/WaterscapeSystem.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "Luma/CRXSH/Engine/PhysicsComponents.h"
#include "Luma/CRXSH/Engine/PhysicsSceneSystem.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Math/Transform.h"
#include "Luma/Scene/Components.h"

namespace Luma::Waterscape {

namespace {
std::unordered_map<const Scene*, WaterscapeSystem*>& ActiveMap() {
    static std::unordered_map<const Scene*, WaterscapeSystem*> map;
    return map;
}

constexpr f32 kGravity = 9.81f;
constexpr f32 kPi = 3.14159265358979323846f;

bool MatchesKindFilter(WaterBodyKind kind, std::string_view filter) {
    if (filter.empty() || filter == "Any") return true;
    if (filter == "Ocean") return kind == WaterBodyKind::Ocean;
    if (filter == "Lake") return kind == WaterBodyKind::Lake;
    if (filter == "River") return kind == WaterBodyKind::River;
    if (filter == "Pond" || filter == "Swamp") return kind == WaterBodyKind::Pond;
    if (filter == "Custom") return kind == WaterBodyKind::Custom;
    if (filter == "Volume") return kind == WaterBodyKind::Volume;
    return true;
}

bool ContainsXZ(const TransformComponent& tr, const WaterBodyComponent& wb, const Math::Vec3& pt) {
    if (wb.infiniteExtent) return true;
    const f32 sx = std::max(0.01f, std::abs(tr.scale.x));
    const f32 sz = std::max(0.01f, std::abs(tr.scale.z));
    return std::abs(pt.x - tr.position.x) <= wb.boundsHalfExtents.x * sx &&
           std::abs(pt.z - tr.position.z) <= wb.boundsHalfExtents.z * sz;
}

bool ContainsRiverSplineXZ(const WaterSplineComponent& spline, const Math::Vec3& pt) {
    if (spline.controlPoints.size() < 2) return false;
    const f32 halfW = std::max(0.5f, spline.riverWidth * 0.5f);
    const f32 halfWSq = halfW * halfW;
    for (usize i = 0; i + 1 < spline.controlPoints.size(); ++i) {
        const auto& a = spline.controlPoints[i];
        const auto& b = spline.controlPoints[i + 1];
        const f32 abx = b.x - a.x;
        const f32 abz = b.z - a.z;
        const f32 lenSq = abx * abx + abz * abz;
        const f32 t = lenSq > 1e-6f
                          ? std::clamp(((pt.x - a.x) * abx + (pt.z - a.z) * abz) / lenSq, 0.0f, 1.0f)
                          : 0.0f;
        const f32 dx = pt.x - (a.x + abx * t);
        const f32 dz = pt.z - (a.z + abz * t);
        if (dx * dx + dz * dz <= halfWSq) return true;
    }
    return false;
}
}  // namespace

WaterscapeSystem* ActiveWaterscapeSystem(Scene& scene) {
    auto& m = ActiveMap();
    auto it = m.find(&scene);
    return it != m.end() ? it->second : nullptr;
}

WaterscapeSystem::Session& WaterscapeSystem::EnsureSession(Scene& scene) {
    if (auto it = m_sessions.find(&scene); it != m_sessions.end()) return it->second;

    Session s;
    CRXSH::Water::ShallowWaterDesc sw;
    sw.resolutionX = 160;
    sw.resolutionZ = 160;
    sw.domainSizeX = 200.0f;
    sw.domainSizeZ = 200.0f;

    // Center the shallow-water ripple grid on the scene's interactive/buoyant
    // objects (or bounded water body) so wakes work anywhere in the world, not
    // just within +-100m of world origin (0,0,0).
    Math::Vec3 origin{0.0f, 0.0f, 0.0f};
    bool foundOrigin = false;
    for (Entity e : scene.Registry().view<const WaterInteractionComponent, const TransformComponent>()) {
        origin = scene.Registry().get<const TransformComponent>(e).position;
        foundOrigin = true;
        break;
    }
    if (!foundOrigin) {
        for (Entity e : scene.Registry().view<const BuoyancyComponent, const TransformComponent>()) {
            origin = scene.Registry().get<const TransformComponent>(e).position;
            foundOrigin = true;
            break;
        }
    }
    if (!foundOrigin) {
        for (Entity e : scene.Registry().view<const WaterBodyComponent, const TransformComponent>()) {
            const auto& wb = scene.Registry().get<const WaterBodyComponent>(e);
            if (!wb.infiniteExtent) {
                origin = scene.Registry().get<const TransformComponent>(e).position;
                break;
            }
        }
    }
    sw.origin = {origin.x, 0.0f, origin.z};

    s.ripples = std::make_unique<CRXSH::Water::ShallowWaterSimulator>(sw);
    return m_sessions.emplace(&scene, std::move(s)).first->second;
}

void WaterscapeSystem::OnPlayBegin(Scene& scene) {
    EnsureSession(scene);
    ActiveMap()[&scene] = this;
}

void WaterscapeSystem::OnPlayEnd(Scene& scene) {
    m_sessions.erase(&scene);
    if (auto it = ActiveMap().find(&scene); it != ActiveMap().end() && it->second == this) {
        ActiveMap().erase(it);
    }
}

const CRXSH::Water::ShallowWaterSimulator* WaterscapeSystem::ActiveRipples(const Scene& scene) const {
    auto it = m_sessions.find(&scene);
    return (it != m_sessions.end() && it->second.ripples) ? it->second.ripples.get() : nullptr;
}

void WaterscapeSystem::StepAuthoring(Scene& scene, f64 seconds) {
    // Make the live ripple session discoverable by the static SampleWaterHeight/
    // Normal path used by the render bridge while editing.
    ActiveMap()[&scene] = this;
    Session& session = EnsureSession(scene);
    session.time += seconds;
    StepDynamics(scene, session, seconds, /*usePhysics=*/false);
}

f64 WaterscapeSystem::ElapsedTime(const Scene& scene) const {
    auto it = m_sessions.find(&scene);
    return it != m_sessions.end() ? it->second.time : 0.0;
}

CRXSH::Water::GerstnerWaveField WaterscapeSystem::BuildWaveField(const WaterBodyComponent& wb, f32 baseWorldY) {
    WaterWaveAsset wave;
    wave.waveAmplitude = wb.waveAmplitude;
    wave.waveFrequency = wb.waveFrequency;
    wave.waveDirection = wb.waveDirection;
    wave.waveSpeed = wb.waveSpeed;
    wave.surfaceTurbulence = wb.surfaceTurbulence;
    return CRXSH::Water::GerstnerWaveField(wave.ToGerstnerFieldDesc(baseWorldY, wb.waveIntensity));
}

bool WaterscapeSystem::IsPointExcluded(const Scene& scene, const Math::Vec3& point) {
    auto view = scene.Registry().view<const WaterExclusionVolumeComponent, const TransformComponent>();
    for (Entity e : view) {
        const auto& ex = view.get<const WaterExclusionVolumeComponent>(e);
        const auto& tr = view.get<const TransformComponent>(e);
        if (!ex.active) continue;
        if (std::abs(point.x - tr.position.x) <= ex.halfExtents.x &&
            std::abs(point.y - tr.position.y) <= ex.halfExtents.y &&
            std::abs(point.z - tr.position.z) <= ex.halfExtents.z) {
            return true;
        }
    }
    return false;
}

Entity WaterscapeSystem::FindWaterBody(const Scene& scene, const Math::Vec3& point, std::string_view kindFilter) {
    if (IsPointExcluded(scene, point)) return kNullEntity;

    auto view = scene.Registry().view<const WaterBodyComponent, const TransformComponent>();
    Entity oceanFallback = kNullEntity;
    for (Entity e : view) {
        const auto& wb = view.get<const WaterBodyComponent>(e);
        const auto& tr = view.get<const TransformComponent>(e);
        if (!MatchesKindFilter(wb.kind, kindFilter)) continue;
        if (wb.infiniteExtent) {
            if (oceanFallback == kNullEntity) oceanFallback = e;
            continue;
        }
        if (wb.kind == WaterBodyKind::River) {
            if (const auto* spline = scene.Registry().try_get<WaterSplineComponent>(e)) {
                if (ContainsRiverSplineXZ(*spline, point)) return e;
            }
        }
        if (ContainsXZ(tr, wb, point)) return e;
    }
    return oceanFallback;
}

f32 WaterscapeSystem::SampleWaterHeight(const Scene& scene, Entity waterBody,
                                        const Math::Vec3& point, f64 time) {
    if (waterBody == kNullEntity || !scene.Registry().valid(waterBody)) return 0.0f;
    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return 0.0f;
    const auto* tr = scene.Registry().try_get<TransformComponent>(waterBody);
    const f32 baseY = (tr ? tr->position.y : 0.0f) + wb->waterLevel;
    const auto* surf = scene.Registry().try_get<WaterSurfaceComponent>(waterBody);
    const bool useGerstner = !surf || surf->enableGerstnerWaves;

    f32 h = baseY;
    if (useGerstner) {
        auto field = BuildWaveField(*wb, baseY);
        h = field.sampleHeight({point.x, point.y, point.z}, static_cast<CRXSH::Real>(time));
    }

    if (const auto* active = ActiveWaterscapeSystem(const_cast<Scene&>(scene))) {
        auto it = active->m_sessions.find(&scene);
        if (it != active->m_sessions.end() && it->second.ripples) {
            h += it->second.ripples->sampleHeight({point.x, point.y, point.z}, static_cast<CRXSH::Real>(time));
        }
    }
    return h;
}

Math::Vec3 WaterscapeSystem::SampleWaterNormal(const Scene& scene, Entity waterBody,
                                               const Math::Vec3& point, f64 time) {
    if (waterBody == kNullEntity || !scene.Registry().valid(waterBody)) return {0.0f, 1.0f, 0.0f};
    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return {0.0f, 1.0f, 0.0f};

    const auto* tr = scene.Registry().try_get<TransformComponent>(waterBody);
    const f32 baseY = (tr ? tr->position.y : 0.0f) + wb->waterLevel;
    const auto* surf = scene.Registry().try_get<WaterSurfaceComponent>(waterBody);
    const bool useGerstner = !surf || surf->enableGerstnerWaves;

    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    if (useGerstner) {
        auto field = BuildWaveField(*wb, baseY);
        auto n = field.sampleNormal({point.x, point.y, point.z}, static_cast<CRXSH::Real>(time));
        normal = {n.x, n.y, n.z};
    }

    if (const auto* active = ActiveWaterscapeSystem(const_cast<Scene&>(scene))) {
        auto it = active->m_sessions.find(&scene);
        if (it != active->m_sessions.end() && it->second.ripples) {
            auto rn = it->second.ripples->sampleNormal({point.x, point.y, point.z}, static_cast<CRXSH::Real>(time));
            normal.x += rn.x;
            normal.z += rn.z;
            normal.y = std::max(0.05f, normal.y);
            const f32 len = std::sqrt(Math::Dot(normal, normal));
            if (len > 1e-5f) normal = normal * (1.0f / len);
        }
    }
    return normal;
}

Math::Vec3 WaterscapeSystem::SampleWaterFlow(const Scene& scene, Entity waterBody,
                                             const Math::Vec3& point, f32 /*depth*/, f64 time) {
    if (waterBody == kNullEntity || !scene.Registry().valid(waterBody)) return {0.0f, 0.0f, 0.0f};
    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return {0.0f, 0.0f, 0.0f};

    Math::Vec2 dir = wb->flowDirection;
    f32 speed = wb->flowSpeed;
    f32 flowTurbulence = 0.0f;

    // Spline river tangent flow overrides base flow direction when present
    if (const auto* spline = scene.Registry().try_get<WaterSplineComponent>(waterBody)) {
        if (spline->controlPoints.size() >= 2) {
            f32 bestDistSq = 1e30f;
            Math::Vec2 bestDir = dir;
            for (usize i = 0; i + 1 < spline->controlPoints.size(); ++i) {
                const auto& a = spline->controlPoints[i];
                const auto& b = spline->controlPoints[i + 1];
                Math::Vec3 ab = b - a;
                f32 lenSq = Math::Dot(ab, ab);
                if (lenSq < 1e-6f) continue;
                f32 t = std::clamp(Math::Dot(point - a, ab) / lenSq, 0.0f, 1.0f);
                Math::Vec3 closest = a + ab * t;
                f32 dSq = Math::Dot(point - closest, point - closest);
                if (dSq < bestDistSq) {
                    bestDistSq = dSq;
                    f32 xzLen = std::sqrt(ab.x * ab.x + ab.z * ab.z);
                    if (xzLen > 1e-5f) bestDir = {ab.x / xzLen, ab.z / xzLen};
                }
            }
            dir = bestDir;
            speed = spline->flowSpeed;
        }
    } else if (const auto* fc = scene.Registry().try_get<WaterFlowComponent>(waterBody)) {
        dir = fc->flowDirection;
        speed = fc->flowSpeed;
        flowTurbulence = std::max(0.0f, fc->turbulence);
    }

    f32 len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    Math::Vec2 nd = len > 1e-5f ? Math::Vec2{dir.x / len, dir.y / len} : Math::Vec2{1.0f, 0.0f};

    f32 turbX = 0.0f;
    f32 turbZ = 0.0f;
    if (flowTurbulence > 1e-4f) {
        const f32 tf = static_cast<f32>(time) * 1.3f;
        turbX = std::sin(point.z * 0.35f + tf) * flowTurbulence * std::max(0.5f, speed);
        turbZ = std::cos(point.x * 0.35f - tf * 0.9f) * flowTurbulence * std::max(0.5f, speed);
    }

    const auto* tr = scene.Registry().try_get<TransformComponent>(waterBody);
    const f32 baseY = (tr ? tr->position.y : 0.0f) + wb->waterLevel;

    auto field = BuildWaveField(*wb, baseY);
    auto waveVel = field.sampleVelocity({point.x, point.y, point.z}, static_cast<CRXSH::Real>(time));
    return {nd.x * speed + turbX + waveVel.x, waveVel.y, nd.y * speed + turbZ + waveVel.z};
}

bool WaterscapeSystem::IsUnderwater(const Scene& scene, const Math::Vec3& point,
                                    Entity* outBody, bool includeCrests, f64 time) {
    if (IsPointExcluded(scene, point)) {
        if (outBody) *outBody = kNullEntity;
        return false;
    }
    Entity wbEnt = FindWaterBody(scene, point);
    if (wbEnt == kNullEntity) {
        if (outBody) *outBody = kNullEntity;
        return false;
    }
    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(wbEnt);
    if (!wb) return false;

    const auto* waterTr = scene.Registry().try_get<TransformComponent>(wbEnt);
    const f32 baseY = (waterTr ? waterTr->position.y : 0.0f) + wb->waterLevel;
    f32 surfaceY = includeCrests ? SampleWaterHeight(scene, wbEnt, point, time) : baseY;
    bool sub = point.y < surfaceY && point.y >= (surfaceY - wb->waterDepth);
    if (outBody) *outBody = sub ? wbEnt : kNullEntity;
    return sub;
}

bool WaterscapeSystem::EvaluateCameraUnderwater(const Scene& scene, const Math::Vec3& cameraPos,
                                                f64 time, bool prevUnderwater,
                                                UnderwaterCameraState& outState) {
    outState = {};
    if (IsPointExcluded(scene, cameraPos)) {
        return false;
    }

    Entity wbEnt = FindWaterBody(scene, cameraPos);
    if (wbEnt == kNullEntity) {
        return false;
    }

    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(wbEnt);
    if (!wb) {
        return false;
    }

    const auto* uw = scene.Registry().try_get<UnderwaterEffectsComponent>(wbEnt);
    if (uw && !uw->enabled) {
        return false;
    }

    outState.waterBody = wbEnt;
    outState.body = *wb;
    outState.settings = uw ? *uw : UnderwaterEffectsComponent{};

    const f32 surfaceY = SampleWaterHeight(scene, wbEnt, cameraPos, time);
    const f32 minDepthY = surfaceY - std::max(0.1f, wb->waterDepth);
    if (cameraPos.y < minDepthY) {
        return false;
    }

    const f32 signedDepth = surfaceY - cameraPos.y;
    const f32 hyst = std::max(0.0f, outState.settings.transitionHysteresis);
    const bool submerged = prevUnderwater ? (signedDepth > -hyst) : (signedDepth > hyst);

    const f32 band = std::max(outState.settings.blendRadius, outState.settings.waterlineThickness);
    const bool nearWaterline = outState.settings.enableWaterline && band > 1e-4f && signedDepth > -band;

    outState.surfaceY = surfaceY;
    outState.submersionDepth = std::max(0.0f, signedDepth);
    outState.submerged = submerged;
    outState.active = submerged || nearWaterline;

    if (!outState.active) {
        outState.weight = 0.0f;
        return false;
    }

    if (outState.settings.enableWaterline && band > 1e-4f) {
        if (signedDepth >= band) {
            outState.weight = 1.0f;
        } else {
            f32 t = std::clamp((signedDepth + band) / (2.0f * band), 0.0f, 1.0f);
            outState.weight = submerged ? std::max(t, 0.5f) : t;
        }
    } else {
        outState.weight = submerged ? 1.0f : 0.0f;
    }

    return true;
}

bool WaterscapeSystem::SetWaterLevel(Scene& scene, Entity waterBody, f32 level) {
    if (!scene.Registry().valid(waterBody)) return false;
    auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return false;
    wb->waterLevel = level;
    return true;
}

bool WaterscapeSystem::SetWaterFlowSpeed(Scene& scene, Entity waterBody, f32 speed) {
    if (!scene.Registry().valid(waterBody)) return false;
    auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return false;
    wb->flowSpeed = speed;
    if (auto* fc = scene.Registry().try_get<WaterFlowComponent>(waterBody)) fc->flowSpeed = speed;
    if (auto* sp = scene.Registry().try_get<WaterSplineComponent>(waterBody)) sp->flowSpeed = speed;
    return true;
}

bool WaterscapeSystem::SetWaveIntensity(Scene& scene, Entity waterBody, f32 intensity) {
    if (!scene.Registry().valid(waterBody)) return false;
    auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return false;
    wb->waveIntensity = std::max(0.0f, intensity);
    return true;
}

bool WaterscapeSystem::AddWaterDisturbance(Scene& scene, Entity /*waterBody*/,
                                           const Math::Vec3& point, f32 strength, f32 radius) {
    auto it = m_sessions.find(&scene);
    if (it == m_sessions.end() || !it->second.ripples) return false;
    it->second.ripples->injectImpulse({point.x, point.y, point.z}, radius, strength);
    return true;
}

BuoyancyStepResult WaterscapeSystem::ApplyBuoyancyToEntity(Scene& scene, Entity bodyEntity,
                                                            Entity waterBody, f64 dt) {
    BuoyancyStepResult result;
    if (!scene.Registry().valid(bodyEntity)) return result;

    auto* buoy = scene.Registry().try_get<BuoyancyComponent>(bodyEntity);
    const auto* tr = scene.Registry().try_get<TransformComponent>(bodyEntity);
    if (!buoy || !tr || !buoy->enabled) return result;

    if (waterBody == kNullEntity) waterBody = FindWaterBody(scene, tr->position);
    if (waterBody == kNullEntity || IsPointExcluded(scene, tr->position)) {
        buoy->submergedFraction = 0.0f;
        buoy->isSubmerged = false;
        buoy->lastBuoyancyForce = {0.0f, 0.0f, 0.0f};
        return result;
    }

    const auto* wb = scene.Registry().try_get<WaterBodyComponent>(waterBody);
    if (!wb) return result;

    const f64 time = ElapsedTime(scene);
    const f32 fluidDensity = buoy->fluidDensity > 0.0f ? buoy->fluidDensity : wb->density;
    const Math::Mat4 worldMat = tr->Matrix();
    auto transformPoint = [&](const Math::Vec3& p) -> Math::Vec3 {
        const f32* m = worldMat.m;
        return {
            m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14],
        };
    };

    PhysicsSceneSystem* phys = ActivePhysicsSystem(scene);
    Math::Vec3 linVel{0.0f, 0.0f, 0.0f};
    Math::Vec3 angVel{0.0f, 0.0f, 0.0f};
    if (phys) {
        phys->GetLinearVelocity(scene, bodyEntity, linVel);
        phys->GetAngularVelocity(scene, bodyEntity, angVel);
    }

    // Build sample points: if the user kept the single default {0,0,0} pontoon and
    // a BoxCollider or SphereCollider is present, expand to CRXSH::Water::BuoyancySolver's
    // multi-point hull probes so objects pitch and roll naturally on waves.
    std::vector<Math::Vec3> samplePts;
    std::vector<f32> sampleRadii;
    const bool isDefaultSinglePontoon =
        buoy->pontoonPositions.size() <= 1 &&
        (buoy->pontoonPositions.empty() ||
         (std::abs(buoy->pontoonPositions[0].x) < 1e-4f &&
          std::abs(buoy->pontoonPositions[0].y) < 1e-4f &&
          std::abs(buoy->pontoonPositions[0].z) < 1e-4f));

    if (isDefaultSinglePontoon) {
        if (const auto* box = scene.Registry().try_get<BoxColliderComponent>(bodyEntity)) {
            const f32 hx = std::max(0.05f, box->halfExtents.x);
            const f32 hy = std::max(0.05f, box->halfExtents.y);
            const f32 hz = std::max(0.05f, box->halfExtents.z);
            samplePts = {
                {-hx, -hy, -hz}, {hx, -hy, -hz}, {-hx, hy, -hz}, {hx, hy, -hz},
                {-hx, -hy,  hz}, {hx, -hy,  hz}, {-hx, hy,  hz}, {hx, hy,  hz},
                {0.0f, 0.0f, 0.0f},
            };
            const f32 vol = 8.0f * hx * hy * hz;
            const f32 rProbe = std::max(0.1f, std::cbrt(vol / 9.0f) * 0.5f);
            sampleRadii.assign(9, rProbe);
        } else if (const auto* sph = scene.Registry().try_get<SphereColliderComponent>(bodyEntity)) {
            const f32 r = std::max(0.05f, sph->radius);
            const f32 off = r * 0.65f;
            samplePts = {
                {0.0f, 0.0f, 0.0f}, {off, 0.0f, 0.0f}, {-off, 0.0f, 0.0f},
                {0.0f, off, 0.0f}, {0.0f, -off, 0.0f}, {0.0f, 0.0f, off}, {0.0f, 0.0f, -off},
            };
            sampleRadii.assign(7, r * 0.5f);
        }
    }

    if (samplePts.empty()) {
        const usize n = std::max<usize>(1, buoy->pontoonPositions.size());
        samplePts.reserve(n);
        sampleRadii.reserve(n);
        for (usize i = 0; i < n; ++i) {
            samplePts.push_back(i < buoy->pontoonPositions.size() ? buoy->pontoonPositions[i] : Math::Vec3{0, 0, 0});
            sampleRadii.push_back((i < buoy->pontoonRadii.size() && buoy->pontoonRadii[i] > 0.01f)
                                      ? buoy->pontoonRadii[i]
                                      : 0.5f);
        }
    }

    const usize numPontoons = samplePts.size();
    f32 totalSubmersion = 0.0f;
    Math::Vec3 netForce{0.0f, 0.0f, 0.0f};
    Math::Vec3 netTorque{0.0f, 0.0f, 0.0f};

    const auto* waterTr = scene.Registry().try_get<TransformComponent>(waterBody);
    const f32 baseWaterY = (waterTr ? waterTr->position.y : 0.0f) + wb->waterLevel;
    const auto* rb = scene.Registry().try_get<RigidBodyComponent>(bodyEntity);
    const f32 objectMass = (buoy->useObjectMass && rb) ? std::max(0.1f, rb->mass) : 1.0f;
    const f32 dragMassScale = (buoy->useObjectMass && rb) ? objectMass : 1.0f;
    const f32 safeDt = dt > 1e-4 ? static_cast<f32>(dt) : (1.0f / 60.0f);

    for (usize i = 0; i < numPontoons; ++i) {
        const Math::Vec3& localPt = samplePts[i];
        const f32 radius = sampleRadii[i];

        Math::Vec3 worldPt = transformPoint(localPt);

        if (IsPointExcluded(scene, worldPt)) continue;

        f32 waterY = buoy->waveFollowing ? SampleWaterHeight(scene, waterBody, worldPt, time) : baseWaterY;
        f32 depth = (waterY - (worldPt.y - radius));
        if (depth <= buoy->submersionThreshold) continue;

        f32 subFrac = std::clamp(depth / (2.0f * radius), 0.0f, 1.0f);
        totalSubmersion += subFrac;

        // Archimedes displaced spherical pontoon volume: V = (4/3)*pi*r^3 * subFrac.
        // When useObjectMass is enabled, guarantee enough displaced buoyancy at 50%
        // submersion to support objectMass * g so heavy bodies don't sink through
        // unless buoyancyMultiplier < 0.5.
        f32 pontoonVol = (4.0f / 3.0f) * kPi * radius * radius * radius * subFrac;
        f32 archimedesY = fluidDensity * kGravity * pontoonVol * buoy->buoyancyMultiplier;
        if (buoy->useObjectMass && rb) {
            const f32 densityRatio = fluidDensity / 1000.0f;
            const f32 massSupportY = (objectMass * kGravity * 2.0f * subFrac * densityRatio *
                                      buoy->buoyancyMultiplier) /
                                     static_cast<f32>(numPontoons);
            archimedesY = std::max(archimedesY, massSupportY);
        }
        Math::Vec3 fPontoon{0.0f, archimedesY, 0.0f};

        // Clamp per-pontoon upward force
        f32 maxPerPontoon = buoy->maxBuoyancyForce / static_cast<f32>(numPontoons);
        fPontoon.y = std::min(fPontoon.y, maxPerPontoon);

        // CRXSH hydrodynamic drag & water flow (clamped for explicit Euler stability)
        Math::Vec3 flow = SampleWaterFlow(scene, waterBody, worldPt, depth, time);
        Math::Vec3 arm = worldPt - tr->position;
        Math::Vec3 ptVel = linVel + Math::Cross(angVel, arm);
        Math::Vec3 relVel = ptVel - flow * buoy->currentInfluence;
        const f32 relSpeed = std::sqrt(Math::Dot(relVel, relVel));
        Math::Vec3 drag{0.0f, 0.0f, 0.0f};
        if (relSpeed > 1e-5f) {
            const f32 area = radius * radius * 4.0f;
            const f32 rawDragMag =
                (0.5f * fluidDensity * relSpeed * relSpeed * buoy->linearWaterDrag * area +
                 buoy->linearWaterDrag * 4.0f * dragMassScale * relSpeed) *
                subFrac / static_cast<f32>(numPontoons);
            const f32 maxStableDrag = (relSpeed * dragMassScale * 0.8f) / (safeDt * static_cast<f32>(numPontoons));
            const f32 dragMag = std::min(rawDragMag, maxStableDrag);
            drag = relVel * (-dragMag / relSpeed);
        }
        Math::Vec3 totalPontoonForce = fPontoon + drag;

        netForce = netForce + totalPontoonForce;
        netTorque = netTorque + Math::Cross(arm, totalPontoonForce);

        if (phys) {
            phys->ApplyForceAtPoint(scene, bodyEntity, totalPontoonForce, worldPt);
        }
    }

    buoy->submergedFraction = totalSubmersion / static_cast<f32>(numPontoons);
    buoy->isSubmerged = buoy->submergedFraction > 0.0f;

    if (buoy->isSubmerged) {
        // Clamp net buoyancy force
        f32 mag = std::sqrt(Math::Dot(netForce, netForce));
        if (mag > buoy->maxBuoyancyForce && mag > 1e-5f) {
            netForce = netForce * (buoy->maxBuoyancyForce / mag);
        }
        Math::Vec3 angDragTorque = angVel * (-buoy->angularWaterDrag * dragMassScale * buoy->submergedFraction);
        netTorque = netTorque + angDragTorque;
        if (phys) {
            phys->ApplyTorque(scene, bodyEntity, angDragTorque);
        }
        buoy->lastBuoyancyForce = netForce;
        result.applied = true;
        result.netForce = netForce;
        result.netTorque = netTorque;
        result.submergedFraction = buoy->submergedFraction;
    } else {
        buoy->lastBuoyancyForce = {0.0f, 0.0f, 0.0f};
    }
    return result;
}

void WaterscapeSystem::StepDynamics(Scene& scene, Session& session, f64 seconds, bool usePhysics) {
    if (session.ripples) {
        session.ripples->step(static_cast<CRXSH::Real>(seconds));
    } else {
        return;
    }

    const f64 now = session.time;
    PhysicsSceneSystem* phys = usePhysics ? ActivePhysicsSystem(scene) : nullptr;

    // Inject dynamic wakes/ripples for moving entities near water. Velocity comes
    // from the physics world during Play, or from frame-to-frame position deltas
    // while editing (dragging an object across the water makes real ripples).
    auto interView = scene.Registry().view<const WaterInteractionComponent, const TransformComponent>();
    for (Entity e : interView) {
        const auto& inter = interView.get<const WaterInteractionComponent>(e);
        const auto& tr = interView.get<const TransformComponent>(e);
        const u32 eid = static_cast<u32>(e);
        auto [posIt, inserted] = session.prevInteractionPositions.try_emplace(eid, tr.position);
        Math::Vec3 vel{0.0f, 0.0f, 0.0f};
        if (!phys || !phys->GetLinearVelocity(scene, e, vel)) {
            if (!inserted && seconds > 1e-5) {
                vel = (tr.position - posIt->second) * static_cast<f32>(1.0 / seconds);
            }
        }
        posIt->second = tr.position;

        if (!inter.enabled) continue;
        const f32 speed = std::sqrt(Math::Dot(vel, vel));
        if (speed < inter.minVelocityThreshold) continue;
        if (IsPointExcluded(scene, tr.position)) continue;

        Entity wb = FindWaterBody(scene, tr.position);
        if (wb == kNullEntity) continue;
        const f32 waterY = SampleWaterHeight(scene, wb, tr.position, now);
        const f32 band = std::max(0.5f, inter.rippleRadius);
        if (std::abs(tr.position.y - waterY) <= band) {
            auto desc = session.ripples->getDesc();
            if (std::abs(tr.position.x - desc.origin.x) > desc.domainSizeX * 0.45f ||
                std::abs(tr.position.z - desc.origin.z) > desc.domainSizeZ * 0.45f) {
                desc.origin = {tr.position.x, 0.0f, tr.position.z};
                session.ripples->reset(desc);
            }
            session.ripples->injectWake(
                {tr.position.x, waterY, tr.position.z},
                {vel.x, vel.y, vel.z},
                inter.rippleRadius,
                inter.wakeStrength * 3.5f);
        }
    }
}

void WaterscapeSystem::FixedUpdate(Scene& scene, f64 seconds) {
    if (auto it = m_sessions.find(&scene); it != m_sessions.end()) {
        it->second.time += seconds;
        StepDynamics(scene, it->second, seconds, /*usePhysics=*/true);
    }

    const f64 now = ElapsedTime(scene);
    PhysicsSceneSystem* phys = ActivePhysicsSystem(scene);

    // Step buoyancy for all BuoyancyComponent entities
    auto buoyView = scene.Registry().view<BuoyancyComponent, TransformComponent>();
    for (Entity e : buoyView) {
        ApplyBuoyancyToEntity(scene, e, kNullEntity, seconds);
    }

    // Update SwimmingComponent & apply neutral buoyancy / water drag / flow when swimming
    auto swimView = scene.Registry().view<SwimmingComponent, TransformComponent>();
    for (Entity e : swimView) {
        auto& sw = swimView.get<SwimmingComponent>(e);
        const auto& tr = swimView.get<TransformComponent>(e);
        Entity wb = kNullEntity;
        sw.isSwimming = IsUnderwater(scene, tr.position, &wb, true, now);
        sw.submersionDepth = sw.isSwimming
                                 ? std::max(0.0f, SampleWaterHeight(scene, wb, tr.position, now) - tr.position.y)
                                 : 0.0f;

        if (sw.isSwimming && phys && !scene.Registry().all_of<BuoyancyComponent>(e)) {
            if (const auto* rb = scene.Registry().try_get<RigidBodyComponent>(e)) {
                const f32 mass = std::max(1.0f, rb->mass);
                Math::Vec3 vel{0.0f, 0.0f, 0.0f};
                phys->GetLinearVelocity(scene, e, vel);
                const f32 depthError = sw.submersionDepth - sw.neutralBuoyancyDepth;
                const f32 verticalForce = mass * (kGravity + depthError * 12.0f - vel.y * 4.0f);
                const Math::Vec3 flow = SampleWaterFlow(scene, wb, tr.position, sw.submersionDepth, now);
                const Math::Vec3 horizForce{
                    (flow.x - vel.x) * mass * 2.5f,
                    verticalForce,
                    (flow.z - vel.z) * mass * 2.5f,
                };
                phys->ApplyForce(scene, e, horizForce);
            }
        }
    }

    auto fxView = scene.Registry().view<UnderwaterEffectsComponent, TransformComponent>();
    for (Entity e : fxView) {
        auto& fx = fxView.get<UnderwaterEffectsComponent>(e);
        if (!fx.enabled) { fx.isUnderwater = false; continue; }
        const auto& tr = fxView.get<TransformComponent>(e);
        Entity wb = kNullEntity;
        fx.isUnderwater = IsUnderwater(scene, tr.position, &wb, true, now);
    }
}

void WaterscapeSystem::Update(Scene& /*scene*/, f64 /*seconds*/) {}

RegistrationToken RegisterWaterscapeSystem(SceneSystemRegistry& registry) {
    // Run before PhysicsSceneSystem (order 0) so buoyancy/swimming forces apply
    // on the same FixedUpdate step without a 1-frame lag.
    return registry.Register(std::make_unique<WaterscapeSystem>(), -10);
}

}  // namespace Luma::Waterscape

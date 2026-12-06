#include "Luma/Waterscape/Render/WaterRenderBridge.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "Luma/CRXSH/Water/GerstnerWaveField.hpp"
#include "Luma/CRXSH/Water/ShallowWaterSimulator.hpp"
#include "Luma/RHI/MeshData.h"
#include "Luma/RHI/SceneRenderer.h"
#include "Luma/Scene/Components.h"
#include "Luma/Waterscape/Components/WaterComponents.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"

namespace Luma::Waterscape {

namespace {

// Highest per-axis tessellation we will build for one water body. 160 keeps the
// densest body at ~26k verts while being fine enough (~1.25 m cells) to resolve
// the live shallow-water ripple field (also a 1.25 m grid) instead of smoothing
// it into a flat sheet.
constexpr u32 kMaxSurfaceRes = 160u;

std::uint64_t WaterMeshKey(std::uint32_t generation, std::uint32_t entity) {
    return 0x7A7E'0000'0000'0000ull | (static_cast<std::uint64_t>(generation) << 32) |
           static_cast<std::uint64_t>(entity);
}

// Samples a water body's surface by combining its Gerstner swell (built ONCE per
// body, not per vertex) with the live shallow-water ripple heightfield. Mirrors
// WaterscapeSystem::SampleWaterHeight/Normal but hoists the expensive wave-field
// construction out of the per-vertex loop so high tessellation stays cheap.
struct SurfaceField {
    bool useGerstner = true;
    CRXSH::Water::GerstnerWaveField gerstner;
    const CRXSH::Water::ShallowWaterSimulator* ripples = nullptr;
    f32 baseY = 0.0f;

    static SurfaceField Build(const Scene& scene, Entity e, const WaterBodyComponent& wb,
                              const WaterSurfaceComponent* surf, f32 baseWorldY) {
        SurfaceField f;
        f.baseY = baseWorldY;
        f.useGerstner = !surf || surf->enableGerstnerWaves;
        f.gerstner = WaterscapeSystem::BuildWaveField(wb, baseWorldY);
        if (const auto* sys = ActiveWaterscapeSystem(const_cast<Scene&>(scene))) {
            f.ripples = sys->ActiveRipples(scene);
        }
        (void)e;
        return f;
    }

    f32 Height(f32 wx, f32 wz, f64 t) const {
        f32 h = baseY;
        if (useGerstner) h = gerstner.sampleHeight({wx, baseY, wz}, static_cast<CRXSH::Real>(t));
        if (ripples) h += ripples->sampleHeight({wx, baseY, wz}, static_cast<CRXSH::Real>(t));
        return h;
    }

    Math::Vec3 Normal(f32 wx, f32 wz, f64 t) const {
        Math::Vec3 n{0.0f, 1.0f, 0.0f};
        if (useGerstner) {
            auto g = gerstner.sampleNormal({wx, baseY, wz}, static_cast<CRXSH::Real>(t));
            n = {g.x, g.y, g.z};
        }
        if (ripples) {
            auto rn = ripples->sampleNormal({wx, baseY, wz}, static_cast<CRXSH::Real>(t));
            n.x += rn.x;
            n.z += rn.z;
            n.y = std::max(0.05f, n.y);
            const f32 len = std::sqrt(Math::Dot(n, n));
            if (len > 1e-5f) n = n * (1.0f / len);
        }
        return n;
    }
};

// Adaptive tessellation: target ~1.25 m cells (matching the ripple grid) so the
// dynamic surface reads as moving water, clamped to [requested, kMaxSurfaceRes].
u32 AdaptiveRes(u32 requested, f32 halfExtent) {
    const u32 byCell = static_cast<u32>(std::ceil((halfExtent * 2.0f) / 1.25f));
    return std::clamp(std::max(requested, byCell), 2u, kMaxSurfaceRes);
}

void BuildGridWaterMesh(const Scene& scene, Entity e, const TransformComponent& tr,
                        const WaterBodyComponent& wb, const WaterSurfaceComponent* surf,
                        u32 resX, u32 resZ, f64 timeSeconds, MeshData& outMesh) {
    const f32 halfX = wb.infiniteExtent ? std::min(wb.boundsHalfExtents.x, 250.0f) : std::max(wb.boundsHalfExtents.x, 1.0f);
    const f32 halfZ = wb.infiniteExtent ? std::min(wb.boundsHalfExtents.z, 250.0f) : std::max(wb.boundsHalfExtents.z, 1.0f);

    resX = AdaptiveRes(resX, halfX);
    resZ = AdaptiveRes(resZ, halfZ);

    const Math::Mat4 worldMat = tr.Matrix();
    const f32* m = worldMat.m;
    const f32 baseWorldY = tr.position.y + wb.waterLevel;
    const SurfaceField field = SurfaceField::Build(scene, e, wb, surf, baseWorldY);

    const u32 cols = resX + 1;
    const u32 rows = resZ + 1;
    outMesh.vertices.clear();
    outMesh.vertices.reserve(static_cast<usize>(cols) * rows);
    outMesh.indices.clear();
    outMesh.indices.reserve(static_cast<usize>(resX) * resZ * 6);

    for (u32 z = 0; z < rows; ++z) {
        const f32 v = static_cast<f32>(z) / static_cast<f32>(resZ);
        const f32 lz = (v * 2.0f - 1.0f) * halfZ;
        for (u32 x = 0; x < cols; ++x) {
            const f32 u = static_cast<f32>(x) / static_cast<f32>(resX);
            const f32 lx = (u * 2.0f - 1.0f) * halfX;
            const f32 wx = m[0] * lx + m[8] * lz + m[12];
            const f32 wz = m[2] * lx + m[10] * lz + m[14];
            const f32 wyWorld = field.Height(wx, wz, timeSeconds);
            const f32 waveOffset = wyWorld - baseWorldY;
            const Math::Vec3 n = field.Normal(wx, wz, timeSeconds);

            MeshVertex mv;
            mv.position = {lx, wb.waterLevel + waveOffset, lz};
            mv.normal = n;
            mv.tangent = {1.0f, 0.0f, 0.0f, 1.0f};
            mv.uv0 = {u * (halfX * 0.1f), v * (halfZ * 0.1f)};
            outMesh.vertices.push_back(mv);
        }
    }

    for (u32 z = 0; z < resZ; ++z) {
        for (u32 x = 0; x < resX; ++x) {
            const u32 i0 = z * cols + x;
            const u32 i1 = i0 + 1;
            const u32 i2 = i0 + cols;
            const u32 i3 = i2 + 1;
            outMesh.indices.push_back(i0);
            outMesh.indices.push_back(i2);
            outMesh.indices.push_back(i1);
            outMesh.indices.push_back(i1);
            outMesh.indices.push_back(i2);
            outMesh.indices.push_back(i3);
        }
    }

    outMesh.sections = {{0, static_cast<u32>(outMesh.indices.size()), "WaterSurface"}};
}

void BuildRiverSplineMesh(const Scene& scene, Entity e, const WaterBodyComponent& wb,
                          const WaterSurfaceComponent* surf, const WaterSplineComponent& spline,
                          f64 timeSeconds, MeshData& outMesh) {
    const f32 baseWorldY = wb.waterLevel;
    const SurfaceField field = SurfaceField::Build(scene, e, wb, surf, baseWorldY);
    const usize nPts = spline.controlPoints.size();
    const f32 halfW = std::max(0.5f, spline.riverWidth * 0.5f);

    outMesh.vertices.clear();
    outMesh.vertices.reserve(nPts * 2);
    outMesh.indices.clear();
    outMesh.indices.reserve((nPts - 1) * 6);

    f32 accumDist = 0.0f;
    for (usize i = 0; i < nPts; ++i) {
        const Math::Vec3& p = spline.controlPoints[i];
        Math::Vec3 dir{1.0f, 0.0f, 0.0f};
        if (i + 1 < nPts) {
            dir = spline.controlPoints[i + 1] - p;
        } else if (i > 0) {
            dir = p - spline.controlPoints[i - 1];
        }
        dir.y = 0.0f;
        const f32 len = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        if (len > 1e-4f) {
            dir.x /= len;
            dir.z /= len;
        } else {
            dir = {1.0f, 0.0f, 0.0f};
        }
        const Math::Vec3 right{-dir.z, 0.0f, dir.x};

        if (i > 0) {
            const Math::Vec3 d = p - spline.controlPoints[i - 1];
            accumDist += std::sqrt(Math::Dot(d, d));
        }

        for (int side = -1; side <= 1; side += 2) {
            const Math::Vec3 wp = p + right * (static_cast<f32>(side) * halfW);
            const f32 wy = field.Height(wp.x, wp.z, timeSeconds);
            const Math::Vec3 n = field.Normal(wp.x, wp.z, timeSeconds);
            MeshVertex mv;
            mv.position = {wp.x, wy + (p.y - wb.waterLevel), wp.z};
            mv.normal = n;
            mv.tangent = {right.x, 0.0f, right.z, 1.0f};
            mv.uv0 = {side < 0 ? 0.0f : 1.0f, accumDist * 0.1f};
            outMesh.vertices.push_back(mv);
        }
    }

    for (usize i = 0; i + 1 < nPts; ++i) {
        const u32 b0 = static_cast<u32>(i * 2);
        const u32 b1 = b0 + 1;
        const u32 b2 = b0 + 2;
        const u32 b3 = b0 + 3;
        outMesh.indices.push_back(b0);
        outMesh.indices.push_back(b2);
        outMesh.indices.push_back(b1);
        outMesh.indices.push_back(b1);
        outMesh.indices.push_back(b2);
        outMesh.indices.push_back(b3);
    }

    outMesh.sections = {{0, static_cast<u32>(outMesh.indices.size()), "WaterSurface"}};
}

}  // namespace

void WaterRenderBridge::Sync(Scene& scene, SceneRenderer& renderer, std::vector<SceneInstance>& instances,
                             f64 timeSeconds, Entity selectedEntity,
                             const MaterialResolver& resolveMaterial) {
    entt::registry& reg = scene.Registry();
    std::unordered_set<std::uint32_t> alive;
    MeshData mesh;

    auto view = reg.view<const WaterBodyComponent, const TransformComponent>();
    for (Entity e : view) {
        const auto& wb = view.get<const WaterBodyComponent>(e);
        const auto& tr = view.get<const TransformComponent>(e);
        const auto* surf = reg.try_get<WaterSurfaceComponent>(e);
        const auto* spline = reg.try_get<WaterSplineComponent>(e);

        // ParticleFluid bodies have no displaced surface plane — the simulated
        // particle fluid is the visible water. Skip the mesh (any previously
        // built one is released by the liveness sweep below).
        if (wb.simulationMode == WaterSimulationMode::ParticleFluid) {
            continue;
        }

        if (wb.kind == WaterBodyKind::River && spline && spline->controlPoints.size() >= 2) {
            BuildRiverSplineMesh(scene, e, wb, surf, *spline, timeSeconds, mesh);
        } else {
            const u32 rx = surf ? surf->meshResolutionX : 32u;
            const u32 rz = surf ? surf->meshResolutionZ : 32u;
            BuildGridWaterMesh(scene, e, tr, wb, surf, rx, rz, timeSeconds, mesh);
        }

        if (mesh.vertices.empty() || mesh.indices.empty()) continue;

        const std::uint32_t key = static_cast<std::uint32_t>(e);
        alive.insert(key);
        MeshHandle handle = kInvalidHandle;
        auto it = m_meshes.find(key);
        if (it != m_meshes.end()) {
            handle = it->second;
            renderer.UpdateDynamicMesh(handle, mesh);
        } else {
            handle = renderer.UploadMesh(WaterMeshKey(m_generation, key), mesh);
            if (handle != kInvalidHandle) m_meshes.emplace(key, handle);
        }

        if (handle != kInvalidHandle) {
            SceneInstance inst;
            inst.model = (wb.kind == WaterBodyKind::River && spline && spline->controlPoints.size() >= 2)
                             ? Math::Mat4::Identity()
                             : tr.Matrix();
            inst.mesh = handle;
            inst.sectionCount = 1;
            inst.sectionMaterials[0] = resolveMaterial ? resolveMaterial(wb.surfaceMaterial)
                                                       : kDefaultMaterialHandle;
            inst.selected = (selectedEntity == e);
            instances.push_back(std::move(inst));
        }
    }

    for (auto it = m_meshes.begin(); it != m_meshes.end();) {
        if (!alive.contains(it->first)) {
            renderer.ReleaseMesh(it->second);
            it = m_meshes.erase(it);
        } else {
            ++it;
        }
    }
}

void WaterRenderBridge::Clear(SceneRenderer& renderer) {
    for (auto& [entity, handle] : m_meshes) {
        renderer.ReleaseMesh(handle);
    }
    m_meshes.clear();
    ++m_generation;
}

}  // namespace Luma::Waterscape

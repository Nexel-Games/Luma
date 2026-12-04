#include "Luma/Waterscape/Render/WaterRenderBridge.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "Luma/RHI/MeshData.h"
#include "Luma/RHI/SceneRenderer.h"
#include "Luma/Scene/Components.h"
#include "Luma/Waterscape/Components/WaterComponents.h"
#include "Luma/Waterscape/System/WaterscapeSystem.h"

namespace Luma::Waterscape {

namespace {

std::uint64_t WaterMeshKey(std::uint32_t generation, std::uint32_t entity) {
    return 0x7A7E'0000'0000'0000ull | (static_cast<std::uint64_t>(generation) << 32) |
           static_cast<std::uint64_t>(entity);
}

void BuildGridWaterMesh(const Scene& scene, Entity e, const TransformComponent& tr,
                        const WaterBodyComponent& wb, u32 resX, u32 resZ, f64 timeSeconds,
                        MeshData& outMesh) {
    resX = std::clamp(resX, 2u, 96u);
    resZ = std::clamp(resZ, 2u, 96u);

    const f32 halfX = wb.infiniteExtent ? std::min(wb.boundsHalfExtents.x, 250.0f) : std::max(wb.boundsHalfExtents.x, 1.0f);
    const f32 halfZ = wb.infiniteExtent ? std::min(wb.boundsHalfExtents.z, 250.0f) : std::max(wb.boundsHalfExtents.z, 1.0f);

    const Math::Mat4 worldMat = tr.Matrix();
    const f32* m = worldMat.m;
    const f32 baseWorldY = tr.position.y + wb.waterLevel;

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
            const Math::Vec3 samplePt{wx, baseWorldY, wz};
            const f32 wyWorld = WaterscapeSystem::SampleWaterHeight(scene, e, samplePt, timeSeconds);
            const f32 waveOffset = wyWorld - baseWorldY;
            const Math::Vec3 n = WaterscapeSystem::SampleWaterNormal(scene, e, samplePt, timeSeconds);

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
                          const WaterSplineComponent& spline, f64 timeSeconds, MeshData& outMesh) {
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
            const f32 wy = WaterscapeSystem::SampleWaterHeight(scene, e, wp, timeSeconds);
            const Math::Vec3 n = WaterscapeSystem::SampleWaterNormal(scene, e, wp, timeSeconds);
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

        if (wb.kind == WaterBodyKind::River && spline && spline->controlPoints.size() >= 2) {
            BuildRiverSplineMesh(scene, e, wb, *spline, timeSeconds, mesh);
        } else {
            const u32 rx = surf ? surf->meshResolutionX : 32u;
            const u32 rz = surf ? surf->meshResolutionZ : 32u;
            BuildGridWaterMesh(scene, e, tr, wb, rx, rz, timeSeconds, mesh);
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

#include "LandscapeSystem.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <unordered_set>

#include "Luma/Core/Log.h"
#include "Luma/RHI/DebugDraw.h"
#include "Luma/Scene/Components.h"
#include "Luma/Terrain/TerrainIO.h"
#include "Luma/Terrain/TerrainMesh.h"

namespace Luma::Editor {
namespace {

using Math::Mat4;
using Math::Vec2;
using Math::Vec3;

Vec3 MulPoint(const Mat4& m, const Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

Vec3 MulDir(const Mat4& m, const Vec3& d) {
    return {m.m[0] * d.x + m.m[4] * d.y + m.m[8] * d.z, m.m[1] * d.x + m.m[5] * d.y + m.m[9] * d.z,
            m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z};
}

// Horizontal scale of the actor (local metres -> world metres).
f32 HorizontalScale(const Mat4& m) {
    const f32 sx = std::sqrt(m.m[0] * m.m[0] + m.m[1] * m.m[1] + m.m[2] * m.m[2]);
    return sx > 1e-6f ? sx : 1.0f;
}

bool LayoutValid(const LandscapeComponent& ls) {
    if (ls.sectionSize < 1 || ls.sectionSize > 255) return false;
    if (ls.componentsX < 1 || ls.componentsY < 1 || ls.componentsX > 64 || ls.componentsY > 64) return false;
    if (!(ls.quadSize > 0.0f) || !(ls.heightScale > 0.0f)) return false;
    return true;
}

Terrain::TerrainConfig ConfigOf(const LandscapeComponent& ls) {
    Terrain::TerrainConfig c;
    c.sectionSizeQuads = ls.sectionSize;
    c.numComponentsX = ls.componentsX;
    c.numComponentsY = ls.componentsY;
    c.quadSize = ls.quadSize;
    c.heightScale = ls.heightScale;
    return c;
}

// Highest LOD that still leaves a component at least 4 quads across.
u32 MaxLod(u32 sectionSize) {
    u32 lod = 0;
    while ((sectionSize >> (lod + 1)) >= 4) ++lod;
    return lod;
}

}  // namespace

void LandscapeSystem::InitializeFlat(LandscapeComponent& ls) {
    const usize count = static_cast<usize>(ls.VertsX()) * ls.VertsY();
    const std::vector<u16> heights(count, static_cast<u16>(Terrain::kHeightMidpoint));
    ls.heightData = Terrain::TerrainIO::EncodeHeights(heights);
    ++ls.revision;
}

u64 LandscapeSystem::LayoutKey(const LandscapeComponent& ls) {
    u64 h = 1469598103934665603ull;
    auto mix = [&](u64 v) { h = (h ^ v) * 1099511628211ull; };
    mix(ls.sectionSize);
    mix(ls.componentsX);
    mix(ls.componentsY);
    u32 bits = 0;
    std::memcpy(&bits, &ls.quadSize, 4);
    mix(bits);
    std::memcpy(&bits, &ls.heightScale, 4);
    mix(bits);
    return h;
}

Entity LandscapeSystem::FindLandscape(const Scene& scene) const {
    auto view = scene.Registry().view<const LandscapeComponent>();
    return view.begin() == view.end() ? kNullEntity : *view.begin();
}

Mat4 LandscapeSystem::LandscapeMatrix(const Scene& scene, Entity e) const {
    if (const auto* tf = scene.Registry().try_get<TransformComponent>(e)) return tf->Matrix();
    return Mat4::Identity();
}

bool LandscapeSystem::SyncTerrain(LandscapeComponent& ls) {
    if (!LayoutValid(ls)) return false;
    const u64 key = LayoutKey(ls);
    const bool layoutChanged = key != m_layoutKey || !m_terrain.Valid();
    // Mid-stroke the TerrainData is the source of truth (the component is
    // re-encoded from it); otherwise follow the component (load, undo, edits).
    // `revision` is the component's mesh-invalidation counter: comparing it is
    // O(1), so an unchanged landscape costs nothing per frame (the old code
    // hashed the whole base64 heightmap string every frame).
    if (!layoutChanged && (m_stroking || ls.revision == m_syncedRevision)) return true;

    const Terrain::TerrainConfig cfg = ConfigOf(ls);
    Terrain::TerrainData fresh(cfg);
    const usize count = static_cast<usize>(cfg.VertsX()) * cfg.VertsY();
    if (!ls.heightData.empty()) {
        if (auto heights = Terrain::TerrainIO::DecodeHeights(ls.heightData, count)) {
            for (u32 y = 0; y < cfg.VertsY(); ++y)
                for (u32 x = 0; x < cfg.VertsX(); ++x)
                    fresh.SetRawHeight(x, y, (*heights)[static_cast<usize>(y) * cfg.VertsX() + x]);
        } else {
            // The layout changed (e.g. Components edited in the Details panel) or
            // the data is damaged: start flat at the new size rather than crash.
            LUMA_USER_WARN("Landscape", "Height data does not match a {}x{} landscape; it was reset to flat",
                           cfg.VertsX(), cfg.VertsY());
            ls.heightData = Terrain::TerrainIO::EncodeHeights(fresh.Heights());
        }
    } else {
        ls.heightData = Terrain::TerrainIO::EncodeHeights(fresh.Heights());
    }
    m_terrain = std::move(fresh);
    m_layoutKey = key;
    m_syncedRevision = ls.revision;
    m_componentRevision.assign(static_cast<usize>(ls.componentsX) * ls.componentsY, ++m_meshSerial);
    return true;
}

void LandscapeSystem::Encode(LandscapeComponent& ls) {
    ls.heightData = Terrain::TerrainIO::EncodeHeights(m_terrain.Heights());
    ++ls.revision;
    m_syncedRevision = ls.revision;  // our own write: don't trigger a re-decode next frame
}

void LandscapeSystem::MarkDirty(const Vec2& c, f32 radius) {
    const Terrain::TerrainConfig& cfg = m_terrain.Config();
    const f32 compSize = static_cast<f32>(cfg.sectionSizeQuads) * cfg.quadSize;
    // Normals read one vertex beyond the brush, so neighbours of the edited
    // vertices change too.
    const f32 r = radius + cfg.quadSize * 2.0f;
    auto toComp = [&](f32 v, f32 extent) {
        return static_cast<i32>(std::floor((v + extent * 0.5f) / compSize));
    };
    const i32 x0 = std::max(toComp(c.x - r, cfg.ExtentX()), 0);
    const i32 x1 = std::min(toComp(c.x + r, cfg.ExtentX()), static_cast<i32>(cfg.numComponentsX) - 1);
    const i32 y0 = std::max(toComp(c.y - r, cfg.ExtentY()), 0);
    const i32 y1 = std::min(toComp(c.y + r, cfg.ExtentY()), static_cast<i32>(cfg.numComponentsY) - 1);
    ++m_meshSerial;
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x)
            m_componentRevision[static_cast<usize>(y) * cfg.numComponentsX + static_cast<usize>(x)] = m_meshSerial;
}

void LandscapeSystem::Clear(SceneRenderer* renderer) {
    if (renderer) {
        for (auto& [index, mesh] : m_meshes) {
            if (mesh.handle != kInvalidHandle) renderer->ReleaseMesh(mesh.handle);
        }
    }
    m_meshes.clear();
    m_resident.clear();
}

void LandscapeSystem::Update(Scene& scene, SceneRenderer* renderer, const Vec3& viewer) {
    const Entity e = FindLandscape(scene);
    if (e != m_entity) {
        Clear(renderer);
        m_entity = e;
        m_layoutKey = 0;
        m_stroking = false;
        m_rampPoints = 0;
        m_selectedProxies.clear();
    }
    m_stats = {};
    if (e == kNullEntity) {
        m_terrain = {};
        return;
    }
    auto& ls = scene.Registry().get<LandscapeComponent>(e);
    const u64 keyBefore = m_layoutKey;
    if (!SyncTerrain(ls)) {
        Clear(renderer);
        return;
    }
    if (keyBefore != m_layoutKey) Clear(renderer);  // component indices changed meaning

    const Terrain::TerrainConfig& cfg = m_terrain.Config();
    const Mat4 model = LandscapeMatrix(scene, e);
    const f32 scale = HorizontalScale(model);
    const Vec3 local = MulPoint(Math::Inverse(model), viewer);

    const f32 compSize = static_cast<f32>(cfg.sectionSizeQuads) * cfg.quadSize;
    Terrain::StreamingConfig sc;
    sc.loadRadius = std::max(ls.streamingDistance, 1.0f) / scale;
    sc.lod0Distance = compSize * 1.5f;
    sc.lodStepDistance = compSize * 2.0f;
    sc.maxLod = MaxLod(cfg.sectionSizeQuads);
    m_resident = Terrain::ComputeDesiredCells(cfg, {local.x, local.z}, sc, std::max(ls.gridSize, 1u));

    std::unordered_set<u32> wanted;
    std::unordered_set<u64> proxies;
    // New meshes per frame are budgeted so a large landscape streams in over a
    // few frames instead of stalling one; edited (already resident) components
    // always rebuild at once so sculpting stays live.
    u32 budget = 24;
    for (const Terrain::CellState& cell : m_resident) {
        const u32 index = static_cast<u32>(cell.cy) * cfg.numComponentsX + static_cast<u32>(cell.cx);
        wanted.insert(index);
        proxies.insert((static_cast<u64>(static_cast<u32>(cell.proxyY)) << 32) | static_cast<u32>(cell.proxyX));
        if (!renderer) continue;
        ComponentMesh& mesh = m_meshes[index];
        const u64 revision = m_componentRevision[index];
        const bool fresh = mesh.handle == kInvalidHandle;
        if (!fresh && mesh.lod == cell.lod && mesh.revision == revision) continue;
        if ((fresh || mesh.lod != cell.lod) && mesh.revision == revision) {
            if (budget == 0) continue;
            --budget;
        }
        const f32 skirt = std::max(cfg.quadSize * static_cast<f32>(1u << cell.lod) * 2.0f, 0.5f);
        const MeshData data = Terrain::BuildComponentMesh(m_terrain, static_cast<u32>(cell.cx),
                                                          static_cast<u32>(cell.cy), cell.lod, skirt);
        const MeshHandle handle = renderer->UploadMesh(0x4C414E44ull << 32 ^ ++m_meshSerial, data);
        if (handle == kInvalidHandle) continue;
        if (mesh.handle != kInvalidHandle) renderer->ReleaseMesh(mesh.handle);
        mesh = {handle, cell.lod, revision};
    }
    // Unload components whose proxy left the streaming range.
    for (auto it = m_meshes.begin(); it != m_meshes.end();) {
        if (wanted.count(it->first)) {
            ++it;
            continue;
        }
        if (renderer && it->second.handle != kInvalidHandle) renderer->ReleaseMesh(it->second.handle);
        it = m_meshes.erase(it);
    }

    // A layout / grid size change can leave selected cells outside the grid.
    const u32 pcx = Terrain::ProxyCountX(cfg, ls.gridSize), pcy = Terrain::ProxyCountY(cfg, ls.gridSize);
    std::erase_if(m_selectedProxies, [&](const auto& p) { return p.first >= pcx || p.second >= pcy; });
    m_stats.proxiesTotal = pcx * pcy;
    m_stats.proxiesResident = static_cast<u32>(proxies.size());
    m_stats.componentsTotal = cfg.ComponentCount();
    u32 drawn = 0;
    for (const auto& [index, mesh] : m_meshes) drawn += mesh.handle != kInvalidHandle ? 1u : 0u;
    m_stats.componentsResident = drawn;
    m_stats.verticesX = cfg.VertsX();
    m_stats.verticesY = cfg.VertsY();
}

void LandscapeSystem::AppendInstances(const Scene& scene, Entity selected, MaterialHandle material,
                                      std::vector<SceneInstance>& out) const {
    if (m_entity == kNullEntity || !scene.IsValid(m_entity)) return;
    const Mat4 model = LandscapeMatrix(scene, m_entity);
    for (const auto& [index, mesh] : m_meshes) {
        if (mesh.handle == kInvalidHandle) continue;
        SceneInstance instance;
        instance.model = model;
        instance.mesh = mesh.handle;
        instance.sectionMaterials[0] = material;
        instance.sectionCount = 1;
        instance.selected = selected == m_entity;
        out.push_back(std::move(instance));
    }
}

bool LandscapeSystem::Raycast(const Scene& scene, const Vec3& origin, const Vec3& direction,
                              Vec3& worldHit) const {
    if (m_entity == kNullEntity || !m_terrain.Valid() || !scene.IsValid(m_entity)) return false;
    const Mat4 model = LandscapeMatrix(scene, m_entity);
    const Mat4 inv = Math::Inverse(model);
    Vec3 hit;
    if (!m_terrain.Raycast(MulPoint(inv, origin), MulDir(inv, direction), 1.0e6f, hit)) return false;
    worldHit = MulPoint(model, hit);
    return true;
}

bool LandscapeSystem::Stroke(Scene& scene, const Vec3& origin, const Vec3& direction,
                             const LandscapeBrushSettings& brush, bool invert, f32 dt) {
    if (m_entity == kNullEntity || !scene.IsValid(m_entity) || !m_terrain.Valid()) return false;
    const Mat4 model = LandscapeMatrix(scene, m_entity);
    const Mat4 inv = Math::Inverse(model);
    Vec3 hit;
    if (!m_terrain.Raycast(MulPoint(inv, origin), MulDir(inv, direction), 1.0e6f, hit)) return false;

    const bool starting = !m_stroking;
    m_stroking = true;
    if (brush.tool == LandscapeSculptTool::Ramp) {
        // Ramp: each click places a point (a third click starts over).
        if (starting) {
            if (m_rampPoints >= 2) m_rampPoints = 0;
            m_rampWorld[m_rampPoints++] = MulPoint(model, hit);
        }
        return false;
    }
    if (starting) m_flattenHeight = hit.y;

    const f32 scale = HorizontalScale(model);
    const f32 radius = std::max(brush.radius / scale, 0.01f);
    const f32 strength = std::clamp(brush.strength, 0.0f, 1.0f);
    const f32 step = std::clamp(dt, 0.0f, 0.1f);
    Terrain::SculptBrush b;
    b.centre = {hit.x, hit.z};
    b.radius = radius;
    b.falloff = std::clamp(brush.falloff, 0.0f, 1.0f);
    b.falloffType = brush.falloffType;
    switch (brush.tool) {
        case LandscapeSculptTool::Sculpt:
        case LandscapeSculptTool::Erase: {
            // Raise rate scales with the brush so big brushes build big forms.
            const f32 sign = (brush.tool == LandscapeSculptTool::Erase) != invert ? -1.0f : 1.0f;
            b.mode = Terrain::SculptMode::Raise;
            b.amount = sign * strength * radius * step;
            break;
        }
        case LandscapeSculptTool::Smooth:
            b.mode = Terrain::SculptMode::Smooth;
            // Gentle per-dab blend: the wide low-pass kernel removes sharp edges
            // quickly, so a smaller rate keeps smoothing gradual instead of
            // collapsing the area toward flat.
            b.rate = std::clamp(strength * step * 6.0f, 0.0f, 1.0f);
            break;
        case LandscapeSculptTool::Flatten:
            b.mode = Terrain::SculptMode::Flatten;
            b.rate = std::clamp(strength * step * 6.0f, 0.0f, 1.0f);
            b.flattenHeight = m_flattenHeight;
            break;
        case LandscapeSculptTool::Erosion:
            b.mode = Terrain::SculptMode::Erosion;
            b.rate = std::clamp(strength * step * 10.0f, 0.0f, 1.0f);
            b.erosionTalusDeg = brush.erosionTalusDeg;
            break;
        case LandscapeSculptTool::Noise:
            b.mode = Terrain::SculptMode::Noise;
            b.amount = (invert ? -1.0f : 1.0f) * strength * radius * 0.5f * step;
            b.noiseScale = 4.0f / radius;
            break;
        case LandscapeSculptTool::Ramp:
            return false;
    }
    if (Terrain::ApplySculpt(m_terrain, b) == 0) return false;
    MarkDirty(b.centre, radius);
    // Defer the full-heightmap re-encode (base64 of the whole field + hash) to
    // EndStroke: the live mesh rebuilds from m_terrain via MarkDirty, and
    // heightData is only needed for save / re-decode, so encoding every dab was
    // pure waste (O(vertices) per frame of a held brush).
    m_dirtyEncode = true;
    return true;
}

void LandscapeSystem::EndStroke(Scene& scene) {
    m_stroking = false;
    if (m_dirtyEncode && m_entity != kNullEntity && scene.IsValid(m_entity)) {
        Encode(scene.Registry().get<LandscapeComponent>(m_entity));
        m_dirtyEncode = false;
    }
}

void LandscapeSystem::ApplyHeightPatch(Scene& scene, Entity e, u32 x0, u32 y0, u32 w, u32 h,
                                       const std::vector<u16>& raw) {
    if (w == 0 || h == 0 || raw.size() != static_cast<usize>(w) * h) return;
    if (!scene.IsValid(e) || !scene.Registry().all_of<LandscapeComponent>(e)) return;
    auto& ls = scene.Registry().get<LandscapeComponent>(e);
    // Make `e` the live landscape and decode it when it is not already.
    if (m_entity != e || !m_terrain.Valid()) {
        m_entity = e;
        m_layoutKey = 0;
        if (!SyncTerrain(ls)) return;
    }
    const Terrain::TerrainConfig& cfg = m_terrain.Config();
    const u32 vertsX = cfg.numComponentsX * cfg.sectionSizeQuads + 1;
    const u32 vertsY = cfg.numComponentsY * cfg.sectionSizeQuads + 1;
    if (x0 + w > vertsX || y0 + h > vertsY) return;  // layout changed since the edit

    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i) m_terrain.SetRawHeight(x0 + i, y0 + j, raw[static_cast<usize>(j) * w + i]);

    // Rebuild the components under the patch (MarkDirty works in local metres).
    const f32 q = cfg.quadSize;
    const Vec2 centre{(static_cast<f32>(x0) + static_cast<f32>(x0 + w - 1)) * 0.5f * q - cfg.ExtentX() * 0.5f,
                      (static_cast<f32>(y0) + static_cast<f32>(y0 + h - 1)) * 0.5f * q - cfg.ExtentY() * 0.5f};
    const f32 radius = 0.5f * q * static_cast<f32>(std::max(w, h));
    MarkDirty(centre, radius);
    Encode(ls);
}

bool LandscapeSystem::ApplyRamp(Scene& scene, const LandscapeBrushSettings& brush) {
    if (m_rampPoints < 2 || m_entity == kNullEntity || !scene.IsValid(m_entity)) return false;
    auto& ls = scene.Registry().get<LandscapeComponent>(m_entity);
    const Mat4 model = LandscapeMatrix(scene, m_entity);
    const Mat4 inv = Math::Inverse(model);
    const Vec3 a = MulPoint(inv, m_rampWorld[0]);
    const Vec3 c = MulPoint(inv, m_rampWorld[1]);
    const f32 radius = std::max(brush.radius / HorizontalScale(model), 0.01f);
    Terrain::SculptBrush b;
    b.mode = Terrain::SculptMode::Ramp;
    b.radius = radius;
    b.falloff = std::clamp(brush.falloff, 0.0f, 1.0f);
    b.falloffType = brush.falloffType;
    b.rate = 1.0f;
    b.rampStart = a;
    b.rampEnd = c;
    const f32 len = std::sqrt((c.x - a.x) * (c.x - a.x) + (c.z - a.z) * (c.z - a.z));
    const u32 steps = std::max(1u, static_cast<u32>(len / std::max(radius * 0.25f, 0.05f)));
    u32 touched = 0;
    for (u32 i = 0; i <= steps; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(steps);
        b.centre = {a.x + (c.x - a.x) * t, a.z + (c.z - a.z) * t};
        touched += Terrain::ApplySculpt(m_terrain, b);
        MarkDirty(b.centre, radius);
    }
    m_rampPoints = 0;
    if (touched == 0) return false;
    Encode(ls);
    return true;
}

bool LandscapeSystem::ProxyAtLocal(f32 x, f32 z, u32 gridSize, u32& px, u32& py) const {
    if (!m_terrain.Valid()) return false;
    const Terrain::TerrainConfig& cfg = m_terrain.Config();
    const f32 compSize = static_cast<f32>(cfg.sectionSizeQuads) * cfg.quadSize;
    const f32 fx = (x + cfg.ExtentX() * 0.5f) / compSize;
    const f32 fz = (z + cfg.ExtentY() * 0.5f) / compSize;
    if (fx < 0.0f || fz < 0.0f) return false;
    const u32 cx = static_cast<u32>(fx), cz = static_cast<u32>(fz);
    // The far edge belongs to the last component.
    const u32 cxc = std::min(cx, cfg.numComponentsX - 1), czc = std::min(cz, cfg.numComponentsY - 1);
    if (cx > cfg.numComponentsX || cz > cfg.numComponentsY) return false;
    const u32 g = std::max(gridSize, 1u);
    px = cxc / g;
    py = czc / g;
    return true;
}

bool LandscapeSystem::SelectProxyAt(const Scene& scene, const Vec3& worldHit, bool additive) {
    if (m_entity == kNullEntity || !scene.IsValid(m_entity) || !m_terrain.Valid()) return false;
    const auto& ls = scene.Registry().get<LandscapeComponent>(m_entity);
    const Vec3 local = MulPoint(Math::Inverse(LandscapeMatrix(scene, m_entity)), worldHit);
    u32 px = 0, py = 0;
    if (!ProxyAtLocal(local.x, local.z, ls.gridSize, px, py)) return false;
    const std::pair<u32, u32> key{px, py};
    if (additive) {
        if (!m_selectedProxies.erase(key)) m_selectedProxies.insert(key);
    } else {
        m_selectedProxies = {key};
    }
    return true;
}

bool LandscapeSystem::ProxyResident(u32 px, u32 py) const {
    for (const Terrain::CellState& c : m_resident) {
        if (static_cast<u32>(c.proxyX) == px && static_cast<u32>(c.proxyY) == py) return true;
    }
    return false;
}

void LandscapeSystem::DrawOverlays(const Scene& scene, const LandscapeBrushSettings& brush,
                                   bool showComponents, bool showProxies, bool selectMode) const {
    if (m_entity == kNullEntity || !m_terrain.Valid() || !scene.IsValid(m_entity)) return;
    const Mat4 model = LandscapeMatrix(scene, m_entity);
    const Mat4 inv = Math::Inverse(model);
    const f32 scale = HorizontalScale(model);
    const Terrain::TerrainConfig& cfg = m_terrain.Config();
    auto& dd = DebugDrawer();
    // A point on the surface (local XZ), lifted a little so lines sit on top.
    const f32 lift = std::max(cfg.quadSize * 0.05f, 0.02f);
    auto surface = [&](f32 x, f32 z) { return MulPoint(model, Vec3(x, m_terrain.SampleWorldHeight(x, z) + lift, z)); };

    if (selectMode) {
        // Partition cells: hovered (white) and selected (orange) outlined on
        // the surface, with a few inset rings so the cell reads as filled.
        const auto& ls = scene.Registry().get<LandscapeComponent>(m_entity);
        const u32 g = std::max(ls.gridSize, 1u);
        const f32 cell = static_cast<f32>(cfg.sectionSizeQuads) * cfg.quadSize * static_cast<f32>(g);
        const f32 x0 = -cfg.ExtentX() * 0.5f, z0 = -cfg.ExtentY() * 0.5f;
        const f32 step = std::max(cfg.quadSize * static_cast<f32>(std::max(1u, cfg.sectionSizeQuads / 16)), 0.05f);
        auto edge = [&](f32 ax, f32 az, f32 bx, f32 bz, const Vec3& color) {
            const f32 len = std::max(std::abs(bx - ax), std::abs(bz - az));
            const u32 n = std::max(1u, static_cast<u32>(len / step));
            Vec3 prev = surface(ax, az);
            for (u32 i = 1; i <= n; ++i) {
                const f32 t = static_cast<f32>(i) / static_cast<f32>(n);
                const Vec3 p = surface(ax + (bx - ax) * t, az + (bz - az) * t);
                dd.Line(prev, p, color);
                prev = p;
            }
        };
        auto outline = [&](u32 px, u32 py, const Vec3& color, int rings) {
            const f32 ax = x0 + cell * static_cast<f32>(px), az = z0 + cell * static_cast<f32>(py);
            const f32 bx = std::min(ax + cell, x0 + cfg.ExtentX()), bz = std::min(az + cell, z0 + cfg.ExtentY());
            for (int r = 0; r < rings; ++r) {
                const f32 in = static_cast<f32>(r) * std::max(step * 0.5f, cell * 0.01f);
                edge(ax + in, az + in, bx - in, az + in, color);
                edge(bx - in, az + in, bx - in, bz - in, color);
                edge(bx - in, bz - in, ax + in, bz - in, color);
                edge(ax + in, bz - in, ax + in, az + in, color);
            }
        };
        for (const auto& [px, py] : m_selectedProxies) outline(px, py, {1.0f, 0.55f, 0.1f}, 3);
        if (m_hoverValid) {
            const Vec3 h = MulPoint(inv, m_hover);
            u32 px = 0, py = 0;
            if (ProxyAtLocal(h.x, h.z, g, px, py) && !m_selectedProxies.count({px, py}))
                outline(px, py, {1.0f, 1.0f, 1.0f}, 1);
        }
    } else if (m_hoverValid && brush.tool != LandscapeSculptTool::Ramp) {
        const Vec3 c = MulPoint(inv, m_hover);
        const f32 outer = brush.radius / scale;
        const f32 inner = outer * (1.0f - std::clamp(brush.falloff, 0.0f, 1.0f));
        const bool lowering = brush.tool == LandscapeSculptTool::Erase;
        const Vec3 outerColor = lowering ? Vec3(1.0f, 0.45f, 0.35f) : Vec3(1.0f, 1.0f, 1.0f);
        const Vec3 innerColor = lowering ? Vec3(1.0f, 0.65f, 0.55f) : Vec3(0.75f, 0.85f, 1.0f);
        constexpr u32 kSegments = 64;
        for (const auto& [r, color] : {std::pair{outer, outerColor}, std::pair{inner, innerColor}}) {
            if (r <= 0.01f) continue;
            Vec3 prev = surface(c.x + r, c.z);
            for (u32 i = 1; i <= kSegments; ++i) {
                const f32 a = static_cast<f32>(i) / kSegments * 6.2831853f;
                const Vec3 p = surface(c.x + std::cos(a) * r, c.z + std::sin(a) * r);
                dd.Line(prev, p, color);
                prev = p;
            }
        }
    }
    if (!selectMode && brush.tool == LandscapeSculptTool::Ramp && m_rampPoints > 0) {
        const Vec3 rampColor{1.0f, 0.75f, 0.2f};
        for (int i = 0; i < m_rampPoints; ++i) {
            dd.Line(m_rampWorld[i], m_rampWorld[i] + Vec3(0.0f, brush.radius * 0.5f, 0.0f), rampColor,
                    DebugDraw::Mode::Overlay);
        }
        if (m_rampPoints == 2) dd.Line(m_rampWorld[0], m_rampWorld[1], rampColor, DebugDraw::Mode::Overlay);
        if (m_hoverValid && m_rampPoints == 1) dd.Line(m_rampWorld[0], m_hover, rampColor * 0.6f);
    }

    if (showComponents || showProxies) {
        const auto& ls = scene.Registry().get<LandscapeComponent>(m_entity);
        const f32 compSize = static_cast<f32>(cfg.sectionSizeQuads) * cfg.quadSize;
        const f32 x0 = -cfg.ExtentX() * 0.5f, z0 = -cfg.ExtentY() * 0.5f;
        const u32 g = std::max(ls.gridSize, 1u);
        const f32 step = cfg.quadSize * static_cast<f32>(std::max(1u, cfg.sectionSizeQuads / 16));
        const Vec3 compColor{0.95f, 0.85f, 0.2f};
        const Vec3 proxyColor{0.3f, 0.85f, 1.0f};
        auto lineAlongX = [&](f32 z, const Vec3& color) {
            Vec3 prev = surface(x0, z);
            for (f32 x = x0 + step; x <= x0 + cfg.ExtentX() + step * 0.5f; x += step) {
                const Vec3 p = surface(std::min(x, x0 + cfg.ExtentX()), z);
                dd.Line(prev, p, color);
                prev = p;
            }
        };
        auto lineAlongZ = [&](f32 x, const Vec3& color) {
            Vec3 prev = surface(x, z0);
            for (f32 z = z0 + step; z <= z0 + cfg.ExtentY() + step * 0.5f; z += step) {
                const Vec3 p = surface(x, std::min(z, z0 + cfg.ExtentY()));
                dd.Line(prev, p, color);
                prev = p;
            }
        };
        for (u32 i = 0; i <= cfg.numComponentsY; ++i) {
            const bool proxyEdge = i % g == 0 || i == cfg.numComponentsY;
            if ((proxyEdge && showProxies) || showComponents)
                lineAlongX(z0 + static_cast<f32>(i) * compSize, proxyEdge && showProxies ? proxyColor : compColor);
        }
        for (u32 i = 0; i <= cfg.numComponentsX; ++i) {
            const bool proxyEdge = i % g == 0 || i == cfg.numComponentsX;
            if ((proxyEdge && showProxies) || showComponents)
                lineAlongZ(x0 + static_cast<f32>(i) * compSize, proxyEdge && showProxies ? proxyColor : compColor);
        }
    }
}

}  // namespace Luma::Editor

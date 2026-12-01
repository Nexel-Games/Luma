#include "Luma/Terrain/TerrainMesh.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Luma::Terrain {
namespace {

// Vertex indices sampled across [lo, hi] (inclusive) at `stride`, always ending
// on hi so the boundary is preserved.
std::vector<u32> SampleAxis(u32 lo, u32 hi, u32 stride) {
    std::vector<u32> out;
    if (hi <= lo) { out.push_back(lo); return out; }
    for (u32 v = lo; v < hi; v += stride) out.push_back(v);
    if (out.back() != hi) out.push_back(hi);
    return out;
}

Math::Vec4 SurfaceTangent(const Math::Vec3& n) {
    // World +X projected onto the surface plane.
    Math::Vec3 t{1.0f - n.x * n.x, -n.x * n.y, -n.x * n.z};
    const f32 len = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z);
    if (len < 1e-5f) return {1.0f, 0.0f, 0.0f, 1.0f};
    return {t.x / len, t.y / len, t.z / len, 1.0f};
}

MeshData BuildRange(const TerrainData& terrain, u32 x0, u32 x1, u32 y0, u32 y1, u32 lod) {
    const u32 stride = std::max(1u, 1u << std::min(lod, 16u));
    const std::vector<u32> xs = SampleAxis(x0, x1, stride);
    const std::vector<u32> ys = SampleAxis(y0, y1, stride);
    const usize cols = xs.size(), rows = ys.size();

    MeshData mesh;
    mesh.vertices.resize(cols * rows);
    for (usize r = 0; r < rows; ++r) {
        for (usize c = 0; c < cols; ++c) {
            const u32 vx = xs[c], vy = ys[r];
            MeshVertex& v = mesh.vertices[r * cols + c];
            v.position = terrain.VertexPosition(vx, vy);
            v.normal = terrain.NormalAt(vx, vy);
            v.tangent = SurfaceTangent(v.normal);
            v.uv0 = {v.position.x, v.position.z};  // world-local XZ; shader tiles it
        }
    }
    mesh.indices.reserve((cols - 1) * (rows - 1) * 6);
    for (usize r = 0; r + 1 < rows; ++r) {
        for (usize c = 0; c + 1 < cols; ++c) {
            const u32 a = static_cast<u32>(r * cols + c);
            const u32 b = a + 1;
            const u32 d = static_cast<u32>((r + 1) * cols + c);
            const u32 e = d + 1;
            mesh.indices.insert(mesh.indices.end(), {a, d, b, b, d, e});
        }
    }
    mesh.sections.push_back({0, static_cast<u32>(mesh.indices.size()), "Terrain"});
    return mesh;
}

// Appends a skirt below the grid's four borders: each border vertex gets a
// copy `depth` lower and the edge quads are stitched down to it, facing out.
void AddSkirt(MeshData& mesh, usize cols, usize rows, f32 depth) {
    if (cols < 2 || rows < 2 || depth <= 0.0f) return;
    auto drop = [&](u32 top) {
        MeshVertex v = mesh.vertices[top];
        v.position.y -= depth;
        mesh.vertices.push_back(v);
        return static_cast<u32>(mesh.vertices.size() - 1);
    };
    // Border loop, counter-clockwise seen from above (+Y): along row 0 (+X),
    // up the last column (+Z), back along the last row, down column 0.
    std::vector<u32> loop;
    for (usize c = 0; c < cols; ++c) loop.push_back(static_cast<u32>(c));
    for (usize r = 1; r < rows; ++r) loop.push_back(static_cast<u32>(r * cols + cols - 1));
    for (usize c = cols - 1; c-- > 0;) loop.push_back(static_cast<u32>((rows - 1) * cols + c));
    for (usize r = rows - 1; r-- > 1;) loop.push_back(static_cast<u32>(r * cols));
    std::vector<u32> low(loop.size());
    for (usize i = 0; i < loop.size(); ++i) low[i] = drop(loop[i]);
    // Outward-facing only. A crack at a component border is always looked into
    // from the neighbour's side, which sees this skirt's outer face; an inward
    // face would only show from under the landscape (as a grey waffle).
    for (usize i = 0; i < loop.size(); ++i) {
        const usize j = (i + 1) % loop.size();
        const u32 a = loop[i], b = loop[j], la = low[i], lb = low[j];
        mesh.indices.insert(mesh.indices.end(), {a, b, la, la, b, lb});
    }
    mesh.sections.back().indexCount = static_cast<u32>(mesh.indices.size());
}

}  // namespace

MeshData BuildTerrainMesh(const TerrainData& terrain, u32 lod) {
    if (!terrain.Valid()) return {};
    return BuildRange(terrain, 0, terrain.VertsX() - 1, 0, terrain.VertsY() - 1, lod);
}

MeshData BuildComponentMesh(const TerrainData& terrain, u32 cx, u32 cy, u32 lod, f32 skirtDepth) {
    if (!terrain.Valid()) return {};
    const TerrainConfig& c = terrain.Config();
    const u32 section = c.sectionSizeQuads;
    const u32 x0 = std::min(cx * section, c.VertsX() - 1);
    const u32 y0 = std::min(cy * section, c.VertsY() - 1);
    const u32 x1 = std::min(x0 + section, c.VertsX() - 1);
    const u32 y1 = std::min(y0 + section, c.VertsY() - 1);
    MeshData mesh = BuildRange(terrain, x0, x1, y0, y1, lod);
    if (skirtDepth > 0.0f) {
        const u32 stride = std::max(1u, 1u << std::min(lod, 16u));
        AddSkirt(mesh, SampleAxis(x0, x1, stride).size(), SampleAxis(y0, y1, stride).size(), skirtDepth);
    }
    return mesh;
}

}  // namespace Luma::Terrain

#include "Luma/ProMesh/Operations.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace Luma::ProMesh {
namespace {

using Math::Mat4;
using Math::Vec2;
using Math::Vec3;

Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Mul(const Vec3& a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }

Vec3 TransformPoint(const Mat4& m, const Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

bool ValidFaces(const EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    for (u32 f : faces) {
        if (f >= mesh.faces.size()) {
            if (error) *error = "ProMesh: face index out of range";
            return false;
        }
    }
    return true;
}

bool ValidVertices(const EditableMesh& mesh, const std::vector<u32>& vertices, std::string* error) {
    for (u32 v : vertices) {
        if (v >= mesh.positions.size()) {
            if (error) *error = "ProMesh: vertex index out of range";
            return false;
        }
    }
    return true;
}

void AppendUnique(std::vector<u32>& out, u32 value) {
    if (std::find(out.begin(), out.end(), value) == out.end()) out.push_back(value);
}

// Removes faces and then compacts vertices that no face references.
void CompactVertices(EditableMesh& mesh) {
    std::vector<bool> used(mesh.positions.size(), false);
    for (const MeshFace& face : mesh.faces) {
        for (u32 v : face.vertices) used[v] = true;
    }
    std::vector<u32> remap(mesh.positions.size(), 0);
    std::vector<Vec3> packed;
    packed.reserve(mesh.positions.size());
    for (usize i = 0; i < mesh.positions.size(); ++i) {
        if (!used[i]) continue;
        remap[i] = static_cast<u32>(packed.size());
        packed.push_back(mesh.positions[i]);
    }
    if (packed.size() == mesh.positions.size()) return;
    for (MeshFace& face : mesh.faces) {
        for (u32& v : face.vertices) v = remap[v];
    }
    mesh.positions = std::move(packed);
}

Vec2 FaceCornerUV(const MeshFace& face, usize corner) {
    return corner < face.uvs.size() ? face.uvs[corner] : Vec2{0.0f, 0.0f};
}

// Region normal: area-weighted average of the selected faces' normals.
Vec3 RegionNormal(const EditableMesh& mesh, const std::vector<u32>& faces) {
    Vec3 sum{0.0f, 0.0f, 0.0f};
    for (u32 f : faces) {
        if (f < mesh.faces.size()) sum = Add(sum, Mul(mesh.FaceNormal(f), mesh.FaceArea(f)));
    }
    return Normalize(sum);
}

}  // namespace

void VerticesFromFaces(const EditableMesh& mesh, const std::vector<u32>& faces,
                       std::vector<u32>& outVertices) {
    outVertices.clear();
    for (u32 f : faces) {
        if (f >= mesh.faces.size()) continue;
        for (u32 v : mesh.faces[f].vertices) AppendUnique(outVertices, v);
    }
}

void EdgesFromFaces(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                    const std::vector<u32>& faces, std::vector<u32>& outEdges) {
    outEdges.clear();
    std::unordered_set<u32> faceSet(faces.begin(), faces.end());
    for (u32 i = 0; i < adjacency.edges.size(); ++i) {
        for (u32 f : adjacency.edges[i].faces) {
            if (faceSet.count(f)) {
                outEdges.push_back(i);
                break;
            }
        }
    }
    (void)mesh;
}

void FacesFromVertices(const EditableMesh& mesh, const std::vector<u32>& vertices,
                       std::vector<u32>& outFaces) {
    outFaces.clear();
    std::unordered_set<u32> vertexSet(vertices.begin(), vertices.end());
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        bool all = true;
        for (u32 v : mesh.faces[f].vertices) {
            if (!vertexSet.count(v)) {
                all = false;
                break;
            }
        }
        if (all) outFaces.push_back(f);
    }
}

void FacesFromEdges(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                    const std::vector<u32>& edges, std::vector<u32>& outFaces) {
    outFaces.clear();
    for (u32 e : edges) {
        if (e >= adjacency.edges.size()) continue;
        for (u32 f : adjacency.edges[e].faces) AppendUnique(outFaces, f);
    }
    (void)mesh;
}

void GrowVertices(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                  std::vector<u32>& vertices) {
    std::unordered_set<u32> selected(vertices.begin(), vertices.end());
    std::vector<u32> grown = vertices;
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        const EdgeKey& key = adjacency.edges[e].key;
        if (selected.count(key.a) || selected.count(key.b)) {
            AppendUnique(grown, key.a);
            AppendUnique(grown, key.b);
        }
    }
    vertices = std::move(grown);
    (void)mesh;
}

void ShrinkVertices(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                    std::vector<u32>& vertices) {
    std::unordered_set<u32> selected(vertices.begin(), vertices.end());
    std::vector<u32> kept;
    for (u32 v : vertices) {
        bool interior = true;
        for (u32 e = 0; e < adjacency.edges.size(); ++e) {
            const EdgeKey& key = adjacency.edges[e].key;
            if (key.a == v && !selected.count(key.b)) interior = false;
            if (key.b == v && !selected.count(key.a)) interior = false;
            if (!interior) break;
        }
        if (interior) kept.push_back(v);
    }
    vertices = std::move(kept);
    (void)mesh;
}

static bool ExtrudeImpl(EditableMesh& mesh, const std::vector<u32>& faces, f32 distance,
                        bool forceTopology, std::string* error) {
    if (faces.empty()) return true;
    if (!ValidFaces(mesh, faces, error)) return false;
    if (!forceTopology && std::fabs(distance) < 1.0e-6f) return true;
    const Vec3 normal = RegionNormal(mesh, faces);
    if (Dot(normal, normal) < 1.0e-8f) {
        if (error) *error = "ProMesh extrude: the selected faces have no usable normal";
        return false;
    }
    const Vec3 offset = Mul(normal, distance);

    // Duplicate every vertex touched by the region.
    std::unordered_map<u32, u32> duplicate;
    for (u32 f : faces) {
        for (u32 v : mesh.faces[f].vertices) {
            if (duplicate.count(v)) continue;
            const u32 index = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(Add(mesh.positions[v], offset));
            duplicate.emplace(v, index);
        }
    }

    // Boundary edges: edges used by exactly one selected face.
    auto edgeKey = [](u32 a, u32 b) {
        return (static_cast<u64>(std::min(a, b)) << 32) | std::max(a, b);
    };
    std::unordered_map<u64, int> edgeUse;
    for (u32 f : faces) {
        const MeshFace& face = mesh.faces[f];
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const u32 a = face.vertices[c];
            const u32 b = face.vertices[(c + 1) % face.vertices.size()];
            edgeUse[edgeKey(a, b)] += 1;
        }
    }

    // Capture the side walls before the selected faces are rewritten.
    struct Wall {
        u32 a = 0, b = 0, capA = 0, capB = 0;
        u32 material = 0;
        Vec2 uvA, uvB;
        bool hasUvs = false;
    };
    std::vector<Wall> walls;
    for (u32 f : faces) {
        const MeshFace& face = mesh.faces[f];
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const u32 a = face.vertices[c];
            const u32 b = face.vertices[(c + 1) % face.vertices.size()];
            if (edgeUse[edgeKey(a, b)] != 1) continue;
            Wall wall;
            wall.a = a;
            wall.b = b;
            wall.capA = duplicate[a];
            wall.capB = duplicate[b];
            wall.material = face.material;
            if (!face.uvs.empty()) {
                wall.hasUvs = true;
                wall.uvA = FaceCornerUV(face, c);
                wall.uvB = FaceCornerUV(face, (c + 1) % face.vertices.size());
            }
            walls.push_back(wall);
        }
    }

    // Replace the selected faces with their offset copies.
    for (u32 f : faces) {
        for (u32& v : mesh.faces[f].vertices) v = duplicate[v];
    }

    // Side walls: (a, b, b', a') faces outward from the cap.
    for (const Wall& wall : walls) {
        MeshFace side;
        side.vertices = {wall.a, wall.b, wall.capB, wall.capA};
        side.material = wall.material;
        side.smooth = false;
        if (wall.hasUvs) side.uvs = {wall.uvA, wall.uvB, wall.uvB, wall.uvA};
        mesh.faces.push_back(std::move(side));
    }

    mesh.Touch();
    return true;
}

bool ExtrudeFaces(EditableMesh& mesh, const std::vector<u32>& faces, f32 distance,
                  std::string* error) {
    return ExtrudeImpl(mesh, faces, distance, false, error);
}

bool ExtrudeFacesInPlace(EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    return ExtrudeImpl(mesh, faces, 0.0f, true, error);
}

bool InsetFaces(EditableMesh& mesh, const std::vector<u32>& faces, f32 amount,
                std::string* error) {
    if (faces.empty()) return true;
    if (!ValidFaces(mesh, faces, error)) return false;
    if (amount <= 1.0e-6f) {
        if (error) *error = "ProMesh inset: amount must be positive";
        return false;
    }
    for (u32 f : faces) {
        const MeshFace face = mesh.faces[f];
        const Vec3 center = mesh.FaceCenter(f);
        std::vector<u32> inner;
        inner.reserve(face.vertices.size());
        for (u32 v : face.vertices) {
            const Vec3 toCentre = Sub(center, mesh.positions[v]);
            const f32 length = std::sqrt(Dot(toCentre, toCentre));
            const f32 move = std::min(amount, length * 0.9f);
            const Vec3 dir = length > 1.0e-8f ? Mul(toCentre, 1.0f / length) : Vec3{0, 0, 0};
            const u32 index = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(Add(mesh.positions[v], Mul(dir, move)));
            inner.push_back(index);
        }
        // Inner cap.
        MeshFace cap;
        cap.vertices = inner;
        cap.material = face.material;
        cap.smooth = face.smooth;
        if (!face.uvs.empty()) {
            cap.uvs.reserve(inner.size());
            for (usize i = 0; i < inner.size(); ++i) cap.uvs.push_back(FaceCornerUV(face, i));
        }
        // Ring quads.
        for (usize i = 0; i < face.vertices.size(); ++i) {
            const usize j = (i + 1) % face.vertices.size();
            MeshFace ring;
            ring.vertices = {face.vertices[i], face.vertices[j], inner[j], inner[i]};
            ring.material = face.material;
            ring.smooth = face.smooth;
            if (!face.uvs.empty()) {
                ring.uvs = {FaceCornerUV(face, i), FaceCornerUV(face, j), FaceCornerUV(face, j),
                            FaceCornerUV(face, i)};
            }
            mesh.faces.push_back(std::move(ring));
        }
        mesh.faces.push_back(std::move(cap));
        mesh.faces[f] = MeshFace{};  // mark original for removal
        mesh.faces[f].material = 0;
    }
    mesh.faces.erase(std::remove_if(mesh.faces.begin(), mesh.faces.end(),
                                    [](const MeshFace& face) { return face.vertices.empty(); }),
                     mesh.faces.end());
    mesh.Touch();
    return true;
}

bool DuplicateFaces(EditableMesh& mesh, const std::vector<u32>& faces,
                    std::vector<u32>* outFaces, std::string* error) {
    if (!ValidFaces(mesh, faces, error)) return false;
    std::unordered_map<u32, u32> duplicate;
    std::vector<u32> created;
    for (u32 f : faces) {
        const MeshFace& face = mesh.faces[f];
        MeshFace copy;
        copy.material = face.material;
        copy.smooth = face.smooth;
        copy.uvs = face.uvs;
        for (u32 v : face.vertices) {
            auto it = duplicate.find(v);
            if (it == duplicate.end()) {
                const u32 index = static_cast<u32>(mesh.positions.size());
                mesh.positions.push_back(mesh.positions[v]);
                it = duplicate.emplace(v, index).first;
            }
            copy.vertices.push_back(it->second);
        }
        created.push_back(static_cast<u32>(mesh.faces.size()));
        mesh.faces.push_back(std::move(copy));
    }
    if (outFaces) *outFaces = created;
    mesh.Touch();
    return true;
}

bool DeleteFaces(EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    if (!ValidFaces(mesh, faces, error)) return false;
    std::unordered_set<u32> remove(faces.begin(), faces.end());
    std::vector<MeshFace> kept;
    kept.reserve(mesh.faces.size());
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        if (!remove.count(f)) kept.push_back(std::move(mesh.faces[f]));
    }
    mesh.faces = std::move(kept);
    CompactVertices(mesh);
    mesh.Touch();
    return true;
}

bool ExtrudeEdges(EditableMesh& mesh, const MeshAdjacency& adjacency,
                  const std::vector<u32>& edges, f32 distance, std::string* error) {
    if (edges.empty()) return true;
    if (std::fabs(distance) < 1.0e-6f) return true;
    std::unordered_map<u32, u32> duplicate;
    for (u32 e : edges) {
        if (e >= adjacency.edges.size()) {
            if (error) *error = "ProMesh extrude edges: edge index out of range";
            return false;
        }
        const EdgeKey& key = adjacency.edges[e].key;
        for (u32 v : {key.a, key.b}) {
            if (duplicate.count(v)) continue;
            const u32 index = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(mesh.positions[v]);
            duplicate.emplace(v, index);
        }
    }
    for (u32 e : edges) {
        const EdgeKey& key = adjacency.edges[e].key;
        Vec3 normal{0.0f, 1.0f, 0.0f};
        if (!adjacency.edges[e].faces.empty()) {
            normal = mesh.FaceNormal(adjacency.edges[e].faces[0]);
        }
        const u32 a = key.a, b = key.b;
        const u32 a2 = duplicate[a], b2 = duplicate[b];
        mesh.positions[a2] = Add(mesh.positions[a2], Mul(normal, distance));
        mesh.positions[b2] = Add(mesh.positions[b2], Mul(normal, distance));
        MeshFace quad;
        quad.vertices = {a, b, b2, a2};
        // Orient the quad to agree with the adjacent face.
        const Vec3 n = Normalize(Cross(Sub(mesh.positions[b], mesh.positions[a]),
                                       Sub(mesh.positions[b2], mesh.positions[b])));
        if (Dot(n, normal) < 0.0f) std::reverse(quad.vertices.begin(), quad.vertices.end());
        mesh.faces.push_back(std::move(quad));
    }
    mesh.Touch();
    return true;
}

bool WeldVertices(EditableMesh& mesh, const std::vector<u32>& vertices, std::string* error) {
    if (vertices.size() < 2) return true;
    if (!ValidVertices(mesh, vertices, error)) return false;
    Vec3 median{0.0f, 0.0f, 0.0f};
    for (u32 v : vertices) median = Add(median, mesh.positions[v]);
    median = Mul(median, 1.0f / static_cast<f32>(vertices.size()));
    const u32 target = vertices[0];
    mesh.positions[target] = median;
    std::unordered_set<u32> merged(vertices.begin() + 1, vertices.end());
    for (MeshFace& face : mesh.faces) {
        for (u32& v : face.vertices) {
            if (merged.count(v)) v = target;
        }
    }
    CompactVertices(mesh);
    mesh.Cleanup();
    mesh.Touch();
    return true;
}

bool MergeByDistance(EditableMesh& mesh, const std::vector<u32>& vertices, f32 distance,
                     std::string* error) {
    if (distance <= 0.0f) {
        if (error) *error = "ProMesh merge: distance must be positive";
        return false;
    }
    std::vector<u32> candidates = vertices;
    if (candidates.empty()) {
        candidates.resize(mesh.positions.size());
        for (u32 i = 0; i < candidates.size(); ++i) candidates[i] = i;
    } else if (!ValidVertices(mesh, candidates, error)) {
        return false;
    }
    const f32 cell = distance;
    auto cellKey = [&](const Vec3& p) {
        return std::make_tuple(static_cast<i64>(std::floor(p.x / cell)),
                               static_cast<i64>(std::floor(p.y / cell)),
                               static_cast<i64>(std::floor(p.z / cell)));
    };
    struct KeyHash {
        usize operator()(const std::tuple<i64, i64, i64>& k) const noexcept {
            return static_cast<usize>(std::hash<i64>{}(std::get<0>(k)) * 73856093ull ^
                                      std::hash<i64>{}(std::get<1>(k)) * 19349663ull ^
                                      std::hash<i64>{}(std::get<2>(k)) * 83492791ull);
        }
    };
    std::unordered_map<std::tuple<i64, i64, i64>, std::vector<u32>, KeyHash> grid;
    std::vector<u32> remap(mesh.positions.size());
    for (u32 i = 0; i < remap.size(); ++i) remap[i] = i;
    const f32 d2 = distance * distance;
    for (u32 v : candidates) {
        const Vec3& p = mesh.positions[v];
        const auto key = cellKey(p);
        bool merged = false;
        for (i64 dx = -1; dx <= 1 && !merged; ++dx) {
            for (i64 dy = -1; dy <= 1 && !merged; ++dy) {
                for (i64 dz = -1; dz <= 1 && !merged; ++dz) {
                    const auto neighbour = std::make_tuple(std::get<0>(key) + dx,
                                                           std::get<1>(key) + dy,
                                                           std::get<2>(key) + dz);
                    auto it = grid.find(neighbour);
                    if (it == grid.end()) continue;
                    for (u32 other : it->second) {
                        const Vec3 delta = Sub(p, mesh.positions[other]);
                        if (Dot(delta, delta) <= d2) {
                            remap[v] = remap[other];
                            merged = true;
                            break;
                        }
                    }
                }
            }
        }
        if (!merged) grid[key].push_back(v);
    }
    for (MeshFace& face : mesh.faces) {
        for (u32& v : face.vertices) v = remap[v];
    }
    CompactVertices(mesh);
    mesh.Cleanup();
    mesh.Touch();
    return true;
}

bool Subdivide(EditableMesh& mesh, std::string* error) {
    (void)error;
    if (mesh.faces.empty()) return true;
    std::unordered_map<u64, u32> midpoints;
    auto edgeKey = [](u32 a, u32 b) {
        return (static_cast<u64>(std::min(a, b)) << 32) | std::max(a, b);
    };
    auto midpoint = [&](u32 a, u32 b) {
        const u64 key = edgeKey(a, b);
        auto it = midpoints.find(key);
        if (it != midpoints.end()) return it->second;
        const Vec3 p = Mul(Add(mesh.positions[a], mesh.positions[b]), 0.5f);
        const u32 index = static_cast<u32>(mesh.positions.size());
        mesh.positions.push_back(p);
        midpoints.emplace(key, index);
        return index;
    };
    std::vector<MeshFace> result;
    result.reserve(mesh.faces.size() * 4);
    for (u32 fi = 0; fi < mesh.faces.size(); ++fi) {
        const MeshFace& face = mesh.faces[fi];
        const u32 n = static_cast<u32>(face.vertices.size());
        const u32 centerIndex = static_cast<u32>(mesh.positions.size());
        mesh.positions.push_back(mesh.FaceCenter(fi));
        Vec2 uvCentre{0.0f, 0.0f};
        if (!face.uvs.empty()) {
            for (const Vec2& uv : face.uvs) uvCentre = uvCentre + uv;
            uvCentre = uvCentre * (1.0f / static_cast<f32>(n));
        }
        for (u32 i = 0; i < n; ++i) {
            const u32 prev = (i + n - 1) % n;
            const u32 next = (i + 1) % n;
            const u32 midPrev = midpoint(face.vertices[prev], face.vertices[i]);
            const u32 midNext = midpoint(face.vertices[i], face.vertices[next]);
            MeshFace quad;
            quad.vertices = {face.vertices[i], midNext, centerIndex, midPrev};
            quad.material = face.material;
            quad.smooth = face.smooth;
            if (!face.uvs.empty()) {
                const Vec2 uv = face.uvs[i];
                const Vec2 uvNext = face.uvs[next];
                const Vec2 uvPrev = face.uvs[prev];
                quad.uvs = {uv, (uv + uvNext) * 0.5f, uvCentre, (uv + uvPrev) * 0.5f};
            }
            result.push_back(std::move(quad));
        }
    }
    mesh.faces = std::move(result);
    mesh.Touch();
    return true;
}

bool Subdivide(EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    if (faces.empty()) return Subdivide(mesh, error);  // nothing selected -> whole mesh
    if (!ValidFaces(mesh, faces, error)) return false;
    const std::unordered_set<u32> selected(faces.begin(), faces.end());
    std::unordered_map<u64, u32> midpoints;
    auto edgeKey = [](u32 a, u32 b) {
        return (static_cast<u64>(std::min(a, b)) << 32) | std::max(a, b);
    };
    auto midpoint = [&](u32 a, u32 b) {
        const u64 key = edgeKey(a, b);
        auto it = midpoints.find(key);
        if (it != midpoints.end()) return it->second;
        const Vec3 p = Mul(Add(mesh.positions[a], mesh.positions[b]), 0.5f);
        const u32 index = static_cast<u32>(mesh.positions.size());
        mesh.positions.push_back(p);
        midpoints.emplace(key, index);
        return index;
    };
    // Create midpoints on every edge of the selected faces first, so a bordering
    // non-selected face can find the midpoint that splits its shared edge.
    for (u32 f : faces) {
        const MeshFace& face = mesh.faces[f];
        const u32 n = static_cast<u32>(face.vertices.size());
        for (u32 i = 0; i < n; ++i) midpoint(face.vertices[i], face.vertices[(i + 1) % n]);
    }
    std::vector<MeshFace> result;
    result.reserve(mesh.faces.size() + faces.size() * 4);
    for (u32 fi = 0; fi < mesh.faces.size(); ++fi) {
        const MeshFace& face = mesh.faces[fi];
        const u32 n = static_cast<u32>(face.vertices.size());
        const bool hasUv = !face.uvs.empty();
        if (selected.count(fi)) {
            // Quad-per-corner around a new face centre (same as the whole-mesh path).
            const u32 centerIndex = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(mesh.FaceCenter(fi));
            Vec2 uvCentre{0.0f, 0.0f};
            if (hasUv) {
                for (const Vec2& uv : face.uvs) uvCentre = uvCentre + uv;
                uvCentre = uvCentre * (1.0f / static_cast<f32>(n));
            }
            for (u32 i = 0; i < n; ++i) {
                const u32 prev = (i + n - 1) % n;
                const u32 next = (i + 1) % n;
                const u32 midPrev = midpoint(face.vertices[prev], face.vertices[i]);
                const u32 midNext = midpoint(face.vertices[i], face.vertices[next]);
                MeshFace quad;
                quad.vertices = {face.vertices[i], midNext, centerIndex, midPrev};
                quad.material = face.material;
                quad.smooth = face.smooth;
                if (hasUv) {
                    const Vec2 uv = face.uvs[i];
                    quad.uvs = {uv, (uv + face.uvs[next]) * 0.5f, uvCentre, (uv + face.uvs[prev]) * 0.5f};
                }
                result.push_back(std::move(quad));
            }
        } else {
            // Keep the face, but insert any midpoint that a selected neighbour put
            // on one of its edges (otherwise that edge would T-junction / crack).
            MeshFace poly;
            poly.material = face.material;
            poly.smooth = face.smooth;
            for (u32 i = 0; i < n; ++i) {
                const u32 a = face.vertices[i];
                const u32 b = face.vertices[(i + 1) % n];
                poly.vertices.push_back(a);
                if (hasUv) poly.uvs.push_back(face.uvs[i]);
                const auto it = midpoints.find(edgeKey(a, b));
                if (it != midpoints.end()) {
                    poly.vertices.push_back(it->second);
                    if (hasUv) poly.uvs.push_back((face.uvs[i] + face.uvs[(i + 1) % n]) * 0.5f);
                }
            }
            result.push_back(std::move(poly));
        }
    }
    mesh.faces = std::move(result);
    mesh.Touch();
    return true;
}

bool Triangulate(EditableMesh& mesh, std::string* error) {
    (void)error;
    std::vector<MeshFace> result;
    for (const MeshFace& face : mesh.faces) {
        if (face.vertices.size() < 3) continue;
        for (usize i = 1; i + 1 < face.vertices.size(); ++i) {
            MeshFace tri;
            tri.vertices = {face.vertices[0], face.vertices[i], face.vertices[i + 1]};
            tri.material = face.material;
            tri.smooth = face.smooth;
            if (!face.uvs.empty()) tri.uvs = {face.uvs[0], face.uvs[i], face.uvs[i + 1]};
            result.push_back(std::move(tri));
        }
    }
    mesh.faces = std::move(result);
    mesh.Touch();
    return true;
}

bool FillHoles(EditableMesh& mesh, std::string* error) {
    (void)error;
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    // Directed boundary edges as they appear in their adjacent face.
    struct Directed {
        u32 from = 0;
        u32 to = 0;
    };
    std::vector<Directed> boundary;
    for (const EdgeRecord& edge : adjacency.edges) {
        if (edge.faces.size() != 1) continue;
        const MeshFace& face = mesh.faces[edge.faces[0]];
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const u32 a = face.vertices[c];
            const u32 b = face.vertices[(c + 1) % face.vertices.size()];
            if (EdgeKey::Make(a, b) == edge.key) {
                boundary.push_back({a, b});
                break;
            }
        }
    }
    if (boundary.empty()) return true;
    std::unordered_map<u32, std::vector<u32>> outgoing;
    for (usize i = 0; i < boundary.size(); ++i) outgoing[boundary[i].from].push_back(static_cast<u32>(i));
    std::vector<bool> used(boundary.size(), false);
    usize added = 0;
    for (usize start = 0; start < boundary.size(); ++start) {
        if (used[start]) continue;
        std::vector<u32> loop;
        usize current = start;
        bool closed = false;
        for (usize guard = 0; guard <= boundary.size(); ++guard) {
            used[current] = true;
            loop.push_back(boundary[current].from);
            const u32 nextVertex = boundary[current].to;
            if (nextVertex == boundary[start].from) {
                closed = true;
                break;
            }
            usize nextEdge = boundary.size();
            for (u32 candidate : outgoing[nextVertex]) {
                if (!used[candidate]) {
                    nextEdge = candidate;
                    break;
                }
            }
            if (nextEdge == boundary.size()) break;
            current = nextEdge;
        }
        if (!closed || loop.size() < 3) continue;
        // The hole polygon must wind opposite to the surrounding faces.
        std::reverse(loop.begin(), loop.end());
        MeshFace face;
        face.vertices = loop;
        face.material = 0;
        face.smooth = false;
        mesh.faces.push_back(std::move(face));
        ++added;
    }
    if (added > 0) mesh.Touch();
    return true;
}

bool FlipNormals(EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    if (faces.empty()) {
        for (u32 f = 0; f < mesh.faces.size(); ++f) mesh.FlipFace(f);
        return true;
    }
    if (!ValidFaces(mesh, faces, error)) return false;
    for (u32 f : faces) mesh.FlipFace(f);
    return true;
}

bool RecalculateNormals(EditableMesh& mesh, const std::vector<u32>& faces, std::string* error) {
    if (!faces.empty() && !ValidFaces(mesh, faces, error)) return false;
    if (faces.empty()) {
        f64 volume = 0.0;
        for (const MeshFace& face : mesh.faces) {
            for (usize i = 1; i + 1 < face.vertices.size(); ++i) {
                const Vec3& a = mesh.positions[face.vertices[0]];
                const Vec3& b = mesh.positions[face.vertices[i]];
                const Vec3& c = mesh.positions[face.vertices[i + 1]];
                volume += static_cast<f64>(Dot(a, Cross(b, c))) / 6.0;
            }
        }
        if (volume < 0.0) {
            for (u32 f = 0; f < mesh.faces.size(); ++f) mesh.FlipFace(f);
        }
        return true;
    }
    // Flip selected faces that disagree with their unselected neighbours.
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    std::unordered_set<u32> selected(faces.begin(), faces.end());
    for (u32 f : faces) {
        Vec3 neighbourNormal{0.0f, 0.0f, 0.0f};
        const MeshFace& face = mesh.faces[f];
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const EdgeKey key = EdgeKey::Make(face.vertices[c],
                                              face.vertices[(c + 1) % face.vertices.size()]);
            const u32 edgeIndex = adjacency.FindEdge(key);
            if (edgeIndex == kInvalid) continue;
            for (u32 other : adjacency.edges[edgeIndex].faces) {
                if (other == f || selected.count(other)) continue;
                neighbourNormal = Add(neighbourNormal, mesh.FaceNormal(other));
            }
        }
        if (Dot(neighbourNormal, neighbourNormal) > 1.0e-8f &&
            Dot(mesh.FaceNormal(f), neighbourNormal) < 0.0f) {
            mesh.FlipFace(f);
        }
    }
    return true;
}

bool CleanupMesh(EditableMesh& mesh, usize* removed, std::string* error) {
    (void)error;
    const usize count = mesh.Cleanup();
    if (removed) *removed = count;
    return true;
}

void BoxProjectUVs(EditableMesh& mesh, const std::vector<u32>& faces, const UVOptions& options) {
    std::vector<u32> targets = faces;
    if (targets.empty()) {
        targets.resize(mesh.faces.size());
        for (u32 i = 0; i < targets.size(); ++i) targets[i] = i;
    }
    const f32 radians = Math::Radians(options.rotationDegrees);
    const f32 c = std::cos(radians), s = std::sin(radians);
    for (u32 f : targets) {
        if (f >= mesh.faces.size()) continue;
        MeshFace& face = mesh.faces[f];
        const Vec3 normal = mesh.FaceNormal(f);
        const f32 ax = std::fabs(normal.x), ay = std::fabs(normal.y), az = std::fabs(normal.z);
        face.uvs.resize(face.vertices.size());
        for (usize i = 0; i < face.vertices.size(); ++i) {
            const Vec3& p = mesh.positions[face.vertices[i]];
            Vec2 uv;
            if (ay >= ax && ay >= az) {
                uv = {p.x, p.z};
            } else if (ax >= az) {
                uv = {p.z, p.y};
            } else {
                uv = {p.x, p.y};
            }
            uv = uv * options.scale;
            const Vec2 rotated{uv.x * c - uv.y * s, uv.x * s + uv.y * c};
            face.uvs[i] = rotated + options.offset;
        }
    }
    mesh.Touch();
}

void TransformUVs(EditableMesh& mesh, const std::vector<u32>& faces, const UVOptions& options) {
    std::vector<u32> targets = faces;
    if (targets.empty()) {
        targets.resize(mesh.faces.size());
        for (u32 i = 0; i < targets.size(); ++i) targets[i] = i;
    }
    const f32 radians = Math::Radians(options.rotationDegrees);
    const f32 c = std::cos(radians), s = std::sin(radians);
    for (u32 f : targets) {
        if (f >= mesh.faces.size()) continue;
        MeshFace& face = mesh.faces[f];
        for (Vec2& uv : face.uvs) {
            uv = uv * options.scale;
            uv = {uv.x * c - uv.y * s, uv.x * s + uv.y * c};
            uv = uv + options.offset;
        }
    }
    mesh.Touch();
}

void SetSmoothShading(EditableMesh& mesh, const std::vector<u32>& faces, bool smooth) {
    std::vector<u32> targets = faces;
    if (targets.empty()) {
        targets.resize(mesh.faces.size());
        for (u32 i = 0; i < targets.size(); ++i) targets[i] = i;
    }
    for (u32 f : targets) {
        if (f < mesh.faces.size()) mesh.faces[f].smooth = smooth;
    }
    mesh.Touch();
}

void AssignMaterial(EditableMesh& mesh, const std::vector<u32>& faces, u32 slot) {
    EnsureMaterialSlots(mesh, slot + 1);
    std::vector<u32> targets = faces;
    if (targets.empty()) {
        targets.resize(mesh.faces.size());
        for (u32 i = 0; i < targets.size(); ++i) targets[i] = i;
    }
    for (u32 f : targets) {
        if (f < mesh.faces.size()) mesh.faces[f].material = slot;
    }
    mesh.Touch();
}

void EnsureMaterialSlots(EditableMesh& mesh, u32 count) {
    while (mesh.materials.size() < count) mesh.materials.push_back("");
    if (mesh.materials.empty()) mesh.materials.push_back("");
}

void TransformVertices(EditableMesh& mesh, const std::vector<u32>& vertices,
                       const Vec3& pivot, const Vec3& translation, const Vec3& rotationEulerDegrees,
                       const Vec3& scale, int axis, bool snap, f32 snapStep, f32 snapAngle) {
    Vec3 t = translation;
    Vec3 r = rotationEulerDegrees;
    Vec3 sc = scale;
    if (axis == 1) {
        t.y = t.z = 0.0f;
        r.y = r.z = 0.0f;
        sc.y = sc.z = 1.0f;
    } else if (axis == 2) {
        t.x = t.z = 0.0f;
        r.x = r.z = 0.0f;
        sc.x = sc.z = 1.0f;
    } else if (axis == 3) {
        t.x = t.y = 0.0f;
        r.x = r.y = 0.0f;
        sc.x = sc.y = 1.0f;
    }
    if (snap) {
        if (snapStep > 0.0f) {
            t = {std::round(t.x / snapStep) * snapStep, std::round(t.y / snapStep) * snapStep,
                 std::round(t.z / snapStep) * snapStep};
        }
        if (snapAngle > 0.0f) {
            r = {std::round(r.x / snapAngle) * snapAngle, std::round(r.y / snapAngle) * snapAngle,
                 std::round(r.z / snapAngle) * snapAngle};
        }
    }
    Mat4 rotation = Mat4::Identity();
    if (axis == 1) {
        rotation = Math::RotateX(Math::Radians(r.x));
    } else if (axis == 2) {
        rotation = Math::RotateY(Math::Radians(r.y));
    } else if (axis == 3) {
        rotation = Math::RotateZ(Math::Radians(r.z));
    } else {
        rotation = Math::RotateY(Math::Radians(r.y)) * Math::RotateX(Math::Radians(r.x)) *
                   Math::RotateZ(Math::Radians(r.z));
    }
    const Mat4 scaleMatrix = Math::Scale(sc);

    std::vector<u32> targets = vertices;
    if (targets.empty()) {
        targets.resize(mesh.positions.size());
        for (u32 i = 0; i < targets.size(); ++i) targets[i] = i;
    }
    for (u32 v : targets) {
        if (v >= mesh.positions.size()) continue;
        Vec3 local = Sub(mesh.positions[v], pivot);
        local = TransformPoint(scaleMatrix, local);
        local = TransformPoint(rotation, local);
        mesh.positions[v] = Add(Add(local, pivot), t);
    }
    mesh.Touch();
}

Vec3 SelectionPivot(const EditableMesh& mesh, const std::vector<u32>& vertices) {
    if (!vertices.empty()) {
        Vec3 sum{0.0f, 0.0f, 0.0f};
        u32 count = 0;
        for (u32 v : vertices) {
            if (v >= mesh.positions.size()) continue;
            sum = Add(sum, mesh.positions[v]);
            ++count;
        }
        if (count > 0) return Mul(sum, 1.0f / static_cast<f32>(count));
    }
    const MeshBounds bounds = mesh.Bounds();
    if (!bounds.valid) return {0.0f, 0.0f, 0.0f};
    return Mul(Add(bounds.min, bounds.max), 0.5f);
}

}  // namespace Luma::ProMesh

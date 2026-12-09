#include "Luma/ProMesh/Operations.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <memory>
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

void GrowFaces(const EditableMesh& mesh, const MeshAdjacency& adjacency, std::vector<u32>& faces) {
    std::unordered_set<u32> selected(faces.begin(), faces.end());
    std::vector<u32> grown = faces;
    for (const EdgeRecord& rec : adjacency.edges) {
        bool any = false;
        for (u32 f : rec.faces)
            if (selected.count(f)) {
                any = true;
                break;
            }
        if (!any) continue;
        for (u32 f : rec.faces) AppendUnique(grown, f);
    }
    faces = std::move(grown);
    (void)mesh;
}

void ShrinkFaces(const EditableMesh& mesh, const MeshAdjacency& adjacency, std::vector<u32>& faces) {
    std::unordered_set<u32> selected(faces.begin(), faces.end());
    // A selected face is on the rim if it shares an edge with an unselected face
    // or has an open boundary edge; the rim is removed.
    std::unordered_set<u32> rim;
    for (const EdgeRecord& rec : adjacency.edges) {
        bool hasSel = false, exposed = rec.faces.size() < 2;
        for (u32 f : rec.faces) {
            if (selected.count(f)) hasSel = true;
            else exposed = true;
        }
        if (!hasSel || !exposed) continue;
        for (u32 f : rec.faces)
            if (selected.count(f)) rim.insert(f);
    }
    std::vector<u32> kept;
    for (u32 f : faces)
        if (!rim.count(f)) kept.push_back(f);
    faces = std::move(kept);
    (void)mesh;
}

void GrowEdges(const EditableMesh& mesh, const MeshAdjacency& adjacency, std::vector<u32>& edges) {
    std::unordered_set<u32> selVerts;
    for (u32 e : edges) {
        if (e >= adjacency.edges.size()) continue;
        selVerts.insert(adjacency.edges[e].key.a);
        selVerts.insert(adjacency.edges[e].key.b);
    }
    std::vector<u32> grown = edges;
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        const EdgeKey& k = adjacency.edges[e].key;
        if (selVerts.count(k.a) || selVerts.count(k.b)) AppendUnique(grown, e);
    }
    edges = std::move(grown);
    (void)mesh;
}

void ShrinkEdges(const EditableMesh& mesh, const MeshAdjacency& adjacency, std::vector<u32>& edges) {
    std::unordered_set<u32> selEdges(edges.begin(), edges.end());
    std::unordered_set<u32> vertexHasUnsel;
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        if (selEdges.count(e)) continue;
        vertexHasUnsel.insert(adjacency.edges[e].key.a);
        vertexHasUnsel.insert(adjacency.edges[e].key.b);
    }
    std::vector<u32> kept;
    for (u32 e : edges) {
        if (e >= adjacency.edges.size()) continue;
        const EdgeKey& k = adjacency.edges[e].key;
        if (!vertexHasUnsel.count(k.a) && !vertexHasUnsel.count(k.b)) kept.push_back(e);
    }
    edges = std::move(kept);
    (void)mesh;
}

void SelectLinkedFaces(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                       std::vector<u32>& faces) {
    const u32 fc = mesh.FaceCount();
    std::vector<std::vector<u32>> nbr(fc);
    for (const EdgeRecord& rec : adjacency.edges)
        if (rec.faces.size() == 2) {
            nbr[rec.faces[0]].push_back(rec.faces[1]);
            nbr[rec.faces[1]].push_back(rec.faces[0]);
        }
    std::unordered_set<u32> visited;
    std::vector<u32> stack;
    for (u32 f : faces)
        if (f < fc && visited.insert(f).second) stack.push_back(f);
    while (!stack.empty()) {
        const u32 f = stack.back();
        stack.pop_back();
        for (u32 g : nbr[f])
            if (visited.insert(g).second) stack.push_back(g);
    }
    faces.assign(visited.begin(), visited.end());
}

void SelectInnerFaces(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                      std::vector<u32>& faces) {
    const u32 fc = mesh.FaceCount();
    std::unordered_set<u32> selected(faces.begin(), faces.end());
    std::vector<std::vector<u32>> nbr(fc);
    std::vector<bool> touchesBoundary(fc, false);
    for (const EdgeRecord& rec : adjacency.edges) {
        if (rec.faces.size() == 1) touchesBoundary[rec.faces[0]] = true;
        if (rec.faces.size() == 2) {
            nbr[rec.faces[0]].push_back(rec.faces[1]);
            nbr[rec.faces[1]].push_back(rec.faces[0]);
        }
    }
    // Connected components of the unselected faces (the selection walls them off).
    std::vector<int> comp(fc, -1);
    std::vector<std::vector<u32>> comps;
    std::vector<bool> compBoundary;
    for (u32 f = 0; f < fc; ++f) {
        if (selected.count(f) || comp[f] != -1) continue;
        const int id = static_cast<int>(comps.size());
        comps.emplace_back();
        compBoundary.push_back(false);
        std::vector<u32> stack{f};
        comp[f] = id;
        while (!stack.empty()) {
            const u32 c = stack.back();
            stack.pop_back();
            comps[id].push_back(c);
            if (touchesBoundary[c]) compBoundary[id] = true;
            for (u32 g : nbr[c])
                if (!selected.count(g) && comp[g] == -1) {
                    comp[g] = id;
                    stack.push_back(g);
                }
        }
    }
    std::vector<u32> add;
    for (usize i = 0; i < comps.size(); ++i)
        if (!compBoundary[i]) add.insert(add.end(), comps[i].begin(), comps[i].end());
    if (add.empty() && !comps.empty()) {
        usize best = 0;
        for (usize i = 1; i < comps.size(); ++i)
            if (comps[i].size() < comps[best].size()) best = i;
        add = comps[best];
    }
    for (u32 f : add) selected.insert(f);
    faces.assign(selected.begin(), selected.end());
}

void SelectFaceLoop(const EditableMesh& mesh, const MeshAdjacency& adjacency,
                    const std::vector<u32>& seedFaces, int axis, std::vector<u32>& out) {
    const Vec3 axisVec =
        axis == 0 ? Vec3{1, 0, 0} : axis == 1 ? Vec3{0, 1, 0} : Vec3{0, 0, 1};
    std::unordered_set<u32> result(seedFaces.begin(), seedFaces.end());
    auto across = [&](u32 edge, u32 face) -> u32 {
        const auto& fs = adjacency.edges[edge].faces;
        if (fs.size() != 2) return kInvalid;
        return fs[0] == face ? fs[1] : fs[0];
    };
    auto cornerMid = [&](const MeshFace& f, int c) {
        return Mul(Add(mesh.positions[f.vertices[c]], mesh.positions[f.vertices[(c + 1) % 4]]), 0.5f);
    };
    auto align = [&](const Vec3& d) {
        const f32 l = std::sqrt(Dot(d, d));
        return l < 1.0e-8f ? 0.0f : std::fabs(Dot(Mul(d, 1.0f / l), axisVec));
    };
    for (u32 seed : seedFaces) {
        if (seed >= mesh.FaceCount()) continue;
        const MeshFace& sf = mesh.faces[seed];
        if (sf.vertices.size() != 4) continue;  // only quads form a loop
        const f32 a02 = align(Sub(cornerMid(sf, 2), cornerMid(sf, 0)));
        const f32 a13 = align(Sub(cornerMid(sf, 3), cornerMid(sf, 1)));
        int startCorners[2];
        if (a02 >= a13) {
            startCorners[0] = 0;
            startCorners[1] = 2;
        } else {
            startCorners[0] = 1;
            startCorners[1] = 3;
        }
        for (int d = 0; d < 2; ++d) {
            u32 curFace = seed;
            int corner = startCorners[d];
            std::unordered_set<u32> seen{seed};
            while (true) {
                const MeshFace& cf = mesh.faces[curFace];
                if (cf.vertices.size() != 4) break;
                const u32 a = cf.vertices[corner], b = cf.vertices[(corner + 1) % 4];
                const u32 e = adjacency.FindEdge(EdgeKey::Make(a, b));
                if (e == kInvalid) break;
                const u32 nf = across(e, curFace);
                if (nf == kInvalid || seen.count(nf)) break;
                const MeshFace& nff = mesh.faces[nf];
                if (nff.vertices.size() != 4) break;
                int entry = -1;
                for (int c = 0; c < 4; ++c) {
                    const u32 x = nff.vertices[c], y = nff.vertices[(c + 1) % 4];
                    if ((x == a && y == b) || (x == b && y == a)) {
                        entry = c;
                        break;
                    }
                }
                if (entry < 0) break;
                result.insert(nf);
                seen.insert(nf);
                curFace = nf;
                corner = (entry + 2) % 4;  // continue across the opposite edge
            }
        }
    }
    out.assign(result.begin(), result.end());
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

bool InsertEdgeLoop(EditableMesh& mesh, const MeshAdjacency& adjacency,
                    const std::vector<u32>& seedEdges, u32 cuts, f32 position,
                    std::string* error) {
    if (seedEdges.empty()) {
        if (error) *error = "ProMesh loop cut: no edge selected";
        return false;
    }
    const u32 n = std::max(1u, std::min(cuts, 64u));
    auto isQuad = [&](u32 f) { return f < mesh.faces.size() && mesh.faces[f].vertices.size() == 4; };
    auto keyId = [](const EdgeKey& k) { return (static_cast<u64>(k.a) << 32) | k.b; };
    // Corner index i in face f where {face[i],face[i+1]} == k, else kInvalid.
    auto cornerOf = [&](u32 f, const EdgeKey& k) -> u32 {
        const auto& v = mesh.faces[f].vertices;
        const u32 m = static_cast<u32>(v.size());
        for (u32 i = 0; i < m; ++i)
            if (EdgeKey::Make(v[i], v[(i + 1) % m]) == k) return i;
        return kInvalid;
    };
    auto lerp2 = [](const Vec2& a, const Vec2& b, f32 t) {
        return Vec2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    };

    // Walk the ring(s): cut edge keys + the quad faces crossed.
    std::unordered_set<u64> cutKeys;
    std::unordered_set<u32> splitFaces;
    std::vector<EdgeKey> frontier;
    for (u32 e : seedEdges) {
        if (e >= adjacency.edges.size()) {
            if (error) *error = "ProMesh loop cut: edge index out of range";
            return false;
        }
        const EdgeKey& k = adjacency.edges[e].key;
        if (cutKeys.insert(keyId(k)).second) frontier.push_back(k);
    }
    while (!frontier.empty()) {
        const EdgeKey k = frontier.back();
        frontier.pop_back();
        const u32 ei = adjacency.FindEdge(k);
        if (ei == kInvalid) continue;
        for (u32 f : adjacency.edges[ei].faces) {
            if (!isQuad(f)) continue;
            splitFaces.insert(f);
            const u32 i = cornerOf(f, k);
            if (i == kInvalid) continue;
            const auto& v = mesh.faces[f].vertices;  // quad
            const EdgeKey opp = EdgeKey::Make(v[(i + 2) % 4], v[(i + 3) % 4]);
            if (cutKeys.insert(keyId(opp)).second) frontier.push_back(opp);
        }
    }
    if (splitFaces.empty()) {
        if (error) *error = "ProMesh loop cut: the selected edge has no quad to cut";
        return false;
    }

    // Cut parameters (canonical a->b). Symmetric for n>1, sliddable for n==1.
    std::vector<f32> params(n);
    if (n == 1)
        params[0] = std::min(0.98f, std::max(0.02f, position));
    else
        for (u32 c = 0; c < n; ++c) params[c] = static_cast<f32>(c + 1) / static_cast<f32>(n + 1);

    // New vertices per cut edge, stored in canonical a->b param order.
    std::unordered_map<u64, std::vector<u32>> edgeVerts;
    edgeVerts.reserve(cutKeys.size());
    for (u64 id : cutKeys) {
        const EdgeKey k{static_cast<u32>(id >> 32), static_cast<u32>(id & 0xFFFFFFFFu)};
        std::vector<u32> verts(n);
        for (u32 c = 0; c < n; ++c) {
            verts[c] = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(
                Add(mesh.positions[k.a], Mul(Sub(mesh.positions[k.b], mesh.positions[k.a]), params[c])));
        }
        edgeVerts.emplace(id, std::move(verts));
    }

    // Split each ring quad into n+1 sub-quads between its entry and exit edges.
    std::vector<MeshFace> newFaces;
    newFaces.reserve(mesh.faces.size() + splitFaces.size() * n);
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        if (!splitFaces.count(f)) {
            newFaces.push_back(mesh.faces[f]);
            continue;
        }
        const MeshFace& face = mesh.faces[f];
        const auto& v = face.vertices;  // quad
        u32 entry = kInvalid;
        for (u32 i = 0; i < 4; ++i)
            if (cutKeys.count(keyId(EdgeKey::Make(v[i], v[(i + 1) % 4])))) { entry = i; break; }
        if (entry == kInvalid) {
            newFaces.push_back(face);
            continue;
        }
        const u32 a = v[entry], b = v[(entry + 1) % 4], c = v[(entry + 2) % 4], d = v[(entry + 3) % 4];
        const Vec2 ua = FaceCornerUV(face, entry), ub = FaceCornerUV(face, (entry + 1) % 4);
        const Vec2 uc = FaceCornerUV(face, (entry + 2) % 4), ud = FaceCornerUV(face, (entry + 3) % 4);
        const EdgeKey ke = EdgeKey::Make(a, b);
        const std::vector<u32>& ev = edgeVerts[keyId(ke)];
        const bool efwd = (ke.a == a);
        const EdgeKey kx = EdgeKey::Make(c, d);
        const std::vector<u32>& xv = edgeVerts[keyId(kx)];
        const bool xfwd = (kx.a == d);  // rail measured d -> c
        std::vector<u32> railE(n + 2), railX(n + 2);
        std::vector<Vec2> uvE(n + 2), uvX(n + 2);
        railE.front() = a; railX.front() = d; uvE.front() = ua; uvX.front() = ud;
        railE.back() = b; railX.back() = c; uvE.back() = ub; uvX.back() = uc;
        for (u32 c2 = 0; c2 < n; ++c2) {
            railE[c2 + 1] = ev[efwd ? c2 : (n - 1 - c2)];
            railX[c2 + 1] = xv[xfwd ? c2 : (n - 1 - c2)];
            uvE[c2 + 1] = lerp2(ua, ub, params[c2]);
            uvX[c2 + 1] = lerp2(ud, uc, params[c2]);
        }
        for (u32 s = 0; s <= n; ++s) {
            MeshFace q;
            q.material = face.material;
            q.smooth = face.smooth;
            q.vertices = {railE[s], railE[s + 1], railX[s + 1], railX[s]};
            if (!face.uvs.empty()) q.uvs = {uvE[s], uvE[s + 1], uvX[s + 1], uvX[s]};
            newFaces.push_back(std::move(q));
        }
    }
    mesh.faces = std::move(newFaces);
    mesh.Touch();
    return true;
}

bool BevelEdges(EditableMesh& mesh, const MeshAdjacency& adjacency,
                const std::vector<u32>& edges, f32 amount, u32 segments, std::string* error) {
    if (edges.empty()) return true;
    if (amount <= 1.0e-6f) {
        if (error) *error = "ProMesh bevel: amount must be positive";
        return false;
    }
    const u32 segs = std::max(1u, std::min(segments, 64u));

    auto len = [](const Vec3& v) { return std::sqrt(Dot(v, v)); };
    auto rotate = [](const Vec3& v, const Vec3& axis, f32 angle) {  // Rodrigues
        const f32 c = std::cos(angle), s = std::sin(angle);
        return Add(Add(Mul(v, c), Mul(Cross(axis, v), s)), Mul(axis, Dot(axis, v) * (1.0f - c)));
    };

    // Set of beveled edge keys, and the affected vertices (an endpoint of a
    // beveled edge).
    std::unordered_set<u64> beveled;
    std::unordered_set<u32> affected;
    for (u32 e : edges) {
        if (e >= adjacency.edges.size()) {
            if (error) *error = "ProMesh bevel: edge index out of range";
            return false;
        }
        const EdgeKey& k = adjacency.edges[e].key;
        beveled.insert((static_cast<u64>(k.a) << 32) | k.b);
        affected.insert(k.a);
        affected.insert(k.b);
    }
    auto isBeveled = [&](u32 a, u32 b) {
        return beveled.count((static_cast<u64>(std::min(a, b)) << 32) | std::max(a, b)) != 0;
    };

    const usize faceCount = mesh.faces.size();

    // Cache original face normals (used for offsets and for orienting the new
    // bridge/cap faces); offsets are computed entirely from the original
    // geometry before any vertex is appended or any face rewritten.
    std::vector<Vec3> faceNormal(faceCount);
    for (u32 f = 0; f < faceCount; ++f) faceNormal[f] = mesh.FaceNormal(f);

    // Per (face, corner) new vertex: affected corners are split into one new
    // vertex per incident face (position = original slid inward away from the
    // face's beveled boundary edges); unaffected corners keep their index.
    std::vector<std::vector<u32>> cornerVert(faceCount);
    std::unordered_map<u64, u32> vfToNew;  // (vertex<<32 | face) -> new index
    for (u32 f = 0; f < faceCount; ++f) {
        const MeshFace& face = mesh.faces[f];
        const usize n = face.vertices.size();
        std::vector<Vec3> offset(n, Vec3{0.0f, 0.0f, 0.0f});
        // Each beveled boundary edge pushes both of its corners inward (into the
        // face, perpendicular to the edge).
        for (usize i = 0; i < n; ++i) {
            const usize j = (i + 1) % n;
            const u32 vi = face.vertices[i];
            const u32 vj = face.vertices[j];
            if (!isBeveled(vi, vj)) continue;
            const Vec3 dir = Sub(mesh.positions[vj], mesh.positions[vi]);
            const f32 dl = len(dir);
            if (dl < 1.0e-8f) continue;
            Vec3 inward = Normalize(Cross(faceNormal[f], Mul(dir, 1.0f / dl)));
            offset[i] = Add(offset[i], Mul(inward, amount));
            offset[j] = Add(offset[j], Mul(inward, amount));
        }
        cornerVert[f].resize(n);
        for (usize i = 0; i < n; ++i) {
            const u32 v = face.vertices[i];
            if (!affected.count(v)) {
                cornerVert[f][i] = v;
                continue;
            }
            // Clamp the slide so it cannot cross the face's incident edges.
            const usize p = (i + n - 1) % n;
            const usize q = (i + 1) % n;
            const f32 lp = len(Sub(mesh.positions[face.vertices[p]], mesh.positions[v]));
            const f32 lq = len(Sub(mesh.positions[face.vertices[q]], mesh.positions[v]));
            const f32 maxOff = 0.45f * std::min(lp, lq);
            Vec3 off = offset[i];
            const f32 ol = len(off);
            if (ol > maxOff && ol > 1.0e-8f) off = Mul(off, maxOff / ol);
            const u32 index = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(Add(mesh.positions[v], off));
            cornerVert[f][i] = index;
            vfToNew[(static_cast<u64>(v) << 32) | f] = index;
        }
    }

    auto lookup = [&](u32 v, u32 f) -> u32 {
        auto it = vfToNew.find((static_cast<u64>(v) << 32) | f);
        return it != vfToNew.end() ? it->second : v;  // unaffected -> original
    };

    // Rewrite the original faces to their shrunk corners (UVs/material/smooth and
    // corner count are preserved).
    for (u32 f = 0; f < faceCount; ++f) mesh.faces[f].vertices = cornerVert[f];

    auto orient = [&](std::vector<u32>& poly, const Vec3& desired) {
        if (poly.size() < 3) return;
        const Vec3 n = Normalize(Cross(Sub(mesh.positions[poly[1]], mesh.positions[poly[0]]),
                                       Sub(mesh.positions[poly[2]], mesh.positions[poly[0]])));
        if (Dot(n, desired) < 0.0f) std::reverse(poly.begin(), poly.end());
    };
    // Drops consecutive (and wrap-around) duplicate corners so a bridge that
    // collapses to a triangle stays a clean triangle.
    auto dedupRing = [](std::vector<u32>& poly) {
        std::vector<u32> out;
        for (u32 v : poly)
            if (out.empty() || out.back() != v) out.push_back(v);
        while (out.size() > 1 && out.front() == out.back()) out.pop_back();
        poly = std::move(out);
    };

    // Per (beveled edge, endpoint): the arc of vertex indices across the bevel
    // profile, ordered from the faces[0] corner to the faces[1] corner. segs==1
    // is just the two shrunk corners (flat chamfer); segs>=2 inserts intermediate
    // vertices on a circular arc tangent to both faces (the rounded profile).
    auto ringKey = [](u32 e, u32 x) { return (static_cast<u64>(e) << 32) | x; };
    std::unordered_map<u64, std::vector<u32>> arcRing;
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        const EdgeRecord& rec = adjacency.edges[e];
        if (rec.faces.size() != 2) continue;
        const u32 v = rec.key.a, u = rec.key.b;
        if (!isBeveled(v, u)) continue;
        const u32 f1 = rec.faces[0], f2 = rec.faces[1];
        if (f1 == f2) continue;
        Vec3 axisE = Sub(mesh.positions[u], mesh.positions[v]);
        const f32 el = len(axisE);
        const bool round = segs >= 2 && el >= 1.0e-8f;
        const Vec3 n1 = Mul(faceNormal[f1], -1.0f);  // inward (into the solid)
        const Vec3 n2 = Mul(faceNormal[f2], -1.0f);
        for (u32 x : {v, u}) {
            const u32 c1 = lookup(x, f1), c2 = lookup(x, f2);
            std::vector<u32> ring;
            ring.push_back(c1);
            if (round) {
                const Vec3 P1 = mesh.positions[c1], P2 = mesh.positions[c2];
                const Vec3 dn = Sub(n2, n1);
                const f32 dn2 = Dot(dn, dn);
                if (dn2 > 1.0e-10f) {
                    // Circle tangent to both faces: centre r along each inward
                    // normal from the tangent (shrunk-corner) points.
                    const f32 r = Dot(Sub(P1, P2), dn) / dn2;
                    const Vec3 C =
                        Mul(Add(Add(P1, Mul(n1, r)), Add(P2, Mul(n2, r))), 0.5f);
                    const Vec3 rP1 = Sub(P1, C), rP2 = Sub(P2, C);
                    const f32 l1 = len(rP1), l2 = len(rP2);
                    Vec3 axis = Cross(rP1, rP2);
                    const f32 al = len(axis);
                    if (l1 > 1.0e-6f && l2 > 1.0e-6f && al > 1.0e-8f) {
                        const Vec3 u1 = Mul(rP1, 1.0f / l1);
                        const f32 cosA = std::clamp(Dot(u1, Mul(rP2, 1.0f / l2)), -1.0f, 1.0f);
                        const f32 phi = std::acos(cosA);
                        axis = Mul(axis, 1.0f / al);
                        for (u32 k = 1; k < segs; ++k) {
                            const f32 t = static_cast<f32>(k) / static_cast<f32>(segs);
                            const Vec3 dir = rotate(u1, axis, phi * t);
                            const f32 rad = l1 + (l2 - l1) * t;
                            const u32 idx = static_cast<u32>(mesh.positions.size());
                            mesh.positions.push_back(Add(C, Mul(dir, rad)));
                            ring.push_back(idx);
                        }
                    }
                }
            }
            ring.push_back(c2);
            arcRing[ringKey(e, x)] = std::move(ring);
        }
    }

    // Bridge every interior edge that touches an affected vertex. Beveled edges
    // become the bevel strip (one quad per profile segment); non-beveled edges
    // next to an affected vertex get a thin triangle that closes the crack left
    // by the shrink.
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        const EdgeRecord& rec = adjacency.edges[e];
        if (rec.faces.size() != 2) continue;
        const u32 v = rec.key.a, u = rec.key.b;
        if (!affected.count(v) && !affected.count(u)) continue;
        const u32 f1 = rec.faces[0], f2 = rec.faces[1];
        if (f1 == f2) continue;
        const Vec3 desired = Normalize(Add(faceNormal[f1], faceNormal[f2]));
        if (isBeveled(v, u)) {
            const std::vector<u32>& rv = arcRing[ringKey(e, v)];
            const std::vector<u32>& ru = arcRing[ringKey(e, u)];
            const usize m = std::min(rv.size(), ru.size());
            // One winding decision for the whole strip keeps it manifold.
            int flip = -1;
            for (usize k = 0; k + 1 < m && flip < 0; ++k) {
                std::vector<u32> q{rv[k], ru[k], ru[k + 1], rv[k + 1]};
                dedupRing(q);
                if (q.size() < 3) continue;
                const Vec3 nn = Normalize(Cross(Sub(mesh.positions[q[1]], mesh.positions[q[0]]),
                                                Sub(mesh.positions[q[2]], mesh.positions[q[0]])));
                flip = Dot(nn, desired) < 0.0f ? 1 : 0;
            }
            for (usize k = 0; k + 1 < m; ++k) {
                std::vector<u32> quad{rv[k], ru[k], ru[k + 1], rv[k + 1]};
                dedupRing(quad);
                if (quad.size() < 3) continue;
                if (flip == 1) std::reverse(quad.begin(), quad.end());
                MeshFace strip;
                strip.vertices = std::move(quad);
                strip.material = mesh.faces[f1].material;
                mesh.faces.push_back(std::move(strip));
            }
        } else {
            std::vector<u32> quad{lookup(v, f1), lookup(u, f1), lookup(u, f2), lookup(v, f2)};
            dedupRing(quad);
            if (quad.size() < 3) continue;
            MeshFace strip;
            strip.vertices = std::move(quad);
            strip.material = mesh.faces[f1].material;
            orient(strip.vertices, desired);
            mesh.faces.push_back(std::move(strip));
        }
    }

    // Vertex -> incident edges (for ordering the faces around an affected vertex).
    std::unordered_map<u32, std::vector<u32>> vertexEdges;
    for (u32 e = 0; e < adjacency.edges.size(); ++e) {
        vertexEdges[adjacency.edges[e].key.a].push_back(e);
        vertexEdges[adjacency.edges[e].key.b].push_back(e);
    }

    // Cap each affected vertex with a polygon that runs through its per-face
    // corners in rotational order, following the bevel arc along every beveled
    // edge so the cap shares those edges with the strips (watertight).
    for (u32 v : affected) {
        const std::vector<u32>& incFaces = adjacency.vertexFaces[v];
        if (incFaces.size() < 3) continue;  // boundary / sliver: leave open
        // Face adjacency around v, labelled by the connecting edge.
        std::unordered_map<u32, std::vector<std::pair<u32, u32>>> fanNbr;  // face -> (other, edge)
        bool manifold = true;
        auto itv = vertexEdges.find(v);
        if (itv != vertexEdges.end()) {
            for (u32 e : itv->second) {
                const EdgeRecord& rec = adjacency.edges[e];
                if (rec.faces.size() != 2) {
                    manifold = false;
                    continue;
                }
                fanNbr[rec.faces[0]].push_back({rec.faces[1], e});
                fanNbr[rec.faces[1]].push_back({rec.faces[0], e});
            }
        }
        std::vector<u32> faceOrder, edgeOrder;
        if (manifold) {
            u32 start = incFaces[0], prev = kInvalid, cur = start;
            std::unordered_set<u32> seen;
            while (cur != kInvalid && !seen.count(cur)) {
                seen.insert(cur);
                faceOrder.push_back(cur);
                u32 next = kInvalid, via = kInvalid;
                for (const auto& [nf, ne] : fanNbr[cur]) {
                    if (nf != prev) {
                        next = nf;
                        via = ne;
                        break;
                    }
                }
                edgeOrder.push_back(via);
                prev = cur;
                cur = next;
            }
        }
        const bool fan = faceOrder.size() == incFaces.size();
        if (!fan) {  // fallback: straight polygon through the face corners
            faceOrder = incFaces;
            edgeOrder.clear();
        }
        std::vector<u32> ring;
        for (usize i = 0; i < faceOrder.size(); ++i) {
            const u32 f = faceOrder[i];
            ring.push_back(lookup(v, f));
            if (i >= edgeOrder.size() || edgeOrder[i] == kInvalid) continue;
            const u32 e = edgeOrder[i];
            const EdgeRecord& rec = adjacency.edges[e];
            if (!isBeveled(rec.key.a, rec.key.b)) continue;
            auto it = arcRing.find(ringKey(e, v));
            if (it == arcRing.end()) continue;
            const std::vector<u32>& rv = it->second;  // faces[0] -> faces[1]
            if (rv.size() <= 2) continue;              // flat chamfer: no intermediates
            if (rec.faces[0] == f)
                for (usize k = 1; k + 1 < rv.size(); ++k) ring.push_back(rv[k]);
            else
                for (usize k = 1; k + 1 < rv.size(); ++k) ring.push_back(rv[rv.size() - 1 - k]);
        }
        dedupRing(ring);
        if (ring.size() < 3) continue;
        Vec3 desired{0.0f, 0.0f, 0.0f};
        for (u32 f : incFaces) desired = Add(desired, faceNormal[f]);
        MeshFace cap;
        cap.vertices = std::move(ring);
        cap.material = mesh.faces[incFaces[0]].material;
        orient(cap.vertices, Normalize(desired));
        mesh.faces.push_back(std::move(cap));
    }

    CompactVertices(mesh);
    mesh.Cleanup();
    mesh.Touch();
    return true;
}

bool MirrorMesh(EditableMesh& mesh, int axis, f32 coord, bool weld, f32 weldEps,
                std::string* error) {
    if (axis < 0 || axis > 2) {
        if (error) *error = "ProMesh mirror: axis must be 0, 1 or 2";
        return false;
    }
    if (mesh.faces.empty()) {
        if (error) *error = "ProMesh mirror: mesh is empty";
        return false;
    }
    const u32 baseV = mesh.VertexCount();
    const u32 baseF = mesh.FaceCount();
    auto comp = [&](const Vec3& p) { return axis == 0 ? p.x : (axis == 1 ? p.y : p.z); };
    auto reflect = [&](Vec3 p) {
        const f32 d = comp(p) - coord;
        if (axis == 0) p.x = coord - d;
        else if (axis == 1) p.y = coord - d;
        else p.z = coord - d;
        return p;
    };
    std::vector<u32> map(baseV);
    for (u32 i = 0; i < baseV; ++i) {
        if (weld && std::fabs(comp(mesh.positions[i]) - coord) <= weldEps) {
            map[i] = i;  // share seam vertices
        } else {
            map[i] = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(reflect(mesh.positions[i]));
        }
    }
    for (u32 f = 0; f < baseF; ++f) {
        MeshFace c = mesh.faces[f];
        for (u32& v : c.vertices) v = map[v];
        std::reverse(c.vertices.begin(), c.vertices.end());
        if (!c.uvs.empty()) std::reverse(c.uvs.begin(), c.uvs.end());
        mesh.faces.push_back(std::move(c));
    }
    mesh.Cleanup();  // drop any degenerate seam faces
    mesh.Touch();
    return true;
}

bool ArrayMesh(EditableMesh& mesh, u32 count, const Vec3& offset, std::string* error) {
    if (count <= 1) return true;
    if (mesh.faces.empty() || mesh.positions.empty()) {
        if (error) *error = "ProMesh array: mesh is empty";
        return false;
    }
    const u32 baseV = mesh.VertexCount();
    const u32 baseF = mesh.FaceCount();
    const std::vector<Vec3> basePos(mesh.positions.begin(), mesh.positions.begin() + baseV);
    const std::vector<MeshFace> baseFaces(mesh.faces.begin(), mesh.faces.begin() + baseF);
    for (u32 k = 1; k < count; ++k) {
        const u32 voff = baseV * k;
        const Vec3 d = Mul(offset, static_cast<f32>(k));
        for (u32 i = 0; i < baseV; ++i) mesh.positions.push_back(Add(basePos[i], d));
        for (const MeshFace& f : baseFaces) {
            MeshFace c = f;
            for (u32& v : c.vertices) v += voff;
            mesh.faces.push_back(std::move(c));
        }
    }
    mesh.Touch();
    return true;
}

bool SolidifyMesh(EditableMesh& mesh, f32 thickness, std::string* error) {
    if (thickness <= 1.0e-6f) {
        if (error) *error = "ProMesh solidify: thickness must be positive";
        return false;
    }
    if (mesh.faces.empty()) {
        if (error) *error = "ProMesh solidify: mesh is empty";
        return false;
    }
    const u32 baseV = mesh.VertexCount();
    const u32 baseF = mesh.FaceCount();
    std::vector<Vec3> vn(baseV, Vec3{0.0f, 0.0f, 0.0f});
    for (u32 f = 0; f < baseF; ++f) {
        const Vec3 n = Mul(mesh.FaceNormal(f), mesh.FaceArea(f));
        for (u32 v : mesh.faces[f].vertices) vn[v] = Add(vn[v], n);
    }
    for (Vec3& n : vn) n = Normalize(n);
    std::vector<u32> inner(baseV);
    for (u32 i = 0; i < baseV; ++i) {
        inner[i] = static_cast<u32>(mesh.positions.size());
        mesh.positions.push_back(Sub(mesh.positions[i], Mul(vn[i], thickness)));
    }
    // Inner shell: copies of the original faces, wound the other way.
    for (u32 f = 0; f < baseF; ++f) {
        MeshFace c = mesh.faces[f];
        for (u32& v : c.vertices) v = inner[v];
        std::reverse(c.vertices.begin(), c.vertices.end());
        if (!c.uvs.empty()) std::reverse(c.uvs.begin(), c.uvs.end());
        mesh.faces.push_back(std::move(c));
    }
    // Bridge every open boundary edge of the original surface.
    std::unordered_map<u64, u32> edgeCount;
    std::unordered_map<u64, std::pair<u32, u32>> edgeDir;
    for (u32 f = 0; f < baseF; ++f) {
        const auto& v = mesh.faces[f].vertices;
        const u32 m = static_cast<u32>(v.size());
        for (u32 i = 0; i < m; ++i) {
            const u32 a = v[i], b = v[(i + 1) % m];
            const EdgeKey k = EdgeKey::Make(a, b);
            const u64 id = (static_cast<u64>(k.a) << 32) | k.b;
            if (++edgeCount[id] == 1) edgeDir[id] = {a, b};
        }
    }
    for (const auto& [id, cnt] : edgeCount) {
        if (cnt != 1) continue;  // interior edge
        const auto [a, b] = edgeDir[id];
        MeshFace q;
        q.vertices = {a, b, inner[b], inner[a]};
        mesh.faces.push_back(std::move(q));
    }
    mesh.Touch();
    return true;
}

bool BridgeFaces(EditableMesh& mesh, u32 faceA, u32 faceB, std::string* error) {
    if (faceA >= mesh.faces.size() || faceB >= mesh.faces.size() || faceA == faceB) {
        if (error) *error = "ProMesh bridge: select two distinct faces";
        return false;
    }
    const std::vector<u32> A = mesh.faces[faceA].vertices;
    const std::vector<u32> B = mesh.faces[faceB].vertices;
    if (A.size() != B.size() || A.size() < 3) {
        if (error) *error = "ProMesh bridge: faces must have the same corner count (>= 3)";
        return false;
    }
    const u32 m = static_cast<u32>(A.size());
    const std::vector<u32> Bfwd = B;
    const std::vector<u32> Brev(B.rbegin(), B.rend());
    auto distSq = [&](u32 va, u32 vb) {
        const Vec3 d = Sub(mesh.positions[va], mesh.positions[vb]);
        return Dot(d, d);
    };
    // Try the second loop in both directions and every rotation; pick the
    // alignment whose paired corners are closest (a non-twisted bridge).
    const std::vector<u32>* bestLoop = &Bfwd;
    u32 best = 0;
    f32 bestD = std::numeric_limits<f32>::max();
    for (const std::vector<u32>* loop : {&Bfwd, &Brev}) {
        for (u32 s = 0; s < m; ++s) {
            f32 d = 0.0f;
            for (u32 i = 0; i < m; ++i) d += distSq(A[i], (*loop)[(i + s) % m]);
            if (d < bestD) { bestD = d; best = s; bestLoop = loop; }
        }
    }
    const std::vector<u32>& L = *bestLoop;
    std::vector<MeshFace> quads;
    quads.reserve(m);
    for (u32 i = 0; i < m; ++i) {
        const u32 a0 = A[i], a1 = A[(i + 1) % m];
        const u32 b0 = L[(i + best) % m], b1 = L[(i + 1 + best) % m];
        MeshFace q;
        q.vertices = {a0, a1, b1, b0};
        quads.push_back(std::move(q));
    }
    std::vector<MeshFace> kept;
    kept.reserve(mesh.faces.size() - 2 + m);
    for (u32 f = 0; f < mesh.faces.size(); ++f)
        if (f != faceA && f != faceB) kept.push_back(std::move(mesh.faces[f]));
    for (MeshFace& q : quads) kept.push_back(std::move(q));
    mesh.faces = std::move(kept);
    mesh.Touch();
    return true;
}

namespace {

// --- BSP constructive solid geometry (after Evan Wallace's csg.js) ----------
// Polygons are kept convex by triangulating the inputs; splitting a convex
// polygon by a plane yields convex pieces, so the invariant holds throughout.

constexpr f32 kCsgEps = 1.0e-5f;

struct CsgVertex {
    Vec3 pos;
    Vec2 uv;
};

struct CsgPolygon {
    std::vector<CsgVertex> verts;
    Vec3 normal{0.0f, 1.0f, 0.0f};
    f32 w = 0.0f;
    std::string material;
    bool smooth = false;

    void ComputePlane() {
        if (verts.size() >= 3)
            normal = Normalize(Cross(Sub(verts[1].pos, verts[0].pos),
                                     Sub(verts[2].pos, verts[0].pos)));
        w = Dot(normal, verts[0].pos);
    }
    void Flip() {
        std::reverse(verts.begin(), verts.end());
        normal = Mul(normal, -1.0f);
        w = -w;
    }
};

CsgVertex LerpVertex(const CsgVertex& a, const CsgVertex& b, f32 t) {
    return CsgVertex{Add(a.pos, Mul(Sub(b.pos, a.pos), t)),
                     Vec2{a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t}};
}

// Splits `poly` by the plane (pn, pw) into the four output buckets.
void SplitPolygon(const CsgPolygon& poly, const Vec3& pn, f32 pw,
                  std::vector<CsgPolygon>& coplanarFront, std::vector<CsgPolygon>& coplanarBack,
                  std::vector<CsgPolygon>& front, std::vector<CsgPolygon>& back) {
    enum { kCoplanar = 0, kFront = 1, kBack = 2, kSpanning = 3 };
    int polyType = 0;
    std::vector<int> types(poly.verts.size());
    for (usize i = 0; i < poly.verts.size(); ++i) {
        const f32 t = Dot(pn, poly.verts[i].pos) - pw;
        const int type = (t < -kCsgEps) ? kBack : (t > kCsgEps) ? kFront : kCoplanar;
        polyType |= type;
        types[i] = type;
    }
    switch (polyType) {
        case kCoplanar:
            (Dot(pn, poly.normal) > 0.0f ? coplanarFront : coplanarBack).push_back(poly);
            break;
        case kFront:
            front.push_back(poly);
            break;
        case kBack:
            back.push_back(poly);
            break;
        default: {  // spanning
            std::vector<CsgVertex> f, b;
            const usize n = poly.verts.size();
            for (usize i = 0; i < n; ++i) {
                const usize j = (i + 1) % n;
                const int ti = types[i], tj = types[j];
                const CsgVertex& vi = poly.verts[i];
                const CsgVertex& vj = poly.verts[j];
                if (ti != kBack) f.push_back(vi);
                if (ti != kFront) b.push_back(vi);
                if ((ti | tj) == kSpanning) {
                    const f32 t = (pw - Dot(pn, vi.pos)) / Dot(pn, Sub(vj.pos, vi.pos));
                    const CsgVertex v = LerpVertex(vi, vj, t);
                    f.push_back(v);
                    b.push_back(v);
                }
            }
            if (f.size() >= 3) {
                CsgPolygon p = poly;
                p.verts = std::move(f);
                front.push_back(std::move(p));
            }
            if (b.size() >= 3) {
                CsgPolygon p = poly;
                p.verts = std::move(b);
                back.push_back(std::move(p));
            }
            break;
        }
    }
}

struct CsgNode {
    bool hasPlane = false;
    Vec3 pn{0.0f, 1.0f, 0.0f};
    f32 pw = 0.0f;
    std::vector<CsgPolygon> polygons;
    std::unique_ptr<CsgNode> front, back;

    void Build(std::vector<CsgPolygon> polys) {
        if (polys.empty()) return;
        if (!hasPlane) {
            hasPlane = true;
            pn = polys[0].normal;
            pw = polys[0].w;
        }
        std::vector<CsgPolygon> f, b;
        for (const CsgPolygon& p : polys)
            SplitPolygon(p, pn, pw, polygons, polygons, f, b);
        if (!f.empty()) {
            if (!front) front = std::make_unique<CsgNode>();
            front->Build(std::move(f));
        }
        if (!b.empty()) {
            if (!back) back = std::make_unique<CsgNode>();
            back->Build(std::move(b));
        }
    }

    std::vector<CsgPolygon> ClipPolygons(const std::vector<CsgPolygon>& polys) const {
        if (!hasPlane) return polys;
        std::vector<CsgPolygon> f, b, cf, cb;
        for (const CsgPolygon& p : polys) SplitPolygon(p, pn, pw, cf, cb, f, b);
        // Coplanar-front stays in front, coplanar-back in back (csg.js convention).
        for (CsgPolygon& p : cf) f.push_back(std::move(p));
        for (CsgPolygon& p : cb) b.push_back(std::move(p));
        std::vector<CsgPolygon> result = front ? front->ClipPolygons(f) : f;
        if (back) {
            std::vector<CsgPolygon> bb = back->ClipPolygons(b);
            result.insert(result.end(), std::make_move_iterator(bb.begin()),
                          std::make_move_iterator(bb.end()));
        }
        return result;
    }

    void ClipTo(const CsgNode& other) {
        polygons = other.ClipPolygons(polygons);
        if (front) front->ClipTo(other);
        if (back) back->ClipTo(other);
    }

    void Invert() {
        for (CsgPolygon& p : polygons) p.Flip();
        pn = Mul(pn, -1.0f);
        pw = -pw;
        std::swap(front, back);
        if (front) front->Invert();
        if (back) back->Invert();
    }

    void AllPolygons(std::vector<CsgPolygon>& out) const {
        out.insert(out.end(), polygons.begin(), polygons.end());
        if (front) front->AllPolygons(out);
        if (back) back->AllPolygons(out);
    }
};

std::vector<CsgPolygon> MeshToPolygons(const EditableMesh& mesh) {
    std::vector<CsgPolygon> polys;
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        const usize n = face.vertices.size();
        if (n < 3) continue;
        const std::string mat = face.material < mesh.materials.size()
                                    ? mesh.materials[face.material]
                                    : std::string();
        for (usize i = 1; i + 1 < n; ++i) {  // fan triangulation
            CsgPolygon p;
            p.material = mat;
            p.smooth = face.smooth;
            for (usize c : {usize(0), i, i + 1}) {
                CsgVertex v;
                v.pos = mesh.positions[face.vertices[c]];
                v.uv = c < face.uvs.size() ? face.uvs[c] : Vec2{0.0f, 0.0f};
                p.verts.push_back(v);
            }
            p.ComputePlane();
            polys.push_back(std::move(p));
        }
    }
    return polys;
}

}  // namespace

bool BooleanMesh(EditableMesh& mesh, const EditableMesh& tool, BooleanOp op, std::string* error) {
    if (mesh.faces.empty() || tool.faces.empty()) {
        if (error) *error = "ProMesh boolean: both meshes must have geometry";
        return false;
    }
    auto a = std::make_unique<CsgNode>();
    auto b = std::make_unique<CsgNode>();
    a->Build(MeshToPolygons(mesh));
    b->Build(MeshToPolygons(tool));

    switch (op) {
        case BooleanOp::Union:
            a->ClipTo(*b);
            b->ClipTo(*a);
            b->Invert();
            b->ClipTo(*a);
            b->Invert();
            break;
        case BooleanOp::Difference:
            a->Invert();
            a->ClipTo(*b);
            b->ClipTo(*a);
            b->Invert();
            b->ClipTo(*a);
            b->Invert();
            break;
        case BooleanOp::Intersect:
            a->Invert();
            b->ClipTo(*a);
            b->Invert();
            a->ClipTo(*b);
            b->ClipTo(*a);
            break;
    }
    std::vector<CsgPolygon> bPolys;
    b->AllPolygons(bPolys);
    a->Build(std::move(bPolys));
    if (op == BooleanOp::Difference || op == BooleanOp::Intersect) a->Invert();

    std::vector<CsgPolygon> result;
    a->AllPolygons(result);
    if (result.empty()) {
        if (error) *error = "ProMesh boolean: the result is empty";
        return false;
    }

    EditableMesh out;
    out.materials = mesh.materials;
    auto slotFor = [&](const std::string& path) -> u32 {
        for (u32 i = 0; i < out.materials.size(); ++i)
            if (out.materials[i] == path) return i;
        out.materials.push_back(path);
        return static_cast<u32>(out.materials.size() - 1);
    };
    if (out.materials.empty()) out.materials.push_back(std::string());
    for (const CsgPolygon& p : result) {
        if (p.verts.size() < 3) continue;
        MeshFace face;
        face.material = slotFor(p.material);
        face.smooth = p.smooth;
        for (const CsgVertex& v : p.verts) {
            face.vertices.push_back(static_cast<u32>(out.positions.size()));
            out.positions.push_back(v.pos);
            face.uvs.push_back(v.uv);
        }
        out.faces.push_back(std::move(face));
    }
    // Weld the shared cut vertices the BSP produced independently per polygon.
    MergeByDistance(out, {}, 1.0e-4f, nullptr);
    out.Cleanup();
    out.revision = mesh.revision;
    mesh = std::move(out);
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

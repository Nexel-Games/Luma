#include "Luma/ProMesh/EditableMesh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

#include "Luma/Serialization/SerialValue.h"

namespace Luma::ProMesh {
namespace {

bool Finite(const Math::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

bool EditableMesh::Validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    for (usize i = 0; i < positions.size(); ++i) {
        if (!Finite(positions[i])) {
            return fail("vertex " + std::to_string(i) + " has a non-finite position");
        }
    }
    for (usize f = 0; f < faces.size(); ++f) {
        const MeshFace& face = faces[f];
        if (face.vertices.size() < 3) {
            return fail("face " + std::to_string(f) + " has fewer than three corners");
        }
        if (!face.uvs.empty() && face.uvs.size() != face.vertices.size()) {
            return fail("face " + std::to_string(f) + " has a mismatched UV count");
        }
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const u32 v = face.vertices[c];
            if (v >= positions.size()) {
                return fail("face " + std::to_string(f) + " references vertex " + std::to_string(v) +
                            " outside the mesh");
            }
            if (v == face.vertices[(c + 1) % face.vertices.size()]) {
                return fail("face " + std::to_string(f) + " repeats a vertex");
            }
            if (!face.uvs.empty()) {
                const Math::Vec2& uv = face.uvs[c];
                if (!std::isfinite(uv.x) || !std::isfinite(uv.y)) {
                    return fail("face " + std::to_string(f) + " has a non-finite UV");
                }
            }
        }
        if (FaceArea(static_cast<u32>(f)) < 1e-10f) {
            return fail("face " + std::to_string(f) + " has zero area");
        }
        if (!materials.empty() && face.material >= materials.size()) {
            return fail("face " + std::to_string(f) + " uses material slot " +
                        std::to_string(face.material) + " which does not exist");
        }
    }
    if (error) error->clear();
    return true;
}

usize EditableMesh::Cleanup() {
    std::vector<MeshFace> kept;
    kept.reserve(faces.size());
    usize removed = 0;
    for (MeshFace& face : faces) {
        std::vector<u32> unique;
        unique.reserve(face.vertices.size());
        for (u32 v : face.vertices) {
            if (unique.empty() || unique.back() != v) unique.push_back(v);
        }
        if (unique.size() > 2 && unique.front() == unique.back()) unique.pop_back();
        const bool degenerate = unique.size() < 3;
        if (!degenerate) {
            face.vertices = std::move(unique);
            if (!face.uvs.empty() && face.uvs.size() != face.vertices.size()) face.uvs.clear();
            // Local area check (the face is not in `faces` anymore once moved).
            Math::Vec3 normal{0.0f, 0.0f, 0.0f};
            for (usize i = 0; i < face.vertices.size(); ++i) {
                const Math::Vec3& a = positions[face.vertices[i]];
                const Math::Vec3& b = positions[face.vertices[(i + 1) % face.vertices.size()]];
                normal.x += (a.y - b.y) * (a.z + b.z);
                normal.y += (a.z - b.z) * (a.x + b.x);
                normal.z += (a.x - b.x) * (a.y + b.y);
            }
            if (Math::Dot(normal, normal) < 1e-20f) {
                ++removed;
                continue;
            }
            kept.push_back(std::move(face));
        } else {
            ++removed;
        }
    }
    faces = std::move(kept);

    std::vector<bool> used(positions.size(), false);
    for (const MeshFace& face : faces) {
        for (u32 v : face.vertices) used[v] = true;
    }
    std::vector<u32> remap(positions.size(), 0);
    std::vector<Math::Vec3> packed;
    packed.reserve(positions.size());
    for (usize i = 0; i < positions.size(); ++i) {
        if (!used[i]) continue;
        remap[i] = static_cast<u32>(packed.size());
        packed.push_back(positions[i]);
    }
    if (packed.size() != positions.size()) {
        for (MeshFace& face : faces) {
            for (u32& v : face.vertices) v = remap[v];
        }
        positions = std::move(packed);
    }
    if (removed > 0) Touch();
    return removed;
}

Math::Vec3 EditableMesh::FaceNormal(u32 faceIndex) const {
    if (faceIndex >= faces.size()) return {0.0f, 1.0f, 0.0f};
    const MeshFace& face = faces[faceIndex];
    Math::Vec3 n{0.0f, 0.0f, 0.0f};
    for (usize i = 0; i < face.vertices.size(); ++i) {
        const Math::Vec3& a = positions[face.vertices[i]];
        const Math::Vec3& b = positions[face.vertices[(i + 1) % face.vertices.size()]];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    const f32 len = std::sqrt(Math::Dot(n, n));
    if (len < 1e-12f) return {0.0f, 1.0f, 0.0f};
    return n * (1.0f / len);
}

Math::Vec3 EditableMesh::FaceCenter(u32 faceIndex) const {
    if (faceIndex >= faces.size()) return {};
    const MeshFace& face = faces[faceIndex];
    Math::Vec3 c{0.0f, 0.0f, 0.0f};
    for (u32 v : face.vertices) c = c + positions[v];
    return c * (1.0f / static_cast<f32>(face.vertices.size()));
}

f32 EditableMesh::FaceArea(u32 faceIndex) const {
    if (faceIndex >= faces.size()) return 0.0f;
    const MeshFace& face = faces[faceIndex];
    Math::Vec3 n{0.0f, 0.0f, 0.0f};
    for (usize i = 0; i < face.vertices.size(); ++i) {
        const Math::Vec3& a = positions[face.vertices[i]];
        const Math::Vec3& b = positions[face.vertices[(i + 1) % face.vertices.size()]];
        n.x += (a.y - b.y) * (a.z + b.z);
        n.y += (a.z - b.z) * (a.x + b.x);
        n.z += (a.x - b.x) * (a.y + b.y);
    }
    return 0.5f * std::sqrt(Math::Dot(n, n));
}

MeshBounds EditableMesh::Bounds() const {
    MeshBounds b;
    if (positions.empty()) return b;
    b.min = b.max = positions[0];
    for (const Math::Vec3& p : positions) {
        b.min.x = std::min(b.min.x, p.x);
        b.min.y = std::min(b.min.y, p.y);
        b.min.z = std::min(b.min.z, p.z);
        b.max.x = std::max(b.max.x, p.x);
        b.max.y = std::max(b.max.y, p.y);
        b.max.z = std::max(b.max.z, p.z);
    }
    b.valid = true;
    return b;
}

u32 EditableMesh::Append(const EditableMesh& other) {
    const u32 base = static_cast<u32>(positions.size());
    const u32 firstFace = static_cast<u32>(faces.size());
    positions.insert(positions.end(), other.positions.begin(), other.positions.end());
    for (const MeshFace& source : other.faces) {
        MeshFace face = source;
        for (u32& v : face.vertices) v += base;
        // Merge material slots by path.
        if (!other.materials.empty()) {
            const std::string& path = other.materials[std::min<usize>(source.material, other.materials.size() - 1)];
            auto it = std::find(materials.begin(), materials.end(), path);
            if (it == materials.end()) {
                materials.push_back(path);
                face.material = static_cast<u32>(materials.size() - 1);
            } else {
                face.material = static_cast<u32>(it - materials.begin());
            }
        } else {
            face.material = 0;
        }
        faces.push_back(std::move(face));
    }
    Touch();
    return firstFace;
}

void EditableMesh::FlipFace(u32 faceIndex) {
    if (faceIndex >= faces.size()) return;
    MeshFace& face = faces[faceIndex];
    std::reverse(face.vertices.begin(), face.vertices.end());
    if (!face.uvs.empty()) std::reverse(face.uvs.begin(), face.uvs.end());
    Touch();
}

bool MeshAdjacency::IsBoundary(const EdgeKey& key) const {
    const u32 index = FindEdge(key);
    return index != kInvalid && edges[index].faces.size() == 1;
}

u32 MeshAdjacency::FindEdge(const EdgeKey& key) const {
    auto it = edgeIndex.find(key);
    return it == edgeIndex.end() ? kInvalid : it->second;
}

MeshAdjacency BuildAdjacency(const EditableMesh& mesh) {
    MeshAdjacency out;
    out.vertexFaces.resize(mesh.positions.size());
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        std::unordered_set<u32> unique;
        for (usize c = 0; c < face.vertices.size(); ++c) {
            const u32 a = face.vertices[c];
            const u32 b = face.vertices[(c + 1) % face.vertices.size()];
            unique.insert(a);
            const EdgeKey key = EdgeKey::Make(a, b);
            auto it = out.edgeIndex.find(key);
            if (it == out.edgeIndex.end()) {
                const u32 index = static_cast<u32>(out.edges.size());
                out.edges.push_back({key, {f}});
                out.edgeIndex.emplace(key, index);
            } else {
                std::vector<u32>& adjacent = out.edges[it->second].faces;
                if (std::find(adjacent.begin(), adjacent.end(), f) == adjacent.end()) adjacent.push_back(f);
            }
        }
        for (u32 v : unique) {
            if (v < out.vertexFaces.size()) out.vertexFaces[v].push_back(f);
        }
    }
    return out;
}

u32 TriangleCount(const EditableMesh& mesh) {
    u32 count = 0;
    for (const MeshFace& face : mesh.faces) {
        if (face.vertices.size() >= 3) count += static_cast<u32>(face.vertices.size() - 2);
    }
    return count;
}

SerialValue SerializeEditableMesh(const EditableMesh& mesh) {
    SerialValue root = SerialValue::MakeObject();
    SerialValue positions = SerialValue::MakeArray();
    for (const Math::Vec3& p : mesh.positions) {
        positions.PushBack(static_cast<f64>(p.x));
        positions.PushBack(static_cast<f64>(p.y));
        positions.PushBack(static_cast<f64>(p.z));
    }
    root["positions"] = std::move(positions);
    SerialValue faces = SerialValue::MakeArray();
    for (const MeshFace& face : mesh.faces) {
        SerialValue f = SerialValue::MakeObject();
        SerialValue vertices = SerialValue::MakeArray();
        for (u32 v : face.vertices) vertices.PushBack(static_cast<i64>(v));
        f["v"] = std::move(vertices);
        if (!face.uvs.empty()) {
            SerialValue uvs = SerialValue::MakeArray();
            for (const Math::Vec2& uv : face.uvs) {
                uvs.PushBack(static_cast<f64>(uv.x));
                uvs.PushBack(static_cast<f64>(uv.y));
            }
            f["uv"] = std::move(uvs);
        }
        f["m"] = static_cast<i64>(face.material);
        f["s"] = face.smooth;
        faces.PushBack(std::move(f));
    }
    root["faces"] = std::move(faces);
    SerialValue materials = SerialValue::MakeArray();
    for (const std::string& path : mesh.materials) materials.PushBack(SerialValue{path});
    root["materials"] = std::move(materials);
    root["revision"] = static_cast<i64>(mesh.revision);
    return root;
}

bool DeserializeEditableMesh(const SerialValue& value, EditableMesh& mesh, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!value.IsObject()) return fail("ProMesh mesh payload is not an object");
    const SerialValue* positions = value.Find("positions");
    if (!positions || !positions->IsArray() || positions->Size() % 3 != 0) {
        return fail("ProMesh mesh has no valid 'positions' array");
    }
    EditableMesh out;
    out.positions.reserve(positions->Size() / 3);
    for (usize i = 0; i + 2 < positions->Size(); i += 3) {
        out.positions.push_back({static_cast<f32>(positions->At(i).AsFloat()),
                                 static_cast<f32>(positions->At(i + 1).AsFloat()),
                                 static_cast<f32>(positions->At(i + 2).AsFloat())});
    }
    if (const SerialValue* materials = value.Find("materials"); materials && materials->IsArray()) {
        for (const SerialValue& material : materials->Elements()) out.materials.push_back(material.AsString());
    }
    const SerialValue* faces = value.Find("faces");
    if (!faces || !faces->IsArray()) return fail("ProMesh mesh has no 'faces' array");
    out.faces.reserve(faces->Size());
    for (const SerialValue& f : faces->Elements()) {
        MeshFace face;
        if (const SerialValue* v = f.Find("v"); v && v->IsArray()) {
            for (const SerialValue& index : v->Elements()) face.vertices.push_back(static_cast<u32>(index.AsInt()));
        }
        if (face.vertices.size() < 3) continue;
        if (const SerialValue* uv = f.Find("uv"); uv && uv->IsArray() && uv->Size() == face.vertices.size() * 2) {
            face.uvs.reserve(face.vertices.size());
            for (usize i = 0; i + 1 < uv->Size(); i += 2) {
                face.uvs.push_back({static_cast<f32>(uv->At(i).AsFloat()),
                                    static_cast<f32>(uv->At(i + 1).AsFloat())});
            }
        }
        if (const SerialValue* m = f.Find("m")) face.material = static_cast<u32>(std::max<i64>(0, m->AsInt()));
        if (const SerialValue* s = f.Find("s")) face.smooth = s->AsBool();
        if (!out.materials.empty() && face.material >= out.materials.size()) face.material = 0;
        out.faces.push_back(std::move(face));
    }
    if (const SerialValue* revision = value.Find("revision")) {
        out.revision = static_cast<u64>(std::max<i64>(1, revision->AsInt()));
    }
    if (!out.Validate(error)) return false;
    mesh = std::move(out);
    if (error) error->clear();
    return true;
}

}  // namespace Luma::ProMesh

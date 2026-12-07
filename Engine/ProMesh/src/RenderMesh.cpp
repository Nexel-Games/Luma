#include "Luma/ProMesh/RenderMesh.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace Luma::ProMesh {
namespace {

using Math::Vec2;
using Math::Vec3;

Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Mul(const Vec3& a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }

Vec2 PlanarUV(const Vec3& p, const Vec3& normal) {
    const f32 ax = std::fabs(normal.x), ay = std::fabs(normal.y), az = std::fabs(normal.z);
    if (ay >= ax && ay >= az) return {p.x, p.z};
    if (ax >= az) return {p.z, p.y};
    return {p.x, p.y};
}

}  // namespace

MeshData BuildRenderMesh(const EditableMesh& mesh) {
    MeshData out;
    if (mesh.faces.empty()) return out;

    // Area-weighted vertex normals used for smooth-shaded corners.
    std::vector<Vec3> accumulated(mesh.positions.size(), Vec3{0.0f, 0.0f, 0.0f});
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const Vec3 normal = mesh.FaceNormal(f);
        const f32 area = mesh.FaceArea(f);
        for (u32 v : mesh.faces[f].vertices) accumulated[v] = Add(accumulated[v], Mul(normal, area));
    }

    std::map<u32, std::vector<u32>> sectionIndices;
    for (u32 f = 0; f < mesh.faces.size(); ++f) {
        const MeshFace& face = mesh.faces[f];
        if (face.vertices.size() < 3) continue;
        const Vec3 faceNormal = mesh.FaceNormal(f);
        std::vector<u32> corners;
        corners.reserve(face.vertices.size());
        for (usize i = 0; i < face.vertices.size(); ++i) {
            const u32 v = face.vertices[i];
            Vec3 normal = faceNormal;
            if (face.smooth) {
                const Vec3& sum = accumulated[v];
                if (Dot(sum, sum) > 1.0e-12f) normal = Normalize(sum);
            }
            const Vec2 uv = face.uvs.empty() ? PlanarUV(mesh.positions[v], faceNormal) : face.uvs[i];
            MeshVertex vertex;
            vertex.position = mesh.positions[v];
            vertex.normal = normal;
            vertex.uv0 = uv;
            corners.push_back(static_cast<u32>(out.vertices.size()));
            out.vertices.push_back(vertex);
        }
        std::vector<u32>& indices = sectionIndices[face.material];
        for (usize i = 1; i + 1 < corners.size(); ++i) {
            indices.push_back(corners[0]);
            indices.push_back(corners[i]);
            indices.push_back(corners[i + 1]);
        }
    }

    // One contiguous index range per material slot, in slot order.
    for (auto& [slot, indices] : sectionIndices) {
        if (indices.empty()) continue;
        MeshSection section;
        section.indexOffset = static_cast<u32>(out.indices.size());
        section.indexCount = static_cast<u32>(indices.size());
        if (slot < mesh.materials.size()) section.materialName = mesh.materials[slot];
        out.sections.push_back(std::move(section));
        out.indices.insert(out.indices.end(), indices.begin(), indices.end());
    }
    if (out.sections.empty()) return out;

    // Per-vertex tangents from UV derivatives, orthonormalised against the
    // normal and signed for the bitangent handedness.
    std::vector<Vec3> tangentSum(out.vertices.size(), Vec3{0.0f, 0.0f, 0.0f});
    std::vector<Vec3> bitangentSum(out.vertices.size(), Vec3{0.0f, 0.0f, 0.0f});
    for (usize i = 0; i + 2 < out.indices.size(); i += 3) {
        const u32 i0 = out.indices[i], i1 = out.indices[i + 1], i2 = out.indices[i + 2];
        const MeshVertex& v0 = out.vertices[i0];
        const MeshVertex& v1 = out.vertices[i1];
        const MeshVertex& v2 = out.vertices[i2];
        const Vec3 e1 = Sub(v1.position, v0.position);
        const Vec3 e2 = Sub(v2.position, v0.position);
        const Vec2 d1{v1.uv0.x - v0.uv0.x, v1.uv0.y - v0.uv0.y};
        const Vec2 d2{v2.uv0.x - v0.uv0.x, v2.uv0.y - v0.uv0.y};
        const f32 det = d1.x * d2.y - d1.y * d2.x;
        if (std::fabs(det) < 1.0e-12f) continue;
        const f32 inv = 1.0f / det;
        const Vec3 t = Mul(Sub(Mul(e1, d2.y), Mul(e2, d1.y)), inv);
        const Vec3 b = Mul(Sub(Mul(e2, d1.x), Mul(e1, d2.x)), inv);
        for (u32 index : {i0, i1, i2}) {
            tangentSum[index] = Add(tangentSum[index], t);
            bitangentSum[index] = Add(bitangentSum[index], b);
        }
    }
    for (usize i = 0; i < out.vertices.size(); ++i) {
        MeshVertex& vertex = out.vertices[i];
        Vec3 tangent = tangentSum[i];
        tangent = Sub(tangent, Mul(vertex.normal, Dot(vertex.normal, tangent)));
        if (Dot(tangent, tangent) < 1.0e-12f) {
            // Any direction orthogonal to the normal.
            const Vec3 axis = std::fabs(vertex.normal.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f}
                                                                : Vec3{1.0f, 0.0f, 0.0f};
            tangent = Normalize(Cross(vertex.normal, axis));
        } else {
            tangent = Normalize(tangent);
        }
        const f32 handedness = Dot(Cross(vertex.normal, tangent), bitangentSum[i]) < 0.0f ? -1.0f : 1.0f;
        vertex.tangent = {tangent.x, tangent.y, tangent.z, handedness};
    }

    return out;
}

}  // namespace Luma::ProMesh

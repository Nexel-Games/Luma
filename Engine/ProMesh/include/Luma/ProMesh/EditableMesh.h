#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

// ProMesh editable polygon mesh.
//
// The authoritative modelling data is an indexed polygon mesh: positions plus
// n-gon faces whose corners carry their own UV. Connectivity (edges, adjacent
// faces, boundaries) is derived on demand by BuildAdjacency(). This keeps the
// representation robust for open meshes, T-junctions and non-manifold input,
// which a strict half-edge structure would reject or silently repair.
//
// Renderable triangles, split normals and material sections are produced by
// BuildRenderMesh() (RenderMesh.h); they are never the source of truth.

namespace Luma {
class SerialValue;
}

namespace Luma::ProMesh {

inline constexpr u32 kInvalid = 0xFFFFFFFFu;

struct MeshFace {
    std::vector<u32> vertices;   // corner vertex indices, CCW seen from outside
    std::vector<Math::Vec2> uvs; // one UV per corner (empty = auto UV)
    u32 material = 0;            // index into EditableMesh::materials
    bool smooth = false;         // interpolate normals across this face
};

struct MeshBounds {
    Math::Vec3 min{0.0f, 0.0f, 0.0f};
    Math::Vec3 max{0.0f, 0.0f, 0.0f};
    bool valid = false;
};

struct EditableMesh {
    std::vector<Math::Vec3> positions;
    std::vector<MeshFace> faces;
    // Material slots as virtual asset paths ("" = the Default Material).
    std::vector<std::string> materials;
    u64 revision = 1;  // bumped by every successful edit

    bool Empty() const { return positions.empty() || faces.empty(); }
    u32 VertexCount() const { return static_cast<u32>(positions.size()); }
    u32 FaceCount() const { return static_cast<u32>(faces.size()); }

    // Bumps the revision (call after any mutation).
    void Touch() { ++revision; }

    // Structural validation. Returns false and fills `error` for out-of-range
    // indices, faces with fewer than three corners, repeated consecutive
    // corners, non-finite positions and degenerate (zero-area) faces.
    bool Validate(std::string* error = nullptr) const;

    // Removes faces with repeated corners or zero area and unused vertices.
    // Returns the number of removed faces.
    usize Cleanup();

    // Face geometry. Newell normal for n-gons.
    Math::Vec3 FaceNormal(u32 face) const;
    Math::Vec3 FaceCenter(u32 face) const;
    f32 FaceArea(u32 face) const;
    MeshBounds Bounds() const;

    // Appends `other`'s geometry (positions offset, faces remapped). Material
    // slots are merged by path. Returns the index of the first appended face.
    u32 Append(const EditableMesh& other);

    // Reverses the winding (and UV order) of `face`.
    void FlipFace(u32 face);
};

// --- Adjacency -------------------------------------------------------------

struct EdgeKey {
    u32 a = 0;
    u32 b = 0;

    static EdgeKey Make(u32 v0, u32 v1) {
        return v0 < v1 ? EdgeKey{v0, v1} : EdgeKey{v1, v0};
    }
    bool operator==(const EdgeKey& other) const { return a == other.a && b == other.b; }
};

struct EdgeKeyHash {
    usize operator()(const EdgeKey& e) const noexcept {
        return (static_cast<usize>(e.a) << 32) ^ static_cast<usize>(e.b);
    }
};

struct EdgeRecord {
    EdgeKey key;
    std::vector<u32> faces;  // adjacent faces (1 = boundary, >2 = non-manifold)
};

struct MeshAdjacency {
    std::vector<EdgeRecord> edges;
    std::unordered_map<EdgeKey, u32, EdgeKeyHash> edgeIndex;
    std::vector<std::vector<u32>> vertexFaces;

    bool IsBoundary(const EdgeKey& e) const;
    u32 FindEdge(const EdgeKey& e) const;  // index or kInvalid
};

MeshAdjacency BuildAdjacency(const EditableMesh& mesh);

// Triangle count of the triangulated render mesh.
u32 TriangleCount(const EditableMesh& mesh);

// --- Serialization ---------------------------------------------------------

// Compact JSON-tree form stored in the scene: positions as flat triples, faces
// as {v, uv, m, s}. UVs are optional.
SerialValue SerializeEditableMesh(const EditableMesh& mesh);
bool DeserializeEditableMesh(const SerialValue& value, EditableMesh& mesh,
                             std::string* error = nullptr);

}  // namespace Luma::ProMesh

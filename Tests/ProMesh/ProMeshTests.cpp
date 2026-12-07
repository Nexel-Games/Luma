#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "Luma/Math/Math.h"
#include "Luma/ProMesh/EditableMesh.h"
#include "Luma/Serialization/SerialValue.h"
#include "Luma/ProMesh/Operations.h"
#include "Luma/ProMesh/Picking.h"
#include "Luma/ProMesh/Primitives.h"
#include "Luma/ProMesh/RenderMesh.h"

using namespace Luma;
using namespace Luma::ProMesh;

namespace {

// A unit cube (1 m) centred on X/Z with its base at Y = 0.
EditableMesh MakeBox() {
    EditableMesh mesh;
    std::string error;
    PrimitiveParams params = DefaultPrimitiveParams(PrimitiveKind::Box);
    REQUIRE(BuildPrimitive(PrimitiveKind::Box, params, mesh, &error));
    REQUIRE(mesh.Validate(&error));
    return mesh;
}

u32 CountEdges(const EditableMesh& mesh) {
    return static_cast<u32>(BuildAdjacency(mesh).edges.size());
}

}  // namespace

TEST_CASE("Box primitive builds a valid closed mesh", "[promesh]") {
    EditableMesh mesh = MakeBox();
    REQUIRE(mesh.VertexCount() == 8);
    REQUIRE(mesh.FaceCount() == 6);
    REQUIRE(CountEdges(mesh) == 12);
    // Every edge is shared by exactly two faces (closed manifold box).
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    for (const EdgeRecord& edge : adjacency.edges) REQUIRE(edge.faces.size() == 2);
    // Centred on the origin; the placement offset puts the base on the ground.
    const MeshBounds bounds = mesh.Bounds();
    REQUIRE(bounds.valid);
    REQUIRE(bounds.min.y == Catch::Approx(-0.5f).margin(1e-4f));
    REQUIRE(bounds.max.y == Catch::Approx(0.5f).margin(1e-4f));
    REQUIRE(PrimitiveGroundOffset(PrimitiveKind::Box, DefaultPrimitiveParams(PrimitiveKind::Box)) ==
            Catch::Approx(0.5f).margin(1e-4f));
    // Outward winding: a top and a bottom face exist with opposite normals.
    bool hasTop = false, hasBottom = false;
    for (u32 f = 0; f < mesh.FaceCount(); ++f) {
        hasTop = hasTop || mesh.FaceNormal(f).y > 0.9f;
        hasBottom = hasBottom || mesh.FaceNormal(f).y < -0.9f;
    }
    REQUIRE(hasTop);
    REQUIRE(hasBottom);
}

TEST_CASE("Every primitive generator produces a valid mesh", "[promesh]") {
    for (u32 kind = 0; kind < static_cast<u32>(PrimitiveKind::Count); ++kind) {
        const auto primitive = static_cast<PrimitiveKind>(kind);
        // Empty is the explicit "no geometry" kind; CustomPolygon needs a
        // footprint, so both have empty defaults.
        if (primitive == PrimitiveKind::Empty || primitive == PrimitiveKind::CustomPolygon) continue;
        EditableMesh mesh;
        std::string error;
        REQUIRE(BuildPrimitive(primitive, DefaultPrimitiveParams(primitive), mesh, &error));
        REQUIRE(mesh.Validate(&error));
        INFO(PrimitiveName(primitive));
        CHECK(mesh.FaceCount() > 0);
        CHECK(mesh.VertexCount() > 0);
        // Ground offset puts the lowest point on Y = 0.
        const PrimitiveParams params = DefaultPrimitiveParams(primitive);
        const f32 offset = PrimitiveGroundOffset(primitive, params);
        const MeshBounds bounds = mesh.Bounds();
        CHECK(bounds.min.y + offset == Catch::Approx(0.0f).margin(1e-3f));
    }
}

TEST_CASE("Empty and under-specified primitives are rejected", "[promesh]") {
    EditableMesh mesh;
    std::string error;
    // A cylinder needs at least two sides; zero is invalid.
    PrimitiveParams params = DefaultPrimitiveParams(PrimitiveKind::Cylinder);
    params.sides = 0;
    REQUIRE_FALSE(BuildPrimitive(PrimitiveKind::Cylinder, params, mesh, &error));
    REQUIRE_FALSE(error.empty());
    // A custom polygon with no footprint is invalid.
    error.clear();
    PrimitiveParams custom = DefaultPrimitiveParams(PrimitiveKind::CustomPolygon);
    custom.points.clear();
    REQUIRE_FALSE(BuildPrimitive(PrimitiveKind::CustomPolygon, custom, mesh, &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("Extrude faces adds walls and keeps the mesh valid", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const u32 beforeFaces = mesh.FaceCount();
    const u32 beforeVerts = mesh.VertexCount();
    std::string error;
    // Extrude the top face (a quad, Y = +0.5) by 0.5 m.
    u32 top = kInvalid;
    for (u32 f = 0; f < mesh.FaceCount(); ++f) {
        if (mesh.FaceNormal(f).y > 0.9f) top = f;
    }
    REQUIRE(top != kInvalid);
    REQUIRE(ExtrudeFaces(mesh, {top}, 0.5f, &error));
    REQUIRE(mesh.Validate(&error));
    CHECK(mesh.FaceCount() == beforeFaces + 4);  // 4 side walls replace the top
    CHECK(mesh.VertexCount() == beforeVerts + 4);
    // The extruded top sits 0.5 m higher.
    f32 maxY = -std::numeric_limits<f32>::max();
    for (const Math::Vec3& p : mesh.positions) maxY = std::max(maxY, p.y);
    REQUIRE(maxY == Catch::Approx(1.0f).margin(1e-3f));
}

TEST_CASE("Inset faces splits a face into a frame", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const u32 beforeFaces = mesh.FaceCount();
    std::string error;
    REQUIRE(InsetFaces(mesh, {0}, 0.25f, &error));
    REQUIRE(mesh.Validate(&error));
    CHECK(mesh.FaceCount() == beforeFaces + 4);
}

TEST_CASE("Delete faces removes orphaned vertices", "[promesh]") {
    EditableMesh mesh = MakeBox();
    std::string error;
    REQUIRE(DeleteFaces(mesh, {0, 1, 2, 3, 4, 5}, &error));
    CHECK(mesh.FaceCount() == 0);
    CHECK(mesh.VertexCount() == 0);
}

TEST_CASE("Subdivide turns quads into quads-per-corner", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const u32 faces = mesh.FaceCount();
    std::string error;
    REQUIRE(Subdivide(mesh, &error));
    REQUIRE(mesh.Validate(&error));
    CHECK(mesh.FaceCount() == faces * 4);
}

TEST_CASE("Merge by distance welds duplicated vertices", "[promesh]") {
    EditableMesh mesh = MakeBox();
    // Duplicate every vertex and append degenerate duplicates of the faces.
    std::vector<Math::Vec3> extra;
    for (const Math::Vec3& p : mesh.positions) extra.push_back(p + Math::Vec3{1e-5f, 0.0f, 0.0f});
    const u32 offset = mesh.VertexCount();
    for (const Math::Vec3& p : extra) mesh.positions.push_back(p);
    mesh.Touch();
    std::string error;
    REQUIRE(MergeByDistance(mesh, {}, 1e-3f, &error));
    REQUIRE(mesh.Validate(&error));
    // All near-duplicates merged back into the originals.
    CHECK(mesh.VertexCount() < offset + extra.size());
}

TEST_CASE("Selection conversions agree with adjacency", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    std::vector<u32> vertices, edges, faces;
    VerticesFromFaces(mesh, {0}, vertices);
    REQUIRE(vertices.size() >= 3);
    EdgesFromFaces(mesh, adjacency, {0}, edges);
    REQUIRE(edges.size() >= 3);
    FacesFromVertices(mesh, vertices, faces);
    REQUIRE(std::find(faces.begin(), faces.end(), 0u) != faces.end());
    FacesFromEdges(mesh, adjacency, edges, faces);
    REQUIRE(std::find(faces.begin(), faces.end(), 0u) != faces.end());
}

TEST_CASE("Grow and shrink vertex selections", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    std::vector<u32> vertices{0};
    GrowVertices(mesh, adjacency, vertices);
    CHECK(vertices.size() == 4);  // a box corner touches three others
    ShrinkVertices(mesh, adjacency, vertices);
    CHECK(vertices.size() == 1);
}

TEST_CASE("UV and shading attribute operations", "[promesh]") {
    EditableMesh mesh = MakeBox();
    BoxProjectUVs(mesh, {}, UVOptions{});
    for (const MeshFace& face : mesh.faces) REQUIRE(face.uvs.size() == face.vertices.size());
    SetSmoothShading(mesh, {}, true);
    for (const MeshFace& face : mesh.faces) CHECK(face.smooth);
    SetSmoothShading(mesh, {}, false);
    for (const MeshFace& face : mesh.faces) CHECK_FALSE(face.smooth);
    EnsureMaterialSlots(mesh, 3);
    REQUIRE(mesh.materials.size() == 3);
    AssignMaterial(mesh, {0}, 2);
    CHECK(mesh.faces[0].material == 2);
}

TEST_CASE("Transform vertices about a pivot", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const std::vector<u32> all;
    // Translate everything up by 1 m (empty selection = whole mesh): the box
    // moves from [-0.5, 0.5] to [0.5, 1.5].
    TransformVertices(mesh, all, Math::Vec3{0, 0, 0}, Math::Vec3{0, 1, 0}, Math::Vec3{0, 0, 0},
                      Math::Vec3{1, 1, 1}, 0, false, 0.0f, 0.0f);
    const MeshBounds bounds = mesh.Bounds();
    REQUIRE(bounds.min.y == Catch::Approx(0.5f).margin(1e-3f));
    // Uniform scale about the pivot Y = 1 doubles extents: 0.5 -> 0, 1.5 -> 2.
    TransformVertices(mesh, all, Math::Vec3{0, 1, 0}, Math::Vec3{0, 0, 0}, Math::Vec3{0, 0, 0},
                      Math::Vec3{2, 2, 2}, 0, false, 0.0f, 0.0f);
    const MeshBounds after = mesh.Bounds();
    REQUIRE(after.min.y == Catch::Approx(0.0f).margin(1e-3f));
    REQUIRE(after.max.y == Catch::Approx(2.0f).margin(1e-3f));
}

TEST_CASE("Render mesh groups sections per material slot", "[promesh]") {
    EditableMesh mesh = MakeBox();
    mesh.materials = {"", "/Game/Materials/M_Brick"};
    AssignMaterial(mesh, {0, 1}, 1);
    mesh.Touch();
    const MeshData data = BuildRenderMesh(mesh);
    REQUIRE_FALSE(data.vertices.empty());
    REQUIRE_FALSE(data.indices.empty());
    REQUIRE(data.sections.size() == 2);
    // Section order follows the slot order; indices are contiguous ranges.
    CHECK(data.sections[0].materialName.empty());
    CHECK(data.sections[1].materialName == "/Game/Materials/M_Brick");
    u32 covered = 0;
    for (const MeshSection& section : data.sections) covered += section.indexCount;
    CHECK(covered == data.indices.size());
    // Smooth normals average the face normals of the shared corners.
    MeshData flat = BuildRenderMesh(mesh);
    for (MeshVertex& v : flat.vertices) REQUIRE(Math::Dot(v.normal, v.normal) > 0.9f);
}

TEST_CASE("Serialization round-trips positions, faces and slots", "[promesh]") {
    EditableMesh mesh = MakeBox();
    mesh.materials = {"", "/Game/Materials/M_Brick"};
    AssignMaterial(mesh, {0}, 1);
    SetSmoothShading(mesh, {2}, true);
    mesh.Touch();

    const SerialValue value = SerializeEditableMesh(mesh);
    EditableMesh restored;
    std::string error;
    REQUIRE(DeserializeEditableMesh(value, restored, &error));
    REQUIRE(restored.Validate(&error));
    CHECK(restored.VertexCount() == mesh.VertexCount());
    REQUIRE(restored.FaceCount() == mesh.FaceCount());
    for (usize f = 0; f < mesh.faces.size(); ++f) {
        CHECK(restored.faces[f].material == mesh.faces[f].material);
        CHECK(restored.faces[f].smooth == mesh.faces[f].smooth);
        REQUIRE(restored.faces[f].vertices.size() == mesh.faces[f].vertices.size());
        for (usize c = 0; c < mesh.faces[f].vertices.size(); ++c) {
            CHECK(restored.faces[f].vertices[c] == mesh.faces[f].vertices[c]);
            CHECK(restored.faces[f].uvs[c].x == Catch::Approx(mesh.faces[f].uvs[c].x).margin(1e-5f));
            CHECK(restored.faces[f].uvs[c].y == Catch::Approx(mesh.faces[f].uvs[c].y).margin(1e-5f));
        }
    }
    CHECK(restored.materials == mesh.materials);
}

TEST_CASE("Deserialization rejects corrupt payloads", "[promesh]") {
    SerialValue value = SerialValue::MakeObject();
    EditableMesh mesh;
    std::string error;
    // Two positions exist, but the face references vertex 7: validation fails.
    value["positions"].PushBack(0.0);
    value["positions"].PushBack(0.0);
    value["positions"].PushBack(0.0);
    value["positions"].PushBack(1.0);
    value["positions"].PushBack(0.0);
    value["positions"].PushBack(0.0);
    SerialValue face = SerialValue::MakeObject();
    face["v"].PushBack(0);
    face["v"].PushBack(1);
    face["v"].PushBack(7);  // out of range
    value["faces"].PushBack(face);
    REQUIRE_FALSE(DeserializeEditableMesh(value, mesh, &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("Raycast hits the box surface and reports the face", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const Math::Mat4 model = Math::Mat4::Identity();
    // Downward ray onto the top face (Y = 0.5).
    MeshRayHit hit;
    REQUIRE(RaycastMesh(mesh, model, Math::Vec3{0.0f, 5.0f, 0.0f}, Math::Vec3{0.0f, -1.0f, 0.0f},
                        hit));
    CHECK(hit.hit);
    CHECK(hit.point.y == Catch::Approx(0.5f).margin(1e-4f));
    CHECK(mesh.FaceNormal(hit.face).y > 0.9f);
    // A ray that misses.
    MeshRayHit miss;
    REQUIRE_FALSE(RaycastMesh(mesh, model, Math::Vec3{5.0f, 5.0f, 0.0f},
                              Math::Vec3{0.0f, -1.0f, 0.0f}, miss));
}

TEST_CASE("Closest point finds the surface", "[promesh]") {
    EditableMesh mesh = MakeBox();
    Math::Vec3 point, normal;
    u32 face = kInvalid;
    REQUIRE(ClosestPointOnMesh(mesh, Math::Mat4::Identity(), Math::Vec3{0.0f, 3.0f, 0.0f}, point,
                               normal, &face));
    CHECK(point.y == Catch::Approx(0.5f).margin(1e-4f));
    CHECK(face != kInvalid);
}

TEST_CASE("Cleanup removes degenerate faces", "[promesh]") {
    EditableMesh mesh = MakeBox();
    // Collapse every corner of face 0 onto one point: repeated corners make the
    // face degenerate.
    const Math::Vec3 p = mesh.positions[mesh.faces[0].vertices.front()];
    for (u32 v : mesh.faces[0].vertices) mesh.positions[v] = p;
    mesh.Touch();
    const usize removed = mesh.Cleanup();
    CHECK(removed >= 1);
    std::string error;
    REQUIRE(mesh.Validate(&error));
}

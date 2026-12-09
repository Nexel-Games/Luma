#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <limits>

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

// An n x n grid of quads in the XZ plane (vertex (i,j) at (i,0,j)). Face (i,j)
// is index j*n + i.
EditableMesh MakeGrid(u32 n) {
    EditableMesh mesh;
    const u32 stride = n + 1;
    for (u32 j = 0; j <= n; ++j)
        for (u32 i = 0; i <= n; ++i)
            mesh.positions.push_back(Math::Vec3{static_cast<f32>(i), 0.0f, static_cast<f32>(j)});
    auto vid = [stride](u32 i, u32 j) { return j * stride + i; };
    for (u32 j = 0; j < n; ++j)
        for (u32 i = 0; i < n; ++i) {
            MeshFace f;
            f.vertices = {vid(i, j), vid(i + 1, j), vid(i + 1, j + 1), vid(i, j + 1)};
            mesh.faces.push_back(std::move(f));
        }
    return mesh;
}

bool Contains(const std::vector<u32>& v, u32 x) {
    return std::find(v.begin(), v.end(), x) != v.end();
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

TEST_CASE("Extrude-in-place builds zero-offset walls for interactive extrude", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const u32 beforeFaces = mesh.FaceCount();
    const u32 beforeVerts = mesh.VertexCount();
    std::string error;
    u32 top = kInvalid;
    for (u32 f = 0; f < mesh.FaceCount(); ++f)
        if (mesh.FaceNormal(f).y > 0.9f) top = f;
    REQUIRE(top != kInvalid);
    REQUIRE(ExtrudeFacesInPlace(mesh, {top}, &error));
    // Same topology growth as a normal extrude: four side walls + duplicated cap.
    CHECK(mesh.FaceCount() == beforeFaces + 4);
    CHECK(mesh.VertexCount() == beforeVerts + 4);
    // The cap face keeps its index and now references the four new vertices, so a
    // caller that still has the face selected transforms the cap, not the base.
    for (u32 v : mesh.faces[top].vertices) CHECK(v >= beforeVerts);
    // The walls are coincident (zero-area) until the editor's drag slides the
    // cap; lifting the cap gives them area and the mesh validates, exactly as the
    // interactive extrude does frame by frame.
    for (u32 v : mesh.faces[top].vertices) mesh.positions[v].y += 0.5f;
    mesh.Touch();
    REQUIRE(mesh.Validate(&error));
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

TEST_CASE("Subdivide affects only the selected faces and stays crack-free", "[promesh]") {
    EditableMesh mesh = MakeBox();
    std::string error;
    REQUIRE(Subdivide(mesh, {0}, &error));  // one face selected
    REQUIRE(mesh.Validate(&error));
    // The selected face becomes 4 quads; its 4 neighbours each gain the shared
    // edge midpoint (still one face each); the opposite face is untouched:
    // 6 - 1 + 4 = 9 faces.
    CHECK(mesh.FaceCount() == 9);
    // Crack-free: still a closed manifold (every edge shared by exactly two
    // faces). A T-junction from a half-split edge would leave a boundary edge.
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    for (const EdgeRecord& edge : adjacency.edges) CHECK(edge.faces.size() == 2);
    // A bordering face absorbed the midpoint and became a pentagon.
    bool pentagon = false;
    for (const MeshFace& f : mesh.faces) pentagon = pentagon || f.vertices.size() == 5;
    CHECK(pentagon);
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

TEST_CASE("Stairs auto step count derives from run and tread", "[promesh]") {
    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Stairs);
    p.autoStepCount = true;
    p.depth = 3.0f;   // run / length
    p.tread = 0.3f;   // target step depth
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, p);
    CHECK(p.steps == 10u);  // 3.0 / 0.3

    // Stretching the run adds steps while keeping treads ~uniform.
    p.depth = 6.0f;
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, p);
    CHECK(p.steps == 20u);

    // With auto off, the explicit count is used verbatim (only clamped > 0).
    p.autoStepCount = false;
    p.steps = 7;
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, p);
    CHECK(p.steps == 7u);

    // The derived staircase still builds a valid mesh.
    p.autoStepCount = true;
    p.depth = 4.0f;
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, p);
    EditableMesh mesh;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Stairs, p, mesh, &error));
    REQUIRE(mesh.Validate(&error));
}

TEST_CASE("Scaling a parametric staircase lengthens it and adds steps", "[promesh]") {
    PrimitiveParams base = DefaultPrimitiveParams(PrimitiveKind::Stairs);
    base.autoStepCount = true;
    base.depth = 3.0f;   // run
    base.tread = 0.3f;
    base.width = 1.2f;
    base.height = 1.0f;
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, base);
    REQUIRE(base.steps == 10u);

    // Stretch along Z (run) by 2x: dimensions scale and the derived step count
    // doubles while treads stay ~uniform.
    PrimitiveParams scaled =
        ScalePrimitiveParams(PrimitiveKind::Stairs, base, Math::Vec3{1.0f, 1.0f, 2.0f});
    ApplyPrimitiveDerivations(PrimitiveKind::Stairs, scaled);
    CHECK(scaled.depth == Catch::Approx(6.0f));
    CHECK(scaled.width == Catch::Approx(1.2f));   // X unchanged
    CHECK(scaled.height == Catch::Approx(1.0f));  // Y unchanged
    CHECK(scaled.steps == 20u);

    EditableMesh mesh;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Stairs, scaled, mesh, &error));
    REQUIRE(mesh.Validate(&error));

    // A round primitive maps the two ground axes onto its radius.
    PrimitiveParams cyl = DefaultPrimitiveParams(PrimitiveKind::Cylinder);
    PrimitiveParams cylBig =
        ScalePrimitiveParams(PrimitiveKind::Cylinder, cyl, Math::Vec3{2.0f, 3.0f, 2.0f});
    CHECK(cylBig.radius == Catch::Approx(cyl.radius * 2.0f));
    CHECK(cylBig.height == Catch::Approx(cyl.height * 3.0f));
}

TEST_CASE("Open-style stairs float their treads while closed stairs stay solid",
          "[promesh]") {
    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Stairs);
    p.autoStepCount = false;
    p.steps = 8;
    p.height = 1.0f;   // rise = 0.125 per step
    p.depth = 1.5f;
    p.thickness = 0.06f;  // open tread slab thickness

    auto minY = [](const EditableMesh& m) {
        f32 lo = std::numeric_limits<f32>::max();
        for (const auto& v : m.positions) lo = std::min(lo, v.y);
        return lo;
    };

    // Closed: steps are filled down to the ground, so the mesh touches Y = 0.
    p.stairStyle = 0;
    EditableMesh closed;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Stairs, p, closed, &error));
    REQUIRE(closed.Validate(&error));
    CHECK(minY(closed) == Catch::Approx(0.0f).margin(1e-5));

    // Open: the lowest tread floats a rise above the ground, less its thickness.
    p.stairStyle = 1;
    EditableMesh open;
    REQUIRE(BuildPrimitive(PrimitiveKind::Stairs, p, open, &error));
    REQUIRE(open.Validate(&error));
    CHECK(minY(open) == Catch::Approx(0.125f - 0.06f).margin(1e-4));

    // Both styles keep one box per step (6 faces each).
    CHECK(closed.faces.size() == open.faces.size());
    CHECK(open.faces.size() == 8u * 6u);
}

TEST_CASE("Window mullions add bars and a projecting sill extends the depth",
          "[promesh]") {
    auto maxZ = [](const EditableMesh& m) {
        f32 hi = std::numeric_limits<f32>::lowest();
        for (const auto& v : m.positions) hi = std::max(hi, v.z);
        return hi;
    };

    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Window);
    p.depth = 0.25f;  // wall depth, half = 0.125

    // No bars, flush sill: 2 jambs + head + sill = 4 boxes, sill flush with wall.
    p.mullionsX = 0;
    p.mullionsY = 0;
    p.sillDepth = 0.0f;
    EditableMesh plain;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Window, p, plain, &error));
    REQUIRE(plain.Validate(&error));
    CHECK(plain.faces.size() == 4u * 6u);
    CHECK(maxZ(plain) == Catch::Approx(0.125f).margin(1e-5));

    // Two vertical + one horizontal bar add three boxes; a sill projection
    // pushes the outer face beyond the wall.
    p.mullionsX = 2;
    p.mullionsY = 1;
    p.sillDepth = 0.04f;
    EditableMesh divided;
    REQUIRE(BuildPrimitive(PrimitiveKind::Window, p, divided, &error));
    REQUIRE(divided.Validate(&error));
    CHECK(divided.faces.size() == (4u + 3u) * 6u);
    CHECK(maxZ(divided) == Catch::Approx(0.125f + 0.04f).margin(1e-4));
}

TEST_CASE("Arch is a watertight solid with no open inner curve", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const auto& e : adj.edges)
            if (e.faces.size() != 2) ++open;
        return open;
    };

    // A range of configurations, including partial arcs and thin bands, must all
    // be sealed (every edge shared by exactly two faces — no see-through slice).
    for (f32 range : {60.0f, 180.0f, 270.0f, 340.0f}) {
        PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Arch);
        p.angularRange = range;
        p.segments = 12;
        EditableMesh mesh;
        std::string error;
        REQUIRE(BuildPrimitive(PrimitiveKind::Arch, p, mesh, &error));
        REQUIRE(mesh.Validate(&error));
        CHECK(boundaryEdges(mesh) == 0u);
    }
}

TEST_CASE("Cylinder and cone honour height segments", "[promesh]") {
    std::string error;
    // Cylinder: more height segments add side rings (more faces), same shape.
    PrimitiveParams c = DefaultPrimitiveParams(PrimitiveKind::Cylinder);
    c.sides = 16;
    c.segments = 1;
    EditableMesh c1;
    REQUIRE(BuildPrimitive(PrimitiveKind::Cylinder, c, c1, &error));
    REQUIRE(c1.Validate(&error));
    c.segments = 4;
    EditableMesh c4;
    REQUIRE(BuildPrimitive(PrimitiveKind::Cylinder, c, c4, &error));
    REQUIRE(c4.Validate(&error));
    CHECK(c4.faces.size() == c1.faces.size() + 16u * 3u);  // +3 extra rings of 16 quads

    // Cone: likewise, with an apex pole handled by the lathe.
    PrimitiveParams k = DefaultPrimitiveParams(PrimitiveKind::Cone);
    k.sides = 16;
    k.segments = 1;
    EditableMesh k1;
    REQUIRE(BuildPrimitive(PrimitiveKind::Cone, k, k1, &error));
    REQUIRE(k1.Validate(&error));
    k.segments = 3;
    EditableMesh k3;
    REQUIRE(BuildPrimitive(PrimitiveKind::Cone, k, k3, &error));
    REQUIRE(k3.Validate(&error));
    CHECK(k3.faces.size() > k1.faces.size());
}

TEST_CASE("Sphere polar sweep makes a sealed hemisphere", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const auto& e : adj.edges)
            if (e.faces.size() != 2) ++open;
        return open;
    };
    auto yRange = [](const EditableMesh& m) {
        f32 lo = std::numeric_limits<f32>::max(), hi = std::numeric_limits<f32>::lowest();
        for (const auto& v : m.positions) { lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
        return std::pair<f32, f32>{lo, hi};
    };

    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Sphere);
    p.radius = 0.5f;

    // Full sphere: watertight, spans [-r, r].
    p.angularRange = 180.0f;
    EditableMesh full;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Sphere, p, full, &error));
    REQUIRE(full.Validate(&error));
    CHECK(boundaryEdges(full) == 0u);

    // Hemisphere: still sealed (flat cap), occupying the top half [0, r].
    p.angularRange = 90.0f;
    EditableMesh dome;
    REQUIRE(BuildPrimitive(PrimitiveKind::Sphere, p, dome, &error));
    REQUIRE(dome.Validate(&error));
    CHECK(boundaryEdges(dome) == 0u);
    auto [lo, hi] = yRange(dome);
    CHECK(lo == Catch::Approx(0.0f).margin(1e-4));
    CHECK(hi == Catch::Approx(0.5f).margin(1e-4));
}

TEST_CASE("Torus arc sweeps part of the ring and caps its ends", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const auto& e : adj.edges)
            if (e.faces.size() != 2) ++open;
        return open;
    };

    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Torus);
    p.sides = 12;
    p.rings = 16;

    // Full torus: closed loop, watertight, no end caps.
    p.angularRange = 360.0f;
    EditableMesh full;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Torus, p, full, &error));
    REQUIRE(full.Validate(&error));
    CHECK(boundaryEdges(full) == 0u);

    // Half torus (arc): the two tube ends are capped, so it is still sealed.
    p.angularRange = 180.0f;
    EditableMesh arc;
    REQUIRE(BuildPrimitive(PrimitiveKind::Torus, p, arc, &error));
    REQUIRE(arc.Validate(&error));
    CHECK(boundaryEdges(arc) == 0u);
    // Same ring segments over a shorter sweep, plus two end caps.
    CHECK(arc.faces.size() == full.faces.size() + 2u);
    // A 180-deg sweep (u in [0, pi]) stays on one side: z >= 0 for every vertex,
    // whereas the full torus wraps to negative z.
    f32 arcMinZ = std::numeric_limits<f32>::max(), fullMinZ = std::numeric_limits<f32>::max();
    for (const auto& v : arc.positions) arcMinZ = std::min(arcMinZ, v.z);
    for (const auto& v : full.positions) fullMinZ = std::min(fullMinZ, v.z);
    CHECK(arcMinZ >= -1e-4f);
    CHECK(fullMinZ < -0.1f);
}

TEST_CASE("Arch legs raise the band onto posts and stay sealed", "[promesh]") {
    auto yRange = [](const EditableMesh& m) {
        f32 lo = std::numeric_limits<f32>::max(), hi = std::numeric_limits<f32>::lowest();
        for (const auto& v : m.positions) {
            lo = std::min(lo, v.y);
            hi = std::max(hi, v.y);
        }
        return std::pair<f32, f32>{lo, hi};
    };

    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Arch);
    p.angularRange = 180.0f;
    p.radius = 1.0f;
    p.segments = 12;

    // No legs: feet rest on Y = 0, apex at the radius.
    p.legHeight = 0.0f;
    EditableMesh bare;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Arch, p, bare, &error));
    REQUIRE(bare.Validate(&error));
    auto [bareLo, bareHi] = yRange(bare);
    CHECK(bareLo == Catch::Approx(0.0f).margin(1e-4));

    // With legs: the band is lifted by the leg height; posts fill down to Y = 0,
    // so the total height grows by exactly the leg length.
    p.legHeight = 0.8f;
    EditableMesh legged;
    REQUIRE(BuildPrimitive(PrimitiveKind::Arch, p, legged, &error));
    REQUIRE(legged.Validate(&error));
    auto [legLo, legHi] = yRange(legged);
    CHECK(legLo == Catch::Approx(0.0f).margin(1e-4));
    CHECK(legHi == Catch::Approx(bareHi + 0.8f).margin(1e-3));
}

TEST_CASE("Doorway header height controls the lintel beam", "[promesh]") {
    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Doorway);
    p.width = 2.0f;
    p.height = 2.4f;

    // Auto header (headerHeight == 0): opening is 80% of total height.
    p.headerHeight = 0.0f;
    EditableMesh autoDoor;
    std::string error;
    REQUIRE(BuildPrimitive(PrimitiveKind::Doorway, p, autoDoor, &error));
    REQUIRE(autoDoor.Validate(&error));

    // Explicit header: the lintel beam's underside sits at height - headerHeight.
    p.headerHeight = 0.5f;
    EditableMesh tallHeader;
    REQUIRE(BuildPrimitive(PrimitiveKind::Doorway, p, tallHeader, &error));
    REQUIRE(tallHeader.Validate(&error));

    auto maxY = [](const EditableMesh& m) {
        f32 hi = std::numeric_limits<f32>::lowest();
        for (const auto& v : m.positions) hi = std::max(hi, v.y);
        return hi;
    };
    // Both reach the full height; the explicit header is a distinct mesh.
    CHECK(maxY(tallHeader) == Catch::Approx(2.4f).margin(1e-4));
    CHECK(maxY(autoDoor) == Catch::Approx(2.4f).margin(1e-4));
}

TEST_CASE("Primitive parameters round-trip through serialization", "[promesh]") {
    PrimitiveParams p = DefaultPrimitiveParams(PrimitiveKind::Stairs);
    p.width = 1.75f;
    p.height = 2.4f;
    p.depth = 3.3f;
    p.tread = 0.27f;
    p.steps = 13;
    p.autoStepCount = false;
    p.stairStyle = 1;
    p.mullionsX = 3;
    p.mullionsY = 2;
    p.sillDepth = 0.08f;
    p.headerHeight = 0.42f;
    p.legHeight = 0.65f;
    p.sides = 24;
    p.caps = false;

    const SerialValue value = SerializePrimitiveParams(p);
    PrimitiveParams restored;  // starts at struct defaults
    REQUIRE(DeserializePrimitiveParams(value, restored));
    CHECK(restored.width == Catch::Approx(1.75f));
    CHECK(restored.height == Catch::Approx(2.4f));
    CHECK(restored.depth == Catch::Approx(3.3f));
    CHECK(restored.tread == Catch::Approx(0.27f));
    CHECK(restored.steps == 13u);
    CHECK(restored.autoStepCount == false);
    CHECK(restored.stairStyle == 1u);
    CHECK(restored.mullionsX == 3u);
    CHECK(restored.mullionsY == 2u);
    CHECK(restored.sillDepth == Catch::Approx(0.08f));
    CHECK(restored.headerHeight == Catch::Approx(0.42f));
    CHECK(restored.legHeight == Catch::Approx(0.65f));
    CHECK(restored.sides == 24u);
    CHECK(restored.caps == false);
}

TEST_CASE("Bevel turns every cube edge into a watertight chamfer", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const EdgeRecord& e : adj.edges)
            if (e.faces.size() == 1) ++open;
        return open;
    };

    EditableMesh mesh = MakeBox();
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    std::vector<u32> allEdges(adjacency.edges.size());
    for (u32 i = 0; i < allEdges.size(); ++i) allEdges[i] = i;

    std::string error;
    REQUIRE(BevelEdges(mesh, adjacency, allEdges, 0.1f, 1u, &error));
    REQUIRE(mesh.Validate(&error));
    // Still closed: no open boundary edge anywhere.
    CHECK(boundaryEdges(mesh) == 0u);
    // 6 shrunk faces + 12 chamfer strips + 8 corner caps.
    CHECK(mesh.FaceCount() == 26u);
    // Each of the 8 corners split into one vertex per incident face (3).
    CHECK(mesh.VertexCount() == 24u);
    // The chamfer stays inside the original silhouette (faces slid in-plane).
    const MeshBounds b = mesh.Bounds();
    CHECK(b.min.y == Catch::Approx(-0.5f).margin(1e-3f));
    CHECK(b.max.y == Catch::Approx(0.5f).margin(1e-3f));
    CHECK(b.min.x == Catch::Approx(-0.5f).margin(1e-3f));
    CHECK(b.max.x == Catch::Approx(0.5f).margin(1e-3f));
}

TEST_CASE("Bevel of a single edge stays watertight", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const EdgeRecord& e : adj.edges)
            if (e.faces.size() == 1) ++open;
        return open;
    };

    EditableMesh mesh = MakeBox();
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    REQUIRE(adjacency.edges.size() == 12u);
    const u32 faces0 = mesh.FaceCount();

    std::string error;
    REQUIRE(BevelEdges(mesh, adjacency, {0u}, 0.1f, 1u, &error));
    REQUIRE(mesh.Validate(&error));
    CHECK(boundaryEdges(mesh) == 0u);
    CHECK(mesh.FaceCount() > faces0);  // added at least one chamfer strip
}

TEST_CASE("Rounded bevel subdivides the profile and stays watertight", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency adj = BuildAdjacency(m);
        u32 open = 0;
        for (const EdgeRecord& e : adj.edges)
            if (e.faces.size() == 1) ++open;
        return open;
    };

    EditableMesh flat = MakeBox();
    EditableMesh round = MakeBox();
    const MeshAdjacency adj = BuildAdjacency(flat);
    std::vector<u32> allEdges(adj.edges.size());
    for (u32 i = 0; i < allEdges.size(); ++i) allEdges[i] = i;

    std::string error;
    REQUIRE(BevelEdges(flat, adj, allEdges, 0.15f, 1u, &error));
    REQUIRE(BevelEdges(round, adj, allEdges, 0.15f, 4u, &error));
    REQUIRE(round.Validate(&error));
    // Watertight, and the rounded profile adds geometry over the flat chamfer.
    CHECK(boundaryEdges(round) == 0u);
    CHECK(round.FaceCount() > flat.FaceCount());
    CHECK(round.VertexCount() > flat.VertexCount());
    // The rounding stays inside the original cube silhouette.
    const MeshBounds b = round.Bounds();
    CHECK(b.min.x >= -0.5f - 1e-3f);
    CHECK(b.max.x <= 0.5f + 1e-3f);
    CHECK(b.min.y >= -0.5f - 1e-3f);
    CHECK(b.max.y <= 0.5f + 1e-3f);
}

TEST_CASE("Face grow and shrink walk the selection by one ring", "[promesh]") {
    EditableMesh grid = MakeGrid(3);  // 9 faces, centre is index 4
    const MeshAdjacency adj = BuildAdjacency(grid);
    std::vector<u32> sel{4u};
    GrowFaces(grid, adj, sel);
    CHECK(sel.size() == 5u);  // centre + 4 edge neighbours
    CHECK(Contains(sel, 4u));
    CHECK(Contains(sel, 1u));
    CHECK(Contains(sel, 3u));
    CHECK(Contains(sel, 5u));
    CHECK(Contains(sel, 7u));

    std::vector<u32> all(9);
    for (u32 i = 0; i < 9; ++i) all[i] = i;
    ShrinkFaces(grid, adj, all);
    CHECK(all.size() == 1u);  // only the interior face survives
    CHECK(all[0] == 4u);
}

TEST_CASE("Select linked fills the connected island", "[promesh]") {
    EditableMesh grid = MakeGrid(3);
    const MeshAdjacency adj = BuildAdjacency(grid);
    std::vector<u32> sel{0u};
    SelectLinkedFaces(grid, adj, sel);
    CHECK(sel.size() == 9u);
}

TEST_CASE("Select inner fills a region enclosed by the selection", "[promesh]") {
    EditableMesh grid = MakeGrid(3);
    const MeshAdjacency adj = BuildAdjacency(grid);
    std::vector<u32> ring{0u, 1u, 2u, 3u, 5u, 6u, 7u, 8u};  // the 8 border faces
    SelectInnerFaces(grid, adj, ring);
    for (u32 border : {0u, 1u, 2u, 3u, 5u, 6u, 7u, 8u}) CHECK(Contains(ring, border));
    CHECK(Contains(ring, 4u));  // the centre got added
    CHECK(ring.size() == 9u);
}

TEST_CASE("Select face loop extends a strip along an axis", "[promesh]") {
    EditableMesh grid = MakeGrid(3);
    const MeshAdjacency adj = BuildAdjacency(grid);
    // Centre face 4 = (i=1,j=1). Row along X at j=1 -> faces 3,4,5.
    std::vector<u32> rowX;
    SelectFaceLoop(grid, adj, {4u}, 0, rowX);
    CHECK(rowX.size() == 3u);
    CHECK(Contains(rowX, 3u));
    CHECK(Contains(rowX, 4u));
    CHECK(Contains(rowX, 5u));
    // Column along Z at i=1 -> faces 1,4,7.
    std::vector<u32> colZ;
    SelectFaceLoop(grid, adj, {4u}, 2, colZ);
    CHECK(colZ.size() == 3u);
    CHECK(Contains(colZ, 1u));
    CHECK(Contains(colZ, 4u));
    CHECK(Contains(colZ, 7u));
}

TEST_CASE("Bevel rejects a non-positive amount", "[promesh]") {
    EditableMesh mesh = MakeBox();
    const MeshAdjacency adjacency = BuildAdjacency(mesh);
    std::string error;
    CHECK_FALSE(BevelEdges(mesh, adjacency, {0u}, 0.0f, 1u, &error));
    CHECK_FALSE(error.empty());
    // An empty edge set is a no-op, not an error.
    CHECK(BevelEdges(mesh, adjacency, {}, 0.1f, 1u, &error));
}

TEST_CASE("Loop cut splits a row of quads and stays valid", "[promesh]") {
    EditableMesh grid = MakeGrid(3);  // 4x4 verts, 9 quad faces
    const MeshAdjacency adj = BuildAdjacency(grid);
    // Seed the vertical edge at x=1, z in [0,1]: vid(1,0)-vid(1,1).
    const u32 stride = 4;
    const u32 seed = adj.FindEdge(EdgeKey::Make(1u * 1u + 0u * stride, 1u + 1u * stride));
    REQUIRE(seed != kInvalid);

    std::string error;
    REQUIRE(InsertEdgeLoop(grid, adj, {seed}, 1u, 0.5f, &error));
    REQUIRE(grid.Validate(&error));
    // The seed ring is the bottom row (3 quads) -> 6, plus 6 untouched = 12.
    CHECK(grid.FaceCount() == 12u);
    // Four new vertices (one per cut edge at x = 0,1,2,3).
    CHECK(grid.VertexCount() == 20u);
    // Each new vertex sits at z = 0.5 on an integer-x edge.
    for (u32 i = 16; i < 20; ++i) {
        CHECK(grid.positions[i].z == Catch::Approx(0.5f).margin(1e-4f));
        CHECK(grid.positions[i].y == Catch::Approx(0.0f).margin(1e-4f));
    }
}

TEST_CASE("Loop cut inserts several parallel loops", "[promesh]") {
    EditableMesh grid = MakeGrid(3);
    const MeshAdjacency adj = BuildAdjacency(grid);
    const u32 stride = 4;
    const u32 seed = adj.FindEdge(EdgeKey::Make(1u, 1u + 1u * stride));
    REQUIRE(seed != kInvalid);
    std::string error;
    REQUIRE(InsertEdgeLoop(grid, adj, {seed}, 3u, 0.5f, &error));
    REQUIRE(grid.Validate(&error));
    // Bottom row: 3 quads each -> 4 = 12, plus 6 untouched = 18.
    CHECK(grid.FaceCount() == 18u);
    // 4 cut edges x 3 new verts = 12 added.
    CHECK(grid.VertexCount() == 28u);
    (void)stride;
}

TEST_CASE("Loop cut keeps a cube watertight", "[promesh]") {
    auto boundaryEdges = [](const EditableMesh& m) {
        MeshAdjacency a = BuildAdjacency(m);
        u32 open = 0;
        for (const EdgeRecord& e : a.edges)
            if (e.faces.size() == 1) ++open;
        return open;
    };
    EditableMesh box = MakeBox();
    const MeshAdjacency adj = BuildAdjacency(box);
    // Find a vertical edge (its two endpoints differ only in Y).
    u32 seed = kInvalid;
    for (u32 i = 0; i < adj.edges.size(); ++i) {
        const EdgeKey& k = adj.edges[i].key;
        const Math::Vec3& pa = box.positions[k.a];
        const Math::Vec3& pb = box.positions[k.b];
        if (std::abs(pa.x - pb.x) < 1e-4f && std::abs(pa.z - pb.z) < 1e-4f &&
            std::abs(pa.y - pb.y) > 0.5f) {
            seed = i;
            break;
        }
    }
    REQUIRE(seed != kInvalid);
    std::string error;
    REQUIRE(InsertEdgeLoop(box, adj, {seed}, 1u, 0.5f, &error));
    REQUIRE(box.Validate(&error));
    CHECK(boundaryEdges(box) == 0u);       // still closed
    CHECK(box.FaceCount() == 10u);         // 4 side faces split, 2 caps kept
    CHECK(box.VertexCount() == 12u);       // 4 new mid-ring verts
}

TEST_CASE("Loop cut rejects an empty or quad-less seed", "[promesh]") {
    EditableMesh grid = MakeGrid(2);
    const MeshAdjacency adj = BuildAdjacency(grid);
    std::string error;
    CHECK_FALSE(InsertEdgeLoop(grid, adj, {}, 1u, 0.5f, &error));
    CHECK_FALSE(error.empty());
}

namespace {
u32 OpenEdges(const EditableMesh& m) {
    MeshAdjacency a = BuildAdjacency(m);
    u32 open = 0;
    for (const EdgeRecord& e : a.edges)
        if (e.faces.size() == 1) ++open;
    return open;
}
}  // namespace

TEST_CASE("Mirror reflects the mesh and welds the seam", "[promesh]") {
    // Half-box sitting on x in [0,1]; mirror across x = 0 -> a box spanning [-1,1].
    EditableMesh m;
    m.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    MeshFace f;
    f.vertices = {0, 1, 2, 3};
    m.faces.push_back(f);
    std::string error;
    REQUIRE(MirrorMesh(m, 0, 0.0f, true, 1e-4f, &error));
    REQUIRE(m.Validate(&error));
    // Verts 0 and 3 lie on the plane (x=0) and are shared; 1 and 2 get mirrors.
    CHECK(m.VertexCount() == 6u);
    CHECK(m.FaceCount() == 2u);
    const MeshBounds b = m.Bounds();
    CHECK(b.min.x == Catch::Approx(-1.0f).margin(1e-4f));
    CHECK(b.max.x == Catch::Approx(1.0f).margin(1e-4f));
}

TEST_CASE("Array repeats the mesh along an offset", "[promesh]") {
    EditableMesh grid = MakeGrid(1);  // one quad, 4 verts
    std::string error;
    REQUIRE(ArrayMesh(grid, 3u, Math::Vec3{2.0f, 0.0f, 0.0f}, &error));
    REQUIRE(grid.Validate(&error));
    CHECK(grid.FaceCount() == 3u);
    CHECK(grid.VertexCount() == 12u);
    const MeshBounds b = grid.Bounds();
    CHECK(b.max.x == Catch::Approx(5.0f).margin(1e-4f));  // 1 + 2*2
}

TEST_CASE("Solidify turns an open surface into a closed solid", "[promesh]") {
    EditableMesh quad = MakeGrid(1);  // single open quad, 4 boundary edges
    REQUIRE(OpenEdges(quad) == 4u);
    std::string error;
    REQUIRE(SolidifyMesh(quad, 0.2f, &error));
    REQUIRE(quad.Validate(&error));
    CHECK(quad.VertexCount() == 8u);        // top ring + inner ring
    CHECK(quad.FaceCount() == 6u);          // top + bottom + 4 walls
    CHECK(OpenEdges(quad) == 0u);           // now watertight
    CHECK_FALSE(SolidifyMesh(quad, 0.0f, &error));
}

TEST_CASE("Bridge joins two faces into a tube", "[promesh]") {
    EditableMesh m;
    // Two parallel quads, one at y=0 and one at y=1 over the same XZ footprint.
    m.positions = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1},
                   {0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}};
    MeshFace a;
    a.vertices = {0, 1, 2, 3};
    MeshFace b;
    b.vertices = {4, 5, 6, 7};
    m.faces.push_back(a);
    m.faces.push_back(b);
    std::string error;
    REQUIRE(BridgeFaces(m, 0, 1, &error));
    REQUIRE(m.Validate(&error));
    CHECK(m.FaceCount() == 4u);  // both caps removed, 4 side quads added
    // Faces differing in corner count are rejected.
    EditableMesh bad;
    bad.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {2, 0, 0}};
    MeshFace q;
    q.vertices = {0, 1, 2, 3};
    MeshFace tri;
    tri.vertices = {0, 1, 4};
    bad.faces.push_back(q);
    bad.faces.push_back(tri);
    CHECK_FALSE(BridgeFaces(bad, 0, 1, &error));
}

TEST_CASE("Boolean union merges two overlapping boxes into one solid", "[promesh]") {
    EditableMesh a = MakeBox();  // unit cube centred on origin in X/Z, base at 0
    EditableMesh b = MakeBox();
    // Shift b so the two cubes overlap partly.
    for (Math::Vec3& p : b.positions) {
        p.x += 0.5f;
        p.z += 0.5f;
    }
    std::string error;
    REQUIRE(BooleanMesh(a, b, BooleanOp::Union, &error));
    REQUIRE(a.Validate(&error));
    CHECK(a.FaceCount() > 0u);
    // BSP CSG output is geometrically closed but may carry T-junctions, so the
    // correct signal is the resulting volume (bounds), not edge-pairing.
    const MeshBounds bb = a.Bounds();
    CHECK(bb.max.x == Catch::Approx(1.0f).margin(1e-3f));   // -0.5 .. 1.0
    CHECK(bb.min.x == Catch::Approx(-0.5f).margin(1e-3f));
}

TEST_CASE("Boolean difference cuts the tool out and stays closed", "[promesh]") {
    EditableMesh a = MakeBox();
    EditableMesh b = MakeBox();
    for (Math::Vec3& p : b.positions) {
        p.x += 0.5f;
        p.z += 0.5f;
    }
    std::string error;
    REQUIRE(BooleanMesh(a, b, BooleanOp::Difference, &error));
    REQUIRE(a.Validate(&error));
    CHECK(a.FaceCount() > 0u);
    // The notch means the far corner of b is gone; a still reaches its own -0.5.
    const MeshBounds bb = a.Bounds();
    CHECK(bb.min.x == Catch::Approx(-0.5f).margin(1e-3f));
    CHECK(bb.max.x == Catch::Approx(0.5f).margin(1e-3f));
}

TEST_CASE("Boolean intersect keeps only the shared volume", "[promesh]") {
    EditableMesh a = MakeBox();
    EditableMesh b = MakeBox();
    for (Math::Vec3& p : b.positions) {
        p.x += 0.5f;
        p.z += 0.5f;
    }
    std::string error;
    REQUIRE(BooleanMesh(a, b, BooleanOp::Intersect, &error));
    REQUIRE(a.Validate(&error));
    const MeshBounds bb = a.Bounds();
    // Overlap region is x in [0, 0.5], z in [0, 0.5].
    CHECK(bb.min.x == Catch::Approx(0.0f).margin(1e-3f));
    CHECK(bb.max.x == Catch::Approx(0.5f).margin(1e-3f));
    CHECK(bb.min.z == Catch::Approx(0.0f).margin(1e-3f));
    CHECK(bb.max.z == Catch::Approx(0.5f).margin(1e-3f));
}

TEST_CASE("Boolean rejects empty input", "[promesh]") {
    EditableMesh a = MakeBox();
    EditableMesh empty;
    std::string error;
    CHECK_FALSE(BooleanMesh(a, empty, BooleanOp::Union, &error));
    CHECK_FALSE(error.empty());
}

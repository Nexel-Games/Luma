#pragma once

#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/ProMesh/EditableMesh.h"

// ProMesh topology editing operations. Every operation mutates an EditableMesh
// in place, leaves the mesh structurally valid on success and is a no-op with
// `error` set on failure. Callers snapshot the mesh first for undo.

namespace Luma::ProMesh {

enum class SelectionMode : u32 { Object = 0, Vertex, Edge, Face };

struct MeshSelection {
    std::vector<u32> vertices;
    std::vector<u32> edges;  // indices into MeshAdjacency::edges
    std::vector<u32> faces;

    void Clear() {
        vertices.clear();
        edges.clear();
        faces.clear();
    }
    bool Empty() const { return vertices.empty() && edges.empty() && faces.empty(); }
};

struct UVOptions {
    f32 scale = 1.0f;
    Math::Vec2 offset{0.0f, 0.0f};
    f32 rotationDegrees = 0.0f;
};

// --- Selection conversion --------------------------------------------------

void VerticesFromFaces(const EditableMesh&, const std::vector<u32>& faces,
                       std::vector<u32>& outVertices);
void EdgesFromFaces(const EditableMesh&, const MeshAdjacency&, const std::vector<u32>& faces,
                    std::vector<u32>& outEdges);
void FacesFromVertices(const EditableMesh&, const std::vector<u32>& vertices,
                       std::vector<u32>& outFaces);
void FacesFromEdges(const EditableMesh&, const MeshAdjacency&, const std::vector<u32>& edges,
                    std::vector<u32>& outFaces);
// Grows / shrinks a vertex selection by one connected ring.
void GrowVertices(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& vertices);
void ShrinkVertices(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& vertices);
// Grows / shrinks a face selection by one ring of edge-adjacent faces. Grow adds
// faces sharing an edge with the selection; Shrink drops faces that border an
// unselected face (the selection's rim).
void GrowFaces(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& faces);
void ShrinkFaces(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& faces);
// Grows / shrinks an edge selection by one ring of vertex-adjacent edges.
void GrowEdges(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& edges);
void ShrinkEdges(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& edges);

// --- Region selection ------------------------------------------------------

// Expands a face selection to every face reachable across shared edges (the
// whole connected island(s) the seed faces belong to).
void SelectLinkedFaces(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& faces);
// Given a ring/loop of faces that encloses a region, adds the faces inside it.
// "Inside" = connected groups of unselected faces that do not reach an open mesh
// boundary; if none qualify (e.g. a closed mesh), the smallest enclosed group is
// added. The seed ring itself stays selected.
void SelectInnerFaces(const EditableMesh&, const MeshAdjacency&, std::vector<u32>& faces);
// Extends the seed faces into face loops (quad strips) running most along world
// `axis` (0 = X, 1 = Y, 2 = Z). Walks across opposite edges of quads until the
// strip ends (boundary or a non-quad). Non-quad seeds are kept as-is.
void SelectFaceLoop(const EditableMesh&, const MeshAdjacency&, const std::vector<u32>& seedFaces,
                    int axis, std::vector<u32>& out);

// --- Face operations -------------------------------------------------------

// Extrudes the selected face region along its averaged normal. Adjacent
// selected faces are extruded as one region (no interior walls).
bool ExtrudeFaces(EditableMesh&, const std::vector<u32>& faces, f32 distance,
                  std::string* error = nullptr);
// Builds the extruded topology (side walls + duplicated cap) at zero offset,
// leaving the cap coincident with the original faces. The selected face indices
// keep referring to the cap afterwards, so a caller can then slide the cap
// vertices interactively (the editor's drag-to-extrude). One call = one extrude.
bool ExtrudeFacesInPlace(EditableMesh&, const std::vector<u32>& faces,
                         std::string* error = nullptr);
// Insets every selected face independently by `amount` metres.
bool InsetFaces(EditableMesh&, const std::vector<u32>& faces, f32 amount,
                std::string* error = nullptr);
// Duplicates the selected faces in place (shared vertices are copied so the
// new geometry can be moved independently).
bool DuplicateFaces(EditableMesh&, const std::vector<u32>& faces,
                    std::vector<u32>* outFaces = nullptr, std::string* error = nullptr);
// Deletes faces, then removes vertices that no face uses.
bool DeleteFaces(EditableMesh&, const std::vector<u32>& faces, std::string* error = nullptr);

// --- Edge operations -------------------------------------------------------

// Extrudes selected edges along the averaged adjacent-face normal.
bool ExtrudeEdges(EditableMesh&, const MeshAdjacency&, const std::vector<u32>& edges,
                  f32 distance, std::string* error = nullptr);

// Inserts one or more parallel edge loops across the quad ring(s) that the
// seed edges belong to (Blender/Max "loop cut"). Starting from each seed edge
// the ring is walked across opposite quad edges in both directions, stopping at
// a boundary or a non-quad face; every quad it crosses is split by `cuts`
// evenly-spaced new edges. With `cuts == 1`, `position` (0..1) slides the single
// loop along the ring; with more cuts the loops are spaced evenly and `position`
// is ignored. New corner vertices interpolate the face UVs. Fails with `error`
// if no quad ring is found. The adjacency must describe the mesh as passed in
// (read-only, stale afterwards). One call = one undoable step.
bool InsertEdgeLoop(EditableMesh&, const MeshAdjacency&, const std::vector<u32>& seedEdges,
                    u32 cuts = 1, f32 position = 0.5f, std::string* error = nullptr);

// Bevels the selected edges by `amount` metres. Each selected edge is replaced
// by a bevel strip: the adjacent faces are shrunk away from the edge and the gap
// is bridged, with the corners where beveled edges meet capped so the result
// stays watertight on a closed manifold. `segments` controls the profile:
// segments <= 1 gives a flat chamfer (one strip quad per edge); segments >= 2
// rounds the edge along a circular arc tangent to both faces (that many strip
// quads per edge). `amount` is clamped per corner to a fraction of the incident
// edge lengths to avoid self-overlap. The adjacency must describe the mesh as
// passed in (read-only input, stale afterwards). One call = one undoable step.
bool BevelEdges(EditableMesh&, const MeshAdjacency&, const std::vector<u32>& edges,
                f32 amount, u32 segments = 1, std::string* error = nullptr);

// --- Modifiers -------------------------------------------------------------

// Mirrors the mesh across the plane perpendicular to `axis` (0 = X, 1 = Y,
// 2 = Z) at mesh-space coordinate `coord`. The reflected copy is appended with
// reversed winding (so normals stay outward); when `weld` is set, vertices on
// the plane (within `weldEps`) are shared so the halves join seamlessly.
bool MirrorMesh(EditableMesh&, int axis, f32 coord, bool weld = true,
                f32 weldEps = 1.0e-4f, std::string* error = nullptr);

// Repeats the mesh `count` times total (the original plus count-1 copies), each
// copy offset by `offset` metres from the previous one. count <= 1 is a no-op.
bool ArrayMesh(EditableMesh&, u32 count, const Math::Vec3& offset, std::string* error = nullptr);

// Gives the mesh a uniform wall thickness: an inner shell is created by
// offsetting every vertex inward along its area-weighted normal by `thickness`,
// wound inward, and every open boundary edge is bridged, producing a closed
// solid. `thickness` must be positive.
bool SolidifyMesh(EditableMesh&, f32 thickness, std::string* error = nullptr);

// Bridges two faces of equal corner count into a tube: both faces are removed
// and their boundary loops joined by a ring of quads, paired by nearest
// alignment. Fails if the faces differ in corner count or are fewer than three
// corners. One call = one undoable step.
bool BridgeFaces(EditableMesh&, u32 faceA, u32 faceB, std::string* error = nullptr);

enum class BooleanOp { Union, Difference, Intersect };

// Constructive solid geometry between `mesh` and `tool`, both treated as closed
// solids, replacing `mesh` with the result (BSP method). Union merges the two
// volumes, Difference cuts `tool` out of `mesh`, Intersect keeps the shared
// volume. Material slots are unioned and coincident result vertices welded. For
// a clean result both inputs should be closed manifolds. Returns false with
// `error` on empty input.
bool BooleanMesh(EditableMesh& mesh, const EditableMesh& tool, BooleanOp op,
                 std::string* error = nullptr);

// --- Vertex operations -----------------------------------------------------

// Merges the selected vertices into one vertex at their median.
bool WeldVertices(EditableMesh&, const std::vector<u32>& vertices, std::string* error = nullptr);
// Merges vertices closer than `distance` (selected only when `vertices` is
// non-empty, otherwise the whole mesh).
bool MergeByDistance(EditableMesh&, const std::vector<u32>& vertices, f32 distance,
                     std::string* error = nullptr);

// --- Topology --------------------------------------------------------------

// Catmull-Clark-style topological subdivision: adds an edge midpoint and a
// face centre vertex, replacing every face with one quad per corner.
bool Subdivide(EditableMesh&, std::string* error = nullptr);
// Subdivides only the selected faces (quad-per-corner). Faces that border the
// selection have the new edge midpoint inserted into their corner loop so the
// surface stays crack-free (no T-junctions). Empty selection = whole mesh.
bool Subdivide(EditableMesh&, const std::vector<u32>& faces, std::string* error = nullptr);
// Splits every face into triangles.
bool Triangulate(EditableMesh&, std::string* error = nullptr);
// Creates one n-gon per open boundary loop.
bool FillHoles(EditableMesh&, std::string* error = nullptr);
// Flips the winding of the selected faces (all faces when empty).
bool FlipNormals(EditableMesh&, const std::vector<u32>& faces, std::string* error = nullptr);
// Orients a closed mesh outward (positive signed volume); selected faces are
// flipped when `faces` is non-empty.
bool RecalculateNormals(EditableMesh&, const std::vector<u32>& faces, std::string* error = nullptr);
// Removes degenerate faces and unused vertices.
bool CleanupMesh(EditableMesh&, usize* removed = nullptr, std::string* error = nullptr);

// --- Attributes ------------------------------------------------------------

// Box-projects UVs for the selected faces (all when empty).
void BoxProjectUVs(EditableMesh&, const std::vector<u32>& faces, const UVOptions&);
// Offsets / rotates / scales the existing UVs of the selected faces.
void TransformUVs(EditableMesh&, const std::vector<u32>& faces, const UVOptions&);
// Sets smooth shading on the selected faces (all when empty).
void SetSmoothShading(EditableMesh&, const std::vector<u32>& faces, bool smooth);
// Assigns a material slot to the selected faces (all when empty).
void AssignMaterial(EditableMesh&, const std::vector<u32>& faces, u32 slot);
// Ensures the mesh has at least `count` material slots.
void EnsureMaterialSlots(EditableMesh&, u32 count);

// --- Transform -------------------------------------------------------------

// Applies a pivot-based transform to the selected vertices (all when empty).
// `axis`: 0 = all, 1 = X, 2 = Y, 3 = Z. `snap` rounds the translation to
// `snapStep` and the rotation to `snapAngle` degrees.
void TransformVertices(EditableMesh&, const std::vector<u32>& vertices,
                       const Math::Vec3& pivot, const Math::Vec3& translation,
                       const Math::Vec3& rotationEulerDegrees, const Math::Vec3& scale,
                       int axis, bool snap, f32 snapStep, f32 snapAngle);

// Median of the selected vertices (or the mesh bounds centre when empty).
Math::Vec3 SelectionPivot(const EditableMesh&, const std::vector<u32>& vertices);

}  // namespace Luma::ProMesh

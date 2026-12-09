#pragma once

#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/ProMesh/EditableMesh.h"

// ProMesh procedural primitives. Every generator writes an editable polygon
// mesh (quads and n-gons, not a triangle soup) with per-face UVs and outward
// winding. Dimensions are in metres; primitives are centred on the origin on
// X/Z with their base at Y = 0 (except spheres/capsules, which are centred).

namespace Luma::ProMesh {

enum class PrimitiveKind : u32 {
    Box = 0,
    Plane,
    Cylinder,
    Sphere,
    Cone,
    Torus,
    Capsule,
    Prism,
    Stairs,
    Ramp,
    Arch,
    Doorway,
    Window,
    Wall,
    Slab,
    CustomPolygon,
    Empty,
    Count
};

struct PrimitiveParams {
    // Shared dimensions.
    f32 width = 1.0f;
    f32 height = 1.0f;
    f32 depth = 1.0f;
    f32 radius = 0.5f;
    f32 topRadius = 0.0f;
    f32 majorRadius = 0.6f;
    f32 minorRadius = 0.2f;
    f32 thickness = 0.2f;
    f32 length = 2.0f;
    f32 rise = 0.2f;
    f32 tread = 0.3f;
    f32 angularRange = 180.0f;  // degrees (arch)

    // Tessellation.
    u32 subdivisionsX = 1;
    u32 subdivisionsY = 1;
    u32 subdivisionsZ = 1;
    u32 sides = 16;
    u32 segments = 16;  // height / length segments
    u32 rings = 8;      // torus ring segments
    u32 steps = 8;

    bool caps = true;
    bool solid = true;

    // Stairs: when true, `steps` is derived from `depth` (run) and `tread`
    // (target step depth) so stretching the staircase adds/removes steps while
    // keeping treads roughly uniform. When false, `steps` is used verbatim.
    bool autoStepCount = true;

    // Stairs: construction style. 0 = Closed (each step filled solid down to
    // the ground, giving a solid stepped base) — the default. 1 = Open
    // (floating tread slabs with open risers); for Open, `thickness` is the
    // tread slab thickness.
    u32 stairStyle = 0;

    // Window: interior glazing bars (mullions) that divide the opening into
    // panes, and the outward projection of the sill ledge beyond the wall face
    // (0 = flush).
    u32 mullionsX = 1;    // vertical bars
    u32 mullionsY = 1;    // horizontal bars
    f32 sillDepth = 0.04f;

    // Doorway: height of the header (lintel) beam above the opening. 0 = auto
    // (derive from the opening height, the legacy behaviour).
    f32 headerHeight = 0.0f;

    // Arch: length of the straight vertical legs (posts) under each end of the
    // curved band, so the arch stands on supports. 0 = no legs (bare band).
    f32 legHeight = 0.0f;

    // Custom polygon footprint on XZ (metres, centred by the generator).
    std::vector<Math::Vec2> points;

    // Automatic UV scale / offset.
    f32 uvScale = 1.0f;
    Math::Vec2 uvOffset{0.0f, 0.0f};
};

const char* PrimitiveName(PrimitiveKind kind);
const char* PrimitiveDescription(PrimitiveKind kind);
PrimitiveParams DefaultPrimitiveParams(PrimitiveKind kind);

// Applies procedural derivations that depend on other parameters, writing the
// results back into `params` so the UI reflects them (e.g. Stairs auto step
// count derived from depth / tread). Safe to call for any kind.
void ApplyPrimitiveDerivations(PrimitiveKind kind, PrimitiveParams& params);

// Scales a primitive's dimension parameters by a per-axis factor (relative to
// `base`), mapping viewport X/Y/Z onto the kind's natural width/height/depth or
// radius so a viewport scale drag resizes the shape procedurally. Tessellation
// counts and non-dimensional fields are preserved; call ApplyPrimitiveDerivations
// afterwards to refresh derived values (e.g. Stairs step count).
PrimitiveParams ScalePrimitiveParams(PrimitiveKind kind, const PrimitiveParams& base,
                                     Math::Vec3 scale);

// Round-trips the parametric parameters so a placed primitive stays editable
// across save / load. Only the fields a generator consumes are stored.
SerialValue SerializePrimitiveParams(const PrimitiveParams& params);
bool DeserializePrimitiveParams(const SerialValue& value, PrimitiveParams& params);
// Vertical offset that puts the generated primitive's base on the placement
// surface (Y = 0).
f32 PrimitiveGroundOffset(PrimitiveKind kind, const PrimitiveParams& params);
// Local-space bounds of the generated mesh.
MeshBounds PrimitiveBounds(PrimitiveKind kind, const PrimitiveParams& params);

// Builds `kind` into `out` (replacing its contents). Returns false with a
// message for invalid parameters (zero sides, negative dimensions, ...).
bool BuildPrimitive(PrimitiveKind kind, const PrimitiveParams& params, EditableMesh& out,
                    std::string* error = nullptr);

// --- Individual generators (exposed for tests / reuse) ---------------------

bool BuildBox(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildPlane(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildCylinder(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildSphere(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildCone(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildTorus(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildCapsule(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildPrism(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildStairs(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildRamp(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildArch(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildDoorway(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildWindow(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildWall(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildSlab(const PrimitiveParams&, EditableMesh&, std::string*);
bool BuildCustomPolygon(const PrimitiveParams&, EditableMesh&, std::string*);

}  // namespace Luma::ProMesh

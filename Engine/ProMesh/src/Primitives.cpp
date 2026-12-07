#include "Luma/ProMesh/Primitives.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Luma::ProMesh {
namespace {

using Math::Vec2;
using Math::Vec3;

constexpr f32 kQuant = 1.0e-4f;
constexpr f32 kPi = Math::kPi;

Vec3 V(f32 x, f32 y, f32 z) { return Vec3{x, y, z}; }
Vec3 Add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Mul(const Vec3& a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }

// Welds vertices that land on the same quantised position, so generators can
// emit overlapping corners freely and still produce shared topology.
class Builder {
public:
    explicit Builder(EditableMesh& mesh) : m_mesh(mesh) {
        m_mesh.positions.clear();
        m_mesh.faces.clear();
        if (m_mesh.materials.empty()) m_mesh.materials.push_back("");
    }

    u32 Vertex(const Vec3& p) {
        const i64 x = static_cast<i64>(std::llround(p.x / kQuant));
        const i64 y = static_cast<i64>(std::llround(p.y / kQuant));
        const i64 z = static_cast<i64>(std::llround(p.z / kQuant));
        const Key key{x, y, z};
        auto it = m_lookup.find(key);
        if (it != m_lookup.end()) return it->second;
        const u32 index = static_cast<u32>(m_mesh.positions.size());
        m_mesh.positions.push_back(p);
        m_lookup.emplace(key, index);
        return index;
    }

    // Adds a face from positions. UVs are planar projections along the face's
    // dominant normal axis, scaled and offset.
    void Face(const std::vector<Vec3>& points, f32 uvScale, const Vec2& uvOffset,
              bool smooth = false) {
        if (points.size() < 3) return;
        MeshFace face;
        face.vertices.reserve(points.size());
        for (const Vec3& p : points) face.vertices.push_back(Vertex(p));

        // Newell normal.
        Vec3 n{0.0f, 0.0f, 0.0f};
        for (usize i = 0; i < points.size(); ++i) {
            const Vec3& a = points[i];
            const Vec3& b = points[(i + 1) % points.size()];
            n.x += (a.y - b.y) * (a.z + b.z);
            n.y += (a.z - b.z) * (a.x + b.x);
            n.z += (a.x - b.x) * (a.y + b.y);
        }
        if (Dot(n, n) < 1.0e-20f) return;  // degenerate
        const f32 ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
        face.uvs.resize(points.size());
        for (usize i = 0; i < points.size(); ++i) {
            const Vec3& p = points[i];
            Vec2 uv;
            if (ay >= ax && ay >= az) {
                uv = {p.x, p.z};
            } else if (ax >= az) {
                uv = {p.z, p.y};
            } else {
                uv = {p.x, p.y};
            }
            face.uvs[i] = {uv.x * uvScale + uvOffset.x, uv.y * uvScale + uvOffset.y};
        }
        face.smooth = smooth;
        m_mesh.faces.push_back(std::move(face));
    }

    void Triangle(const Vec3& a, const Vec3& b, const Vec3& c, f32 uvScale,
                  const Vec2& uvOffset, bool smooth = false) {
        Face({a, b, c}, uvScale, uvOffset, smooth);
    }

private:
    struct Key {
        i64 x, y, z;
        bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct KeyHash {
        usize operator()(const Key& k) const noexcept {
            usize h = static_cast<usize>(k.x) * 73856093ull;
            h ^= static_cast<usize>(k.y) * 19349663ull;
            h ^= static_cast<usize>(k.z) * 83492791ull;
            return h;
        }
    };

    EditableMesh& m_mesh;
    std::unordered_map<Key, u32, KeyHash> m_lookup;
};

bool CheckPositive(f32 value, const char* name, std::string* error) {
    if (!(value > 0.0f) || !std::isfinite(value)) {
        if (error) *error = std::string("ProMesh primitive: ") + name + " must be positive";
        return false;
    }
    return true;
}

bool CheckCount(u32 value, const char* name, std::string* error) {
    if (value < 2) {
        if (error) *error = std::string("ProMesh primitive: ") + name + " must be at least 2";
        return false;
    }
    return true;
}

// A planar quad grid. `u` and `v` span the face; cross(u, v) is the outward
// normal, so the emitted winding faces outward.
void Grid(Builder& b, const Vec3& origin, const Vec3& u, const Vec3& v, u32 nu, u32 nv,
          f32 uvScale, const Vec2& uvOffset, bool smooth) {
    nu = std::max(1u, nu);
    nv = std::max(1u, nv);
    for (u32 i = 0; i < nu; ++i) {
        for (u32 j = 0; j < nv; ++j) {
            const Vec3 p00 = Add(origin, Add(Mul(u, static_cast<f32>(i) / nu), Mul(v, static_cast<f32>(j) / nv)));
            const Vec3 p10 = Add(origin, Add(Mul(u, static_cast<f32>(i + 1) / nu), Mul(v, static_cast<f32>(j) / nv)));
            const Vec3 p11 = Add(origin, Add(Mul(u, static_cast<f32>(i + 1) / nu), Mul(v, static_cast<f32>(j + 1) / nv)));
            const Vec3 p01 = Add(origin, Add(Mul(u, static_cast<f32>(i) / nu), Mul(v, static_cast<f32>(j + 1) / nv)));
            b.Face({p00, p10, p11, p01}, uvScale, uvOffset, smooth);
        }
    }
}

void EmitBox(Builder& b, const Vec3& centre, const Vec3& half, u32 sx, u32 sy, u32 sz,
             f32 uvScale, const Vec2& uvOffset, bool smooth) {
    const Vec3 lo{centre.x - half.x, centre.y - half.y, centre.z - half.z};
    const Vec3 hi{centre.x + half.x, centre.y + half.y, centre.z + half.z};
    const f32 dx = half.x * 2.0f, dy = half.y * 2.0f, dz = half.z * 2.0f;
    // +X and -X
    Grid(b, V(hi.x, lo.y, lo.z), V(0, dy, 0), V(0, 0, dz), sy, sz, uvScale, uvOffset, smooth);
    Grid(b, V(lo.x, lo.y, lo.z), V(0, 0, dz), V(0, dy, 0), sz, sy, uvScale, uvOffset, smooth);
    // +Y and -Y
    Grid(b, V(lo.x, hi.y, lo.z), V(0, 0, dz), V(dx, 0, 0), sz, sx, uvScale, uvOffset, smooth);
    Grid(b, V(lo.x, lo.y, lo.z), V(dx, 0, 0), V(0, 0, dz), sx, sz, uvScale, uvOffset, smooth);
    // +Z and -Z
    Grid(b, V(lo.x, lo.y, hi.z), V(dx, 0, 0), V(0, dy, 0), sx, sy, uvScale, uvOffset, smooth);
    Grid(b, V(lo.x, lo.y, lo.z), V(0, dy, 0), V(dx, 0, 0), sy, sx, uvScale, uvOffset, smooth);
}

void EmitCap(Builder& b, f32 y, f32 radius, u32 sides, bool top, f32 uvScale,
             const Vec2& uvOffset) {
    if (radius <= 0.0f || sides < 3) return;
    std::vector<Vec3> ring;
    ring.reserve(sides);
    for (u32 j = 0; j < sides; ++j) {
        const f32 phi = 2.0f * kPi * static_cast<f32>(j) / static_cast<f32>(sides);
        ring.push_back(V(radius * std::cos(phi), y, radius * std::sin(phi)));
    }
    if (top) {
        std::reverse(ring.begin(), ring.end());
    }
    b.Face(ring, uvScale, uvOffset);
}

// Lathe over a list of rings ordered top to bottom. Ring radius 0 collapses to
// a pole. The winding matches the sphere: outward.
void EmitLathe(Builder& b, const std::vector<Vec2>& rings, u32 sides, f32 uvScale,
               const Vec2& uvOffset, bool smooth) {
    if (rings.size() < 2 || sides < 3) return;
    auto point = [&](usize ring, u32 j) {
        const f32 phi = 2.0f * kPi * static_cast<f32>(j) / static_cast<f32>(sides);
        const f32 r = rings[ring].y;
        return V(r * std::cos(phi), rings[ring].x, r * std::sin(phi));
    };
    for (usize i = 0; i + 1 < rings.size(); ++i) {
        const bool topPole = rings[i].y <= 1.0e-6f;
        const bool bottomPole = rings[i + 1].y <= 1.0e-6f;
        if (topPole && bottomPole) continue;
        for (u32 j = 0; j < sides; ++j) {
            const u32 jn = (j + 1) % sides;
            if (topPole) {
                b.Triangle(point(i, j), point(i + 1, jn), point(i + 1, j), uvScale, uvOffset, smooth);
            } else if (bottomPole) {
                b.Triangle(point(i, j), point(i, jn), point(i + 1, j), uvScale, uvOffset, smooth);
            } else {
                b.Face({point(i, j), point(i, jn), point(i + 1, jn), point(i + 1, j)},
                       uvScale, uvOffset, smooth);
            }
        }
    }
}

f32 NewellY(const std::vector<Vec2>& points) {
    f32 sum = 0.0f;
    for (usize i = 0; i < points.size(); ++i) {
        const Vec2& a = points[i];
        const Vec2& b = points[(i + 1) % points.size()];
        sum += (a.x - b.x) * (a.y + b.y);
    }
    return sum;
}

f32 NewellZ(const std::vector<Vec2>& points) {
    f32 sum = 0.0f;
    for (usize i = 0; i < points.size(); ++i) {
        const Vec2& a = points[i];
        const Vec2& b = points[(i + 1) % points.size()];
        sum += (a.x - b.x) * (a.y + b.y);
    }
    return sum;
}

// Extrudes an XZ polygon along Y. Points are normalised so the top cap faces
// +Y; sides then wind outward.
void ExtrudeAlongY(Builder& b, std::vector<Vec2> points, f32 y0, f32 y1, bool caps,
                   f32 uvScale, const Vec2& uvOffset, bool smooth) {
    if (points.size() < 3) return;
    if (NewellY(points) < 0.0f) std::reverse(points.begin(), points.end());
    const u32 n = static_cast<u32>(points.size());
    for (u32 i = 0; i < n; ++i) {
        const Vec2& a = points[i];
        const Vec2& c = points[(i + 1) % n];
        b.Face({V(a.x, y0, a.y), V(c.x, y0, c.y), V(c.x, y1, c.y), V(a.x, y1, a.y)},
               uvScale, uvOffset, smooth);
    }
    if (caps) {
        std::vector<Vec3> top, bottom;
        for (const Vec2& p : points) {
            top.push_back(V(p.x, y1, p.y));
            bottom.push_back(V(p.x, y0, p.y));
        }
        b.Face(top, uvScale, uvOffset, smooth);
        std::reverse(bottom.begin(), bottom.end());
        b.Face(bottom, uvScale, uvOffset, smooth);
    }
}

// Extrudes an XY profile along Z.
void ExtrudeAlongZ(Builder& b, std::vector<Vec2> points, f32 z0, f32 z1, bool caps,
                   f32 uvScale, const Vec2& uvOffset, bool smooth) {
    if (points.size() < 3) return;
    if (NewellZ(points) < 0.0f) std::reverse(points.begin(), points.end());
    const u32 n = static_cast<u32>(points.size());
    for (u32 i = 0; i < n; ++i) {
        const Vec2& a = points[i];
        const Vec2& c = points[(i + 1) % n];
        b.Face({V(a.x, a.y, z0), V(c.x, c.y, z0), V(c.x, c.y, z1), V(a.x, a.y, z1)},
               uvScale, uvOffset, smooth);
    }
    if (caps) {
        std::vector<Vec3> front, back;
        for (const Vec2& p : points) {
            front.push_back(V(p.x, p.y, z1));
            back.push_back(V(p.x, p.y, z0));
        }
        b.Face(front, uvScale, uvOffset, smooth);
        std::reverse(back.begin(), back.end());
        b.Face(back, uvScale, uvOffset, smooth);
    }
}

std::vector<Vec2> RegularPolygon(u32 sides, f32 radius) {
    std::vector<Vec2> points;
    points.reserve(sides);
    for (u32 i = 0; i < sides; ++i) {
        const f32 a = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(sides);
        points.push_back({radius * std::cos(a), radius * std::sin(a)});
    }
    return points;
}

// Flips the whole mesh when it is closed and wound inward.
void OrientClosedOutward(EditableMesh& mesh) {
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
        for (u32 f = 0; f < mesh.faces.size(); ++f) {
            std::reverse(mesh.faces[f].vertices.begin(), mesh.faces[f].vertices.end());
            if (!mesh.faces[f].uvs.empty()) {
                std::reverse(mesh.faces[f].uvs.begin(), mesh.faces[f].uvs.end());
            }
        }
    }
}

void Finish(EditableMesh& mesh) {
    if (mesh.materials.empty()) mesh.materials.push_back("");
    mesh.Touch();
}

}  // namespace

const char* PrimitiveName(PrimitiveKind kind) {
    switch (kind) {
        case PrimitiveKind::Box: return "Box";
        case PrimitiveKind::Plane: return "Plane";
        case PrimitiveKind::Cylinder: return "Cylinder";
        case PrimitiveKind::Sphere: return "Sphere";
        case PrimitiveKind::Cone: return "Cone";
        case PrimitiveKind::Torus: return "Torus";
        case PrimitiveKind::Capsule: return "Capsule";
        case PrimitiveKind::Prism: return "Prism";
        case PrimitiveKind::Stairs: return "Stairs";
        case PrimitiveKind::Ramp: return "Ramp";
        case PrimitiveKind::Arch: return "Arch";
        case PrimitiveKind::Doorway: return "Doorway";
        case PrimitiveKind::Window: return "Window";
        case PrimitiveKind::Wall: return "Wall";
        case PrimitiveKind::Slab: return "Slab";
        case PrimitiveKind::CustomPolygon: return "Custom Polygon";
        case PrimitiveKind::Empty: return "Empty";
        default: return "Unknown";
    }
}

const char* PrimitiveDescription(PrimitiveKind kind) {
    switch (kind) {
        case PrimitiveKind::Box: return "A six-sided block, subdivided per axis.";
        case PrimitiveKind::Plane: return "A flat quad grid.";
        case PrimitiveKind::Cylinder: return "A capped cylinder around Y.";
        case PrimitiveKind::Sphere: return "A UV sphere.";
        case PrimitiveKind::Cone: return "A cone (or truncated cone) around Y.";
        case PrimitiveKind::Torus: return "A donut around Y.";
        case PrimitiveKind::Capsule: return "A cylinder with hemispherical caps.";
        case PrimitiveKind::Prism: return "An n-sided prism extruded along Y.";
        case PrimitiveKind::Stairs: return "A straight staircase.";
        case PrimitiveKind::Ramp: return "A wedge ramp.";
        case PrimitiveKind::Arch: return "A curved arch band.";
        case PrimitiveKind::Doorway: return "A wall with a door opening.";
        case PrimitiveKind::Window: return "A wall with a window opening.";
        case PrimitiveKind::Wall: return "A thin wall segment.";
        case PrimitiveKind::Slab: return "A flat floor or ceiling slab.";
        case PrimitiveKind::CustomPolygon: return "An extruded custom footprint.";
        case PrimitiveKind::Empty: return "An empty mesh to build on.";
        default: return "";
    }
}

PrimitiveParams DefaultPrimitiveParams(PrimitiveKind kind) {
    PrimitiveParams p;
    switch (kind) {
        case PrimitiveKind::Box:
            p.width = 1.0f; p.height = 1.0f; p.depth = 1.0f;
            break;
        case PrimitiveKind::Plane:
            p.width = 2.0f; p.depth = 2.0f; p.subdivisionsX = 1; p.subdivisionsZ = 1;
            break;
        case PrimitiveKind::Cylinder:
            p.radius = 0.5f; p.height = 1.0f; p.sides = 16;
            break;
        case PrimitiveKind::Sphere:
            p.radius = 0.5f; p.sides = 16; p.rings = 8;
            break;
        case PrimitiveKind::Cone:
            p.radius = 0.5f; p.height = 1.0f; p.sides = 16; p.topRadius = 0.0f;
            break;
        case PrimitiveKind::Torus:
            p.majorRadius = 0.6f; p.minorRadius = 0.2f; p.sides = 16; p.rings = 8;
            break;
        case PrimitiveKind::Capsule:
            p.radius = 0.35f; p.height = 1.4f; p.sides = 16; p.rings = 8;
            break;
        case PrimitiveKind::Prism:
            p.radius = 0.5f; p.height = 1.0f; p.sides = 6;
            break;
        case PrimitiveKind::Stairs:
            p.width = 1.2f; p.height = 1.0f; p.depth = 1.5f; p.steps = 8;
            break;
        case PrimitiveKind::Ramp:
            p.width = 1.2f; p.height = 1.0f; p.depth = 2.0f;
            break;
        case PrimitiveKind::Arch:
            p.radius = 1.0f; p.thickness = 0.25f; p.depth = 0.5f;
            p.angularRange = 180.0f; p.segments = 16;
            break;
        case PrimitiveKind::Doorway:
            p.width = 2.0f; p.height = 2.4f; p.depth = 0.25f; p.thickness = 1.0f;
            break;
        case PrimitiveKind::Window:
            p.width = 2.0f; p.height = 1.8f; p.depth = 0.25f; p.thickness = 1.0f;
            break;
        case PrimitiveKind::Wall:
            p.width = 2.0f; p.height = 2.5f; p.depth = 0.2f;
            break;
        case PrimitiveKind::Slab:
            p.width = 3.0f; p.depth = 3.0f; p.height = 0.2f;
            break;
        case PrimitiveKind::CustomPolygon:
            p.height = 1.0f; p.points = {{-0.5f, -0.5f}, {0.5f, -0.5f}, {0.5f, 0.5f}, {-0.5f, 0.5f}};
            break;
        case PrimitiveKind::Empty:
        default:
            break;
    }
    return p;
}

bool BuildPrimitive(PrimitiveKind kind, const PrimitiveParams& params, EditableMesh& out,
                    std::string* error) {
    out.positions.clear();
    out.faces.clear();
    out.materials.clear();
    out.materials.push_back("");
    if (error) error->clear();

    switch (kind) {
        case PrimitiveKind::Box: return BuildBox(params, out, error);
        case PrimitiveKind::Plane: return BuildPlane(params, out, error);
        case PrimitiveKind::Cylinder: return BuildCylinder(params, out, error);
        case PrimitiveKind::Sphere: return BuildSphere(params, out, error);
        case PrimitiveKind::Cone: return BuildCone(params, out, error);
        case PrimitiveKind::Torus: return BuildTorus(params, out, error);
        case PrimitiveKind::Capsule: return BuildCapsule(params, out, error);
        case PrimitiveKind::Prism: return BuildPrism(params, out, error);
        case PrimitiveKind::Stairs: return BuildStairs(params, out, error);
        case PrimitiveKind::Ramp: return BuildRamp(params, out, error);
        case PrimitiveKind::Arch: return BuildArch(params, out, error);
        case PrimitiveKind::Doorway: return BuildDoorway(params, out, error);
        case PrimitiveKind::Window: return BuildWindow(params, out, error);
        case PrimitiveKind::Wall: return BuildWall(params, out, error);
        case PrimitiveKind::Slab: return BuildSlab(params, out, error);
        case PrimitiveKind::CustomPolygon: return BuildCustomPolygon(params, out, error);
        case PrimitiveKind::Empty:
            Finish(out);
            return true;
        default:
            if (error) *error = "ProMesh primitive: unknown kind";
            return false;
    }
}

MeshBounds PrimitiveBounds(PrimitiveKind kind, const PrimitiveParams& params) {
    EditableMesh mesh;
    if (!BuildPrimitive(kind, params, mesh, nullptr)) return {};
    return mesh.Bounds();
}

f32 PrimitiveGroundOffset(PrimitiveKind kind, const PrimitiveParams& params) {
    const MeshBounds b = PrimitiveBounds(kind, params);
    return b.valid ? -b.min.y : 0.0f;
}

bool BuildBox(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error)) {
        return false;
    }
    Builder b(out);
    EmitBox(b, V(0, 0, 0), V(p.width * 0.5f, p.height * 0.5f, p.depth * 0.5f),
            std::max(1u, p.subdivisionsX), std::max(1u, p.subdivisionsY),
            std::max(1u, p.subdivisionsZ), p.uvScale, p.uvOffset, false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildPlane(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.depth, "depth", error)) {
        return false;
    }
    Builder b(out);
    Grid(b, V(-p.width * 0.5f, 0.0f, -p.depth * 0.5f), V(p.width, 0, 0), V(0, 0, p.depth),
         std::max(1u, p.subdivisionsX), std::max(1u, p.subdivisionsZ), p.uvScale, p.uvOffset,
         false);
    Finish(out);
    return true;
}

bool BuildCylinder(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckPositive(p.height, "height", error) ||
        !CheckCount(p.sides, "sides", error)) {
        return false;
    }
    Builder b(out);
    const f32 hy = p.height * 0.5f;
    EmitLathe(b, {{hy, p.radius}, {-hy, p.radius}}, p.sides, p.uvScale, p.uvOffset, false);
    if (p.caps) {
        EmitCap(b, hy, p.radius, p.sides, true, p.uvScale, p.uvOffset);
        EmitCap(b, -hy, p.radius, p.sides, false, p.uvScale, p.uvOffset);
    }
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildSphere(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckCount(p.sides, "sides", error) ||
        !CheckCount(p.rings, "rings", error)) {
        return false;
    }
    Builder b(out);
    std::vector<Vec2> rings;
    rings.reserve(p.rings + 1);
    for (u32 i = 0; i <= p.rings; ++i) {
        const f32 theta = kPi * static_cast<f32>(i) / static_cast<f32>(p.rings);
        rings.push_back({p.radius * std::cos(theta), p.radius * std::sin(theta)});
    }
    EmitLathe(b, rings, p.sides, p.uvScale, p.uvOffset, true);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildCone(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckPositive(p.height, "height", error) ||
        !CheckCount(p.sides, "sides", error)) {
        return false;
    }
    Builder b(out);
    const f32 hy = p.height * 0.5f;
    const f32 top = std::max(0.0f, p.topRadius);
    EmitLathe(b, {{hy, top}, {-hy, p.radius}}, p.sides, p.uvScale, p.uvOffset, false);
    if (p.caps) {
        if (top > 1.0e-5f) EmitCap(b, hy, top, p.sides, true, p.uvScale, p.uvOffset);
        EmitCap(b, -hy, p.radius, p.sides, false, p.uvScale, p.uvOffset);
    }
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildTorus(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.majorRadius, "major radius", error) ||
        !CheckPositive(p.minorRadius, "minor radius", error) || !CheckCount(p.sides, "sides", error) ||
        !CheckCount(p.rings, "rings", error)) {
        return false;
    }
    Builder b(out);
    const u32 nu = p.rings;  // around the major ring
    const u32 nv = p.sides;  // around the tube
    auto point = [&](u32 i, u32 j) {
        const f32 u = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(nu);
        const f32 v = 2.0f * kPi * static_cast<f32>(j) / static_cast<f32>(nv);
        const f32 rr = p.majorRadius + p.minorRadius * std::cos(v);
        return V(rr * std::cos(u), p.minorRadius * std::sin(v), rr * std::sin(u));
    };
    for (u32 i = 0; i < nu; ++i) {
        for (u32 j = 0; j < nv; ++j) {
            b.Face({point(i, j), point(i, (j + 1) % nv), point((i + 1) % nu, (j + 1) % nv),
                    point((i + 1) % nu, j)},
                   p.uvScale, p.uvOffset, true);
        }
    }
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildCapsule(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckPositive(p.height, "height", error) ||
        !CheckCount(p.sides, "sides", error) || !CheckCount(p.rings, "rings", error)) {
        return false;
    }
    const f32 total = std::max(p.height, p.radius * 2.0f);
    const f32 cyl = total - p.radius * 2.0f;
    Builder b(out);
    const u32 half = std::max(1u, p.rings / 2);
    std::vector<Vec2> rings;
    // Top hemisphere.
    for (u32 i = 0; i <= half; ++i) {
        const f32 theta = (kPi * 0.5f) * static_cast<f32>(i) / static_cast<f32>(half);
        rings.push_back({cyl * 0.5f + p.radius * std::cos(theta), p.radius * std::sin(theta)});
    }
    // Bottom hemisphere.
    for (u32 i = 0; i <= half; ++i) {
        const f32 theta = (kPi * 0.5f) * static_cast<f32>(i) / static_cast<f32>(half);
        rings.push_back({-cyl * 0.5f - p.radius * std::sin(theta), p.radius * std::cos(theta)});
    }
    EmitLathe(b, rings, p.sides, p.uvScale, p.uvOffset, true);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildPrism(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckPositive(p.height, "height", error) ||
        !CheckCount(p.sides, "sides", error)) {
        return false;
    }
    Builder b(out);
    ExtrudeAlongY(b, RegularPolygon(p.sides, p.radius), -p.height * 0.5f, p.height * 0.5f,
                  p.caps, p.uvScale, p.uvOffset, false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildStairs(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error) || !CheckCount(p.steps, "steps", error)) {
        return false;
    }
    Builder b(out);
    const u32 steps = p.steps;
    const f32 rise = p.height / static_cast<f32>(steps);
    const f32 run = p.depth / static_cast<f32>(steps);
    for (u32 i = 0; i < steps; ++i) {
        const f32 top = rise * static_cast<f32>(i + 1);
        const f32 z = -p.depth * 0.5f + run * (static_cast<f32>(i) + 0.5f);
        EmitBox(b, V(0.0f, top * 0.5f, z), V(p.width * 0.5f, top * 0.5f, run * 0.5f), 1, 1, 1,
                p.uvScale, p.uvOffset, false);
    }
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildRamp(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error)) {
        return false;
    }
    Builder b(out);
    const f32 hd = p.depth * 0.5f;
    std::vector<Vec2> profile{{-hd, 0.0f}, {hd, 0.0f}, {hd, p.height}};
    ExtrudeAlongZ(b, profile, -p.width * 0.5f, p.width * 0.5f, true, p.uvScale, p.uvOffset,
                  false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildArch(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.radius, "radius", error) || !CheckPositive(p.thickness, "thickness", error) ||
        !CheckPositive(p.depth, "depth", error) || !CheckCount(p.segments, "segments", error)) {
        return false;
    }
    const f32 thickness = std::min(p.thickness, p.radius * 0.95f);
    const f32 inner = p.radius - thickness;
    const f32 range = Math::Radians(std::clamp(p.angularRange, 1.0f, 359.0f));
    const u32 segments = p.segments;
    std::vector<Vec2> profile;
    profile.reserve(segments * 2 + 2);
    for (u32 i = 0; i <= segments; ++i) {
        const f32 a = -range * 0.5f + range * static_cast<f32>(i) / static_cast<f32>(segments);
        profile.push_back({p.radius * std::cos(a), p.radius * std::sin(a)});
    }
    for (u32 i = 0; i <= segments; ++i) {
        const f32 a = range * 0.5f - range * static_cast<f32>(i) / static_cast<f32>(segments);
        profile.push_back({inner * std::cos(a), inner * std::sin(a)});
    }
    // Lift so the arch's base sits at Y = 0.
    f32 minY = profile[0].y;
    for (const Vec2& pt : profile) minY = std::min(minY, pt.y);
    for (Vec2& pt : profile) pt.y -= minY;
    Builder b(out);
    ExtrudeAlongZ(b, profile, -p.depth * 0.5f, p.depth * 0.5f, true, p.uvScale, p.uvOffset,
                  false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildDoorway(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error) || !CheckPositive(p.thickness, "thickness", error)) {
        return false;
    }
    const f32 doorW = std::min(p.width * 0.5f, p.width - 0.2f);
    const f32 doorH = std::min(p.height * 0.8f, p.height - 0.2f);
    const f32 jambW = std::max(0.05f, (p.width - doorW) * 0.5f);
    const f32 hd = p.depth * 0.5f;
    Builder b(out);
    // Left jamb, right jamb, lintel.
    EmitBox(b, V(-(p.width * 0.5f - jambW * 0.5f), p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    EmitBox(b, V(p.width * 0.5f - jambW * 0.5f, p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    const f32 lintelH = std::max(0.05f, p.height - doorH);
    EmitBox(b, V(0.0f, doorH + lintelH * 0.5f, 0.0f), V(doorW * 0.5f, lintelH * 0.5f, hd), 1, 1,
            1, p.uvScale, p.uvOffset, false);
    Finish(out);
    return true;
}

bool BuildWindow(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error) || !CheckPositive(p.thickness, "thickness", error)) {
        return false;
    }
    const f32 winW = p.width * 0.6f;
    const f32 winH = p.height * 0.5f;
    const f32 sillH = (p.height - winH) * 0.5f;
    const f32 jambW = std::max(0.05f, (p.width - winW) * 0.5f);
    const f32 hd = p.depth * 0.5f;
    Builder b(out);
    EmitBox(b, V(-(p.width * 0.5f - jambW * 0.5f), p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    EmitBox(b, V(p.width * 0.5f - jambW * 0.5f, p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    EmitBox(b, V(0.0f, sillH * 0.5f, 0.0f), V(winW * 0.5f, sillH * 0.5f, hd), 1, 1, 1, p.uvScale,
            p.uvOffset, false);
    EmitBox(b, V(0.0f, p.height - sillH * 0.5f, 0.0f), V(winW * 0.5f, sillH * 0.5f, hd), 1, 1, 1,
            p.uvScale, p.uvOffset, false);
    Finish(out);
    return true;
}

bool BuildWall(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.height, "height", error) ||
        !CheckPositive(p.depth, "depth", error)) {
        return false;
    }
    Builder b(out);
    EmitBox(b, V(0, 0, 0), V(p.width * 0.5f, p.height * 0.5f, p.depth * 0.5f),
            std::max(1u, p.subdivisionsX), std::max(1u, p.subdivisionsY), 1, p.uvScale, p.uvOffset,
            false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildSlab(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (!CheckPositive(p.width, "width", error) || !CheckPositive(p.depth, "depth", error) ||
        !CheckPositive(p.height, "height", error)) {
        return false;
    }
    Builder b(out);
    EmitBox(b, V(0, 0, 0), V(p.width * 0.5f, p.height * 0.5f, p.depth * 0.5f),
            std::max(1u, p.subdivisionsX), 1, std::max(1u, p.subdivisionsZ), p.uvScale, p.uvOffset,
            false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

bool BuildCustomPolygon(const PrimitiveParams& p, EditableMesh& out, std::string* error) {
    if (p.points.size() < 3) {
        if (error) *error = "ProMesh primitive: custom polygon needs at least three points";
        return false;
    }
    if (!CheckPositive(p.height, "height", error)) return false;
    Builder b(out);
    ExtrudeAlongY(b, p.points, -p.height * 0.5f, p.height * 0.5f, true, p.uvScale, p.uvOffset,
                  false);
    OrientClosedOutward(out);
    Finish(out);
    return true;
}

}  // namespace Luma::ProMesh

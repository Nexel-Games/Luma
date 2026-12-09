#include "Luma/ProMesh/Primitives.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

#include "Luma/Serialization/SerialValue.h"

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
            p.radius = 0.5f; p.height = 1.0f; p.sides = 16; p.segments = 1;
            break;
        case PrimitiveKind::Sphere:
            p.radius = 0.5f; p.sides = 16; p.rings = 8;
            break;
        case PrimitiveKind::Cone:
            p.radius = 0.5f; p.height = 1.0f; p.sides = 16; p.topRadius = 0.0f; p.segments = 1;
            break;
        case PrimitiveKind::Torus:
            p.majorRadius = 0.6f; p.minorRadius = 0.2f; p.sides = 16; p.rings = 8;
            p.angularRange = 360.0f;  // full torus; < 360 makes an arc
            break;
        case PrimitiveKind::Capsule:
            p.radius = 0.35f; p.height = 1.4f; p.sides = 16; p.rings = 8;
            break;
        case PrimitiveKind::Prism:
            p.radius = 0.5f; p.height = 1.0f; p.sides = 6;
            break;
        case PrimitiveKind::Stairs:
            p.width = 1.2f; p.height = 1.0f; p.depth = 1.5f; p.steps = 8;
            p.thickness = 0.06f;  // open-style tread slab thickness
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

void ApplyPrimitiveDerivations(PrimitiveKind kind, PrimitiveParams& params) {
    switch (kind) {
        case PrimitiveKind::Stairs: {
            if (params.autoStepCount) {
                const f32 tread = std::max(params.tread, 0.02f);
                const f32 run = std::max(params.depth, 0.01f);
                const i32 n = static_cast<i32>(std::lround(run / tread));
                params.steps = static_cast<u32>(std::clamp(n, 1, 512));
            } else {
                params.steps = std::clamp<u32>(params.steps, 1u, 512u);
            }
            break;
        }
        default:
            break;
    }
}

PrimitiveParams ScalePrimitiveParams(PrimitiveKind kind, const PrimitiveParams& base,
                                     Math::Vec3 scale) {
    auto pos = [](f32 s) { return std::max(std::fabs(s), 1.0e-3f); };
    const f32 sx = pos(scale.x), sy = pos(scale.y), sz = pos(scale.z);
    const f32 radial = (sx + sz) * 0.5f;  // round shapes: average the ground axes
    PrimitiveParams p = base;
    switch (kind) {
        case PrimitiveKind::Box:
        case PrimitiveKind::Wall:
        case PrimitiveKind::Stairs:
        case PrimitiveKind::Ramp:
        case PrimitiveKind::Doorway:
        case PrimitiveKind::Window:
            p.width = base.width * sx;
            p.height = base.height * sy;
            p.depth = base.depth * sz;
            break;
        case PrimitiveKind::Slab:
            p.width = base.width * sx;
            p.height = base.height * sy;  // thickness
            p.depth = base.depth * sz;
            break;
        case PrimitiveKind::Plane:
            p.width = base.width * sx;
            p.depth = base.depth * sz;
            break;
        case PrimitiveKind::Cylinder:
        case PrimitiveKind::Prism:
        case PrimitiveKind::Capsule:
            p.radius = base.radius * radial;
            p.height = base.height * sy;
            break;
        case PrimitiveKind::Cone:
            p.radius = base.radius * radial;
            p.topRadius = base.topRadius * radial;
            p.height = base.height * sy;
            break;
        case PrimitiveKind::Sphere:
            p.radius = base.radius * ((sx + sy + sz) / 3.0f);
            break;
        case PrimitiveKind::Torus:
            p.majorRadius = base.majorRadius * radial;
            p.minorRadius = base.minorRadius * sy;
            break;
        case PrimitiveKind::Arch:
            p.radius = base.radius * ((sx + sy) * 0.5f);
            p.thickness = base.thickness * ((sx + sy) * 0.5f);
            p.depth = base.depth * sz;
            break;
        default:
            break;
    }
    return p;
}

SerialValue SerializePrimitiveParams(const PrimitiveParams& p) {
    SerialValue o = SerialValue::MakeObject();
    o["width"] = p.width;
    o["height"] = p.height;
    o["depth"] = p.depth;
    o["radius"] = p.radius;
    o["topRadius"] = p.topRadius;
    o["majorRadius"] = p.majorRadius;
    o["minorRadius"] = p.minorRadius;
    o["thickness"] = p.thickness;
    o["length"] = p.length;
    o["rise"] = p.rise;
    o["tread"] = p.tread;
    o["angularRange"] = p.angularRange;
    o["subdivisionsX"] = p.subdivisionsX;
    o["subdivisionsY"] = p.subdivisionsY;
    o["subdivisionsZ"] = p.subdivisionsZ;
    o["sides"] = p.sides;
    o["segments"] = p.segments;
    o["rings"] = p.rings;
    o["steps"] = p.steps;
    o["caps"] = p.caps;
    o["solid"] = p.solid;
    o["autoStepCount"] = p.autoStepCount;
    o["stairStyle"] = p.stairStyle;
    o["mullionsX"] = p.mullionsX;
    o["mullionsY"] = p.mullionsY;
    o["sillDepth"] = p.sillDepth;
    o["headerHeight"] = p.headerHeight;
    o["legHeight"] = p.legHeight;
    o["uvScale"] = p.uvScale;
    return o;
}

bool DeserializePrimitiveParams(const SerialValue& v, PrimitiveParams& p) {
    if (!v.IsObject()) return false;
    auto flt = [&](const char* k, f32 def) {
        const SerialValue* f = v.Find(k);
        return f ? static_cast<f32>(f->AsFloat(def)) : def;
    };
    auto cnt = [&](const char* k, u32 def) {
        const SerialValue* f = v.Find(k);
        return f ? static_cast<u32>(std::max<i64>(0, f->AsInt(def))) : def;
    };
    auto bl = [&](const char* k, bool def) {
        const SerialValue* f = v.Find(k);
        return f ? f->AsBool(def) : def;
    };
    p.width = flt("width", p.width);
    p.height = flt("height", p.height);
    p.depth = flt("depth", p.depth);
    p.radius = flt("radius", p.radius);
    p.topRadius = flt("topRadius", p.topRadius);
    p.majorRadius = flt("majorRadius", p.majorRadius);
    p.minorRadius = flt("minorRadius", p.minorRadius);
    p.thickness = flt("thickness", p.thickness);
    p.length = flt("length", p.length);
    p.rise = flt("rise", p.rise);
    p.tread = flt("tread", p.tread);
    p.angularRange = flt("angularRange", p.angularRange);
    p.subdivisionsX = cnt("subdivisionsX", p.subdivisionsX);
    p.subdivisionsY = cnt("subdivisionsY", p.subdivisionsY);
    p.subdivisionsZ = cnt("subdivisionsZ", p.subdivisionsZ);
    p.sides = cnt("sides", p.sides);
    p.segments = cnt("segments", p.segments);
    p.rings = cnt("rings", p.rings);
    p.steps = cnt("steps", p.steps);
    p.caps = bl("caps", p.caps);
    p.solid = bl("solid", p.solid);
    p.autoStepCount = bl("autoStepCount", p.autoStepCount);
    p.stairStyle = cnt("stairStyle", p.stairStyle);
    p.mullionsX = cnt("mullionsX", p.mullionsX);
    p.mullionsY = cnt("mullionsY", p.mullionsY);
    p.sillDepth = flt("sillDepth", p.sillDepth);
    p.headerHeight = flt("headerHeight", p.headerHeight);
    p.legHeight = flt("legHeight", p.legHeight);
    p.uvScale = flt("uvScale", p.uvScale);
    return true;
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
    const u32 segs = std::max(1u, p.segments);
    std::vector<Vec2> rings;
    rings.reserve(segs + 1);
    for (u32 i = 0; i <= segs; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(segs);
        rings.push_back({hy - p.height * t, p.radius});  // top (+hy) down to bottom (-hy)
    }
    EmitLathe(b, rings, p.sides, p.uvScale, p.uvOffset, false);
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
    // Polar sweep: 180 deg = full sphere, 90 = hemisphere. Any sweep < 180
    // leaves the bottom open, which a flat cap closes into a solid.
    const f32 sweep = Math::Radians(std::clamp(p.angularRange, 1.0f, 180.0f));
    std::vector<Vec2> rings;
    rings.reserve(p.rings + 1);
    for (u32 i = 0; i <= p.rings; ++i) {
        const f32 theta = sweep * static_cast<f32>(i) / static_cast<f32>(p.rings);
        rings.push_back({p.radius * std::cos(theta), p.radius * std::sin(theta)});
    }
    EmitLathe(b, rings, p.sides, p.uvScale, p.uvOffset, true);
    if (sweep < kPi - 1.0e-4f) {
        // Close the open bottom; the solid is above, so the disk faces down.
        EmitCap(b, p.radius * std::cos(sweep), p.radius * std::sin(sweep), p.sides, false,
                p.uvScale, p.uvOffset);
    }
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
    const u32 segs = std::max(1u, p.segments);
    std::vector<Vec2> rings;
    rings.reserve(segs + 1);
    for (u32 i = 0; i <= segs; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(segs);
        rings.push_back({hy - p.height * t, top + (p.radius - top) * t});  // top down to base
    }
    EmitLathe(b, rings, p.sides, p.uvScale, p.uvOffset, false);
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
    // Major sweep: 360 deg = full torus, less = an arc (a curved tube) whose two
    // ends are capped into a solid.
    const bool full = p.angularRange >= 359.5f;
    const f32 sweep = full ? 2.0f * kPi : Math::Radians(std::clamp(p.angularRange, 1.0f, 360.0f));
    auto point = [&](u32 i, u32 j) {
        const f32 u = sweep * static_cast<f32>(i) / static_cast<f32>(nu);
        const f32 v = 2.0f * kPi * static_cast<f32>(j) / static_cast<f32>(nv);
        const f32 rr = p.majorRadius + p.minorRadius * std::cos(v);
        return V(rr * std::cos(u), p.minorRadius * std::sin(v), rr * std::sin(u));
    };
    for (u32 i = 0; i < nu; ++i) {
        const u32 iN = full ? (i + 1) % nu : (i + 1);
        for (u32 j = 0; j < nv; ++j) {
            b.Face({point(i, j), point(i, (j + 1) % nv), point(iN, (j + 1) % nv), point(iN, j)},
                   p.uvScale, p.uvOffset, true);
        }
    }
    if (!full) {
        // Cap the two tube ends. Winding is the topological opposite of the
        // adjacent wall edges so the solid stays watertight and consistent.
        std::vector<Vec3> start, end;
        start.reserve(nv);
        end.reserve(nv);
        for (u32 j = 0; j < nv; ++j) {
            start.push_back(point(0, j));
            end.push_back(point(nu, j));
        }
        std::reverse(start.begin(), start.end());
        b.Face(start, p.uvScale, p.uvOffset, true);
        b.Face(end, p.uvScale, p.uvOffset, true);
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
    const bool open = (p.stairStyle == 1);
    // Open treads float: a slab whose top sits at the step height, leaving the
    // riser open. Clamp the slab thickness so it never exceeds one rise.
    const f32 slab = std::clamp(p.thickness, 0.01f, rise);
    for (u32 i = 0; i < steps; ++i) {
        const f32 top = rise * static_cast<f32>(i + 1);
        const f32 z = -p.depth * 0.5f + run * (static_cast<f32>(i) + 0.5f);
        if (open) {
            EmitBox(b, V(0.0f, top - slab * 0.5f, z),
                    V(p.width * 0.5f, slab * 0.5f, run * 0.5f), 1, 1, 1, p.uvScale, p.uvOffset,
                    false);
        } else {
            EmitBox(b, V(0.0f, top * 0.5f, z), V(p.width * 0.5f, top * 0.5f, run * 0.5f), 1, 1, 1,
                    p.uvScale, p.uvOffset, false);
        }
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
    const f32 z0 = -p.depth * 0.5f;
    const f32 z1 = p.depth * 0.5f;

    // Centre the sweep on the apex (vertical up) so the arch reads as a true
    // arch (∩) with level feet, rather than a sideways band.
    auto ang = [&](u32 i) {
        return kPi * 0.5f - range * 0.5f + range * static_cast<f32>(i) / static_cast<f32>(segments);
    };
    // Lift so the arch's feet sit at Y = 0, plus the leg length so the posts
    // reach the ground below the band.
    const f32 legLift = std::max(0.0f, p.legHeight);
    f32 minY = std::numeric_limits<f32>::max();
    for (u32 i = 0; i <= segments; ++i) {
        const f32 s = std::sin(ang(i));
        minY = std::min({minY, p.radius * s, inner * s});
    }
    auto P = [&](f32 rad, u32 i, f32 z) {
        const f32 a = ang(i);
        return V(rad * std::cos(a), rad * std::sin(a) - minY + legLift, z);
    };

    // Build the annular sector as a watertight solid: outer wall, inner wall,
    // front/back faces and the two end faces are each emitted as per-segment
    // quads, so the concave inner curve is always sealed (no see-through slice).
    Builder b(out);
    for (u32 i = 0; i < segments; ++i) {
        // Outer cylindrical wall (normal points radially outward).
        b.Face({P(p.radius, i, z0), P(p.radius, i + 1, z0), P(p.radius, i + 1, z1),
                P(p.radius, i, z1)}, p.uvScale, p.uvOffset, false);
        // Inner cylindrical wall (normal points toward the opening).
        b.Face({P(inner, i, z1), P(inner, i + 1, z1), P(inner, i + 1, z0), P(inner, i, z0)},
               p.uvScale, p.uvOffset, false);
        // Front face (+Z) and back face (-Z) annular strips.
        b.Face({P(inner, i, z1), P(p.radius, i, z1), P(p.radius, i + 1, z1), P(inner, i + 1, z1)},
               p.uvScale, p.uvOffset, false);
        b.Face({P(inner, i + 1, z0), P(p.radius, i + 1, z0), P(p.radius, i, z0), P(inner, i, z0)},
               p.uvScale, p.uvOffset, false);
    }
    // End faces that cap the two ends of the band (the arch's feet).
    b.Face({P(inner, 0, z0), P(p.radius, 0, z0), P(p.radius, 0, z1), P(inner, 0, z1)}, p.uvScale,
           p.uvOffset, false);
    b.Face({P(inner, segments, z1), P(p.radius, segments, z1), P(p.radius, segments, z0),
            P(inner, segments, z0)}, p.uvScale, p.uvOffset, false);
    // Straight legs (posts) under each end, from the ground up into the band.
    if (legLift > 0.0f) {
        for (u32 end : {0u, segments}) {
            const f32 a = ang(end);
            const f32 xi = inner * std::cos(a);
            const f32 xo = p.radius * std::cos(a);
            const f32 xlo = std::min(xi, xo);
            const f32 xhi = std::max(xi, xo);
            if (xhi - xlo < 1.0e-4f) continue;  // end at the apex: no sensible leg
            // Top overlaps the foot so there is no gap; bottom rests on Y = 0.
            const f32 footTop =
                std::max(inner * std::sin(a), p.radius * std::sin(a)) - minY + legLift;
            EmitBox(b, V((xlo + xhi) * 0.5f, footTop * 0.5f, 0.0f),
                    V((xhi - xlo) * 0.5f, footTop * 0.5f, p.depth * 0.5f), 1, 1, 1, p.uvScale,
                    p.uvOffset, false);
        }
    }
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
    // Header (lintel) beam: explicit height when headerHeight > 0, else derived
    // so the opening is 80% of the total height (legacy behaviour).
    const f32 lintelH = p.headerHeight > 0.0f
                            ? std::clamp(p.headerHeight, 0.05f, p.height - 0.2f)
                            : std::max(0.05f, p.height - std::min(p.height * 0.8f, p.height - 0.2f));
    const f32 doorH = p.height - lintelH;
    const f32 jambW = std::max(0.05f, (p.width - doorW) * 0.5f);
    const f32 hd = p.depth * 0.5f;
    Builder b(out);
    // Left jamb, right jamb, header beam.
    EmitBox(b, V(-(p.width * 0.5f - jambW * 0.5f), p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    EmitBox(b, V(p.width * 0.5f - jambW * 0.5f, p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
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
    // Side jambs.
    EmitBox(b, V(-(p.width * 0.5f - jambW * 0.5f), p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    EmitBox(b, V(p.width * 0.5f - jambW * 0.5f, p.height * 0.5f, 0.0f),
            V(jambW * 0.5f, p.height * 0.5f, hd), 1, 1, 1, p.uvScale, p.uvOffset, false);
    // Head (top rail).
    EmitBox(b, V(0.0f, p.height - sillH * 0.5f, 0.0f), V(winW * 0.5f, sillH * 0.5f, hd), 1, 1, 1,
            p.uvScale, p.uvOffset, false);
    // Sill (bottom rail) — optionally projects outward (+Z) as a ledge spanning
    // the full outer width.
    const f32 proj = std::max(0.0f, p.sillDepth);
    if (proj > 0.0f) {
        EmitBox(b, V(0.0f, sillH * 0.5f, proj * 0.5f),
                V(p.width * 0.5f, sillH * 0.5f, hd + proj * 0.5f), 1, 1, 1, p.uvScale, p.uvOffset,
                false);
    } else {
        EmitBox(b, V(0.0f, sillH * 0.5f, 0.0f), V(winW * 0.5f, sillH * 0.5f, hd), 1, 1, 1,
                p.uvScale, p.uvOffset, false);
    }
    // Glazing bars (mullions) dividing the clear opening.
    const f32 glassY0 = sillH;                 // bottom of opening
    const f32 glassCy = sillH + winH * 0.5f;   // opening centre
    const f32 barT = std::min({0.05f, winW * 0.15f, winH * 0.15f});
    for (u32 i = 1; i <= p.mullionsX; ++i) {
        const f32 x = -winW * 0.5f + winW * static_cast<f32>(i) / static_cast<f32>(p.mullionsX + 1);
        EmitBox(b, V(x, glassCy, 0.0f), V(barT * 0.5f, winH * 0.5f, hd), 1, 1, 1, p.uvScale,
                p.uvOffset, false);
    }
    for (u32 i = 1; i <= p.mullionsY; ++i) {
        const f32 y = glassY0 + winH * static_cast<f32>(i) / static_cast<f32>(p.mullionsY + 1);
        EmitBox(b, V(0.0f, y, 0.0f), V(winW * 0.5f, barT * 0.5f, hd), 1, 1, 1, p.uvScale,
                p.uvOffset, false);
    }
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

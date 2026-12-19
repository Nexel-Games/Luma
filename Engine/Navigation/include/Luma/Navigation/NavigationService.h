#pragma once

#include <functional>
#include <vector>

#include "Luma/Math/Math.h"

namespace Luma::Navigation {

// Axis-aligned region used both for build requests and dynamic obstacles.  Navigation
// is currently generated over the X/Z plane; sampled cells retain the region's base Y.
struct Bounds {
    Math::Vec3 min{};
    Math::Vec3 max{};

    bool IsValid() const noexcept;
    bool Contains(Math::Vec3 point) const noexcept;
};

struct BuildSettings {
    Bounds bounds{};
    float cellSize = 50.0f;
    float agentRadius = 25.0f;
    // Adjacent samples separated by more than this cannot be traversed by a
    // walking agent. This is independent of slope classification: it rejects
    // cliffs and small vertical shelves that a centre-sampled slope can miss.
    float maxStepHeight = 0.35f;
    float maxWalkableSlopeDegrees = 45.0f;
    std::vector<Bounds> obstacles;
    // Scene-owned callers can supply a real walkable surface. The callback
    // receives the X/Z cell centre and returns its sampled world point/slope.
    // It is consumed synchronously during Rebuild; no scene data is retained.
    using SurfaceSampler = std::function<bool(float x, float z, Math::Vec3& point, float& slopeDegrees)>;
    SurfaceSampler surfaceSampler;
    struct Link {
        Math::Vec3 start{};
        Math::Vec3 end{};
        bool bidirectional = true;
        float traversalCost = 1.0f;
    };
    std::vector<Link> links;
};

struct Path {
    std::vector<Math::Vec3> points;
    float length = 0.0f;
    bool partial = false;

    explicit operator bool() const noexcept { return !points.empty(); }
};

struct DebugCell {
    Math::Vec3 center{};
    bool walkable = false;
    int x = 0;
    int z = 0;
};

// One convex polygon of the generated navigation mesh (a merged rectangle of
// walkable cells). Corners are in world space, CCW on the X/Z plane; used by the
// editor to visualize the navmesh and by tooling/tests to inspect the result.
struct DebugPoly {
    std::vector<Math::Vec3> corners;
    Math::Vec3 center{};
    int id = -1;
};

// A deterministic, thread-safe navigation data set. It owns no Scene state:
// callers supply build geometry (bounds, a walkable-surface sampler and obstacle
// volumes) and may rebuild it as collision extraction becomes available.
//
// Build pipeline: the walkable surface is rasterized into a cell grid (kept for
// the editor overlay and point queries), then merged into a convex-polygon
// navigation mesh — maximal rectangles of connected, near-coplanar cells joined
// by shared-edge portals. FindPath runs A* over the polygon graph and then
// string-pulls the corridor with a funnel, so paths cut straight across open
// polygons and hug corners instead of stepping cell-to-cell like a grid.
class NavigationService {
public:
    bool Rebuild(const BuildSettings& settings);
    Path FindPath(Math::Vec3 start, Math::Vec3 goal, bool allowPartial = true) const;
    bool ProjectPoint(Math::Vec3 point, Math::Vec3& projected) const;
    bool RandomReachablePoint(Math::Vec3 origin, float radius, unsigned int seed,
                              Math::Vec3& point) const;
    bool IsReachable(Math::Vec3 start, Math::Vec3 goal) const;

    void SetAreaCost(float cost);
    float AreaCost() const noexcept;
    bool IsBuilt() const noexcept;
    unsigned int Revision() const noexcept;
    std::vector<DebugCell> DebugCells() const;
    float CellSize() const noexcept { return m_cellSize; }

    // The convex polygons of the generated navmesh (empty before a build).
    std::vector<DebugPoly> DebugPolys() const;
    std::size_t PolygonCount() const noexcept { return m_polys.size(); }

private:
    bool IsWalkable(int x, int z) const noexcept;
    int Index(int x, int z) const noexcept;
    Math::Vec3 CellCenter(int x, int z) const noexcept;
    bool ToCell(Math::Vec3 point, int& x, int& z) const noexcept;
    bool NearestWalkable(Math::Vec3 point, int& x, int& z) const;

    // --- Polygon navmesh (built from the walkable grid) ---------------------
    struct Poly {
        int x0 = 0, z0 = 0, x1 = 0, z1 = 0;  // inclusive cell range (a rectangle)
        float height = 0.0f;                  // representative surface height
        Math::Vec3 center{};
    };
    struct Edge {
        int to = -1;            // destination polygon index
        Math::Vec3 a{}, b{};    // shared portal segment endpoints (world, X/Z)
        float cost = 0.0f;      // precomputed center-to-center (or link) cost
        bool isLink = false;    // off-mesh link (no portal; a/b are the link ends)
    };

    void BuildPolygons();
    void BuildLinks(const std::vector<BuildSettings::Link>& links);
    int PolyAt(Math::Vec3 point) const;          // containing polygon, else -1
    int NearestPoly(Math::Vec3 point) const;     // containing, else closest center
    float PolyHeightAt(int poly, Math::Vec3 point) const;

    Bounds m_bounds{};
    float m_cellSize = 50.0f;
    float m_maxStepHeight = 0.35f;
    float m_areaCost = 1.0f;
    int m_width = 0;
    int m_height = 0;
    unsigned int m_revision = 0;
    std::vector<unsigned char> m_walkable;
    std::vector<float> m_cellHeights;

    std::vector<Poly> m_polys;
    std::vector<std::vector<Edge>> m_polyEdges;   // adjacency per polygon
    std::vector<int> m_cellPoly;                  // cell index -> polygon id (-1 none)
};

// Per-world owner for generated navigation data.  Scene owns this object rather
// than sharing a process-global service, so editor, PIE and standalone worlds
// cannot leak paths or build state into one another.
class NavigationWorld {
public:
    NavigationService& Service() noexcept { return m_service; }
    const NavigationService& Service() const noexcept { return m_service; }

    bool RequestRebuild(const BuildSettings& settings) {
        m_buildPending = true;
        const bool result = m_service.Rebuild(settings);
        m_buildPending = false;
        m_dirty = !result;
        return result;
    }
    void MarkDirty() noexcept { m_dirty = true; }
    void CancelBuild() noexcept { m_buildPending = false; }
    void Clear() noexcept { m_service = {}; m_dirty = false; m_buildPending = false; }
    bool IsDirty() const noexcept { return m_dirty; }
    bool IsBuildPending() const noexcept { return m_buildPending; }

private:
    NavigationService m_service;
    bool m_dirty = false;
    bool m_buildPending = false;
};

}  // namespace Luma::Navigation

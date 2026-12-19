#include "Luma/Navigation/NavigationService.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <random>
#include <unordered_map>

namespace Luma::Navigation {
namespace {
constexpr float kEpsilon = 1e-4f;

float Distance(const Math::Vec3& a, const Math::Vec3& b) {
    const Math::Vec3 d = a - b;
    return std::sqrt(Math::Dot(d, d));
}

// Signed twice-area of triangle (a,b,c) projected on the X/Z plane. >0 means c is
// to the left of a->b (CCW). The core predicate of the funnel algorithm.
float TriArea2(const Math::Vec3& a, const Math::Vec3& b, const Math::Vec3& c) {
    return (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
}

bool SamePointXZ(const Math::Vec3& a, const Math::Vec3& b) {
    return std::fabs(a.x - b.x) < kEpsilon && std::fabs(a.z - b.z) < kEpsilon;
}

// Simple Stupid Funnel (Mononen): string-pulls a corridor given as an ordered
// list of left/right portal endpoints into the shortest list of corner points.
// portals[0] and portals.back() are the degenerate start/goal portals (l == r).
// Works on X/Z; Y of each emitted corner is taken from the portal it came from.
std::vector<Math::Vec3> Funnel(const std::vector<std::pair<Math::Vec3, Math::Vec3>>& portals) {
    std::vector<Math::Vec3> pts;
    if (portals.empty()) return pts;
    Math::Vec3 apex = portals.front().first;
    Math::Vec3 left = apex, right = apex;
    std::size_t apexIdx = 0, leftIdx = 0, rightIdx = 0;
    pts.push_back(apex);

    for (std::size_t i = 1; i < portals.size(); ++i) {
        const Math::Vec3 l = portals[i].first;
        const Math::Vec3 r = portals[i].second;

        // Update the right vertex.
        if (TriArea2(apex, right, r) <= 0.0f) {
            if (SamePointXZ(apex, right) || TriArea2(apex, left, r) > 0.0f) {
                right = r;
                rightIdx = i;
            } else {
                // Right over left: left becomes the new apex.
                if (!SamePointXZ(pts.back(), left)) pts.push_back(left);
                apex = left;
                apexIdx = leftIdx;
                left = apex;
                right = apex;
                leftIdx = apexIdx;
                rightIdx = apexIdx;
                i = apexIdx;
                continue;
            }
        }
        // Update the left vertex.
        if (TriArea2(apex, left, l) >= 0.0f) {
            if (SamePointXZ(apex, left) || TriArea2(apex, right, l) < 0.0f) {
                left = l;
                leftIdx = i;
            } else {
                if (!SamePointXZ(pts.back(), right)) pts.push_back(right);
                apex = right;
                apexIdx = rightIdx;
                left = apex;
                right = apex;
                leftIdx = apexIdx;
                rightIdx = apexIdx;
                i = apexIdx;
                continue;
            }
        }
    }
    const Math::Vec3 goal = portals.back().first;
    if (pts.empty() || !SamePointXZ(pts.back(), goal)) pts.push_back(goal);
    return pts;
}

}  // namespace

bool Bounds::IsValid() const noexcept {
    return max.x > min.x && max.y >= min.y && max.z > min.z;
}

bool Bounds::Contains(Math::Vec3 point) const noexcept {
    return point.x >= min.x && point.x <= max.x && point.y >= min.y && point.y <= max.y &&
           point.z >= min.z && point.z <= max.z;
}

bool NavigationService::Rebuild(const BuildSettings& settings) {
    if (!settings.bounds.IsValid() || settings.cellSize <= kEpsilon ||
        !std::isfinite(settings.maxStepHeight) || settings.maxStepHeight < 0.0f) return false;
    const int width = static_cast<int>(std::ceil((settings.bounds.max.x - settings.bounds.min.x) / settings.cellSize));
    const int height = static_cast<int>(std::ceil((settings.bounds.max.z - settings.bounds.min.z) / settings.cellSize));
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) return false;

    std::vector<unsigned char> walkable(static_cast<size_t>(width) * static_cast<size_t>(height), 1);
    std::vector<float> cellHeights(static_cast<size_t>(width) * static_cast<size_t>(height), settings.bounds.min.y);
    const float clearance = std::max(0.0f, settings.agentRadius);
    for (int z = 0; z < height; ++z) {
        for (int x = 0; x < width; ++x) {
            const Math::Vec3 point{settings.bounds.min.x + (static_cast<float>(x) + 0.5f) * settings.cellSize,
                                   settings.bounds.min.y,
                                   settings.bounds.min.z + (static_cast<float>(z) + 0.5f) * settings.cellSize};
            const size_t index = static_cast<size_t>(z) * width + x;
            if (settings.surfaceSampler) {
                Math::Vec3 surface;
                float slopeDegrees = 90.0f;
                if (!settings.surfaceSampler(point.x, point.z, surface, slopeDegrees) ||
                    !std::isfinite(surface.y) || !std::isfinite(slopeDegrees) ||
                    slopeDegrees > settings.maxWalkableSlopeDegrees) {
                    walkable[index] = 0;
                    continue;
                }
                cellHeights[index] = surface.y;
            }
            for (const Bounds& obstacle : settings.obstacles) {
                if (point.x >= obstacle.min.x - clearance && point.x <= obstacle.max.x + clearance &&
                    point.z >= obstacle.min.z - clearance && point.z <= obstacle.max.z + clearance) {
                    walkable[index] = 0;
                    break;
                }
            }
        }
    }

    m_bounds = settings.bounds;
    m_cellSize = settings.cellSize;
    m_maxStepHeight = settings.maxStepHeight;
    m_width = width;
    m_height = height;
    m_walkable = std::move(walkable);
    m_cellHeights = std::move(cellHeights);

    BuildPolygons();
    BuildLinks(settings.links);
    ++m_revision;
    return true;
}

// --- Grid helpers (kept for rasterization, point queries and the debug overlay) ---

bool NavigationService::IsWalkable(int x, int z) const noexcept {
    return x >= 0 && x < m_width && z >= 0 && z < m_height &&
           m_walkable[static_cast<size_t>(z) * m_width + x] != 0;
}

int NavigationService::Index(int x, int z) const noexcept { return z * m_width + x; }

Math::Vec3 NavigationService::CellCenter(int x, int z) const noexcept {
    const size_t index = static_cast<size_t>(z) * m_width + x;
    const float y = index < m_cellHeights.size() ? m_cellHeights[index] : m_bounds.min.y;
    return {m_bounds.min.x + (static_cast<float>(x) + 0.5f) * m_cellSize, y,
            m_bounds.min.z + (static_cast<float>(z) + 0.5f) * m_cellSize};
}

bool NavigationService::ToCell(Math::Vec3 point, int& x, int& z) const noexcept {
    if (!IsBuilt() || point.x < m_bounds.min.x || point.x > m_bounds.max.x ||
        point.z < m_bounds.min.z || point.z > m_bounds.max.z) return false;
    x = std::min(m_width - 1, static_cast<int>((point.x - m_bounds.min.x) / m_cellSize));
    z = std::min(m_height - 1, static_cast<int>((point.z - m_bounds.min.z) / m_cellSize));
    return true;
}

bool NavigationService::NearestWalkable(Math::Vec3 point, int& x, int& z) const {
    int originX = 0, originZ = 0;
    if (!ToCell(point, originX, originZ)) return false;
    const int limit = std::max(m_width, m_height);
    for (int radius = 0; radius < limit; ++radius) {
        for (int dz = -radius; dz <= radius; ++dz) for (int dx = -radius; dx <= radius; ++dx) {
            if (std::abs(dx) != radius && std::abs(dz) != radius) continue;
            const int candidateX = originX + dx, candidateZ = originZ + dz;
            if (IsWalkable(candidateX, candidateZ)) { x = candidateX; z = candidateZ; return true; }
        }
    }
    return false;
}

// --- Polygon navmesh build ------------------------------------------------------

void NavigationService::BuildPolygons() {
    m_polys.clear();
    m_polyEdges.clear();
    m_cellPoly.assign(static_cast<size_t>(m_width) * m_height, -1);
    if (m_width <= 0 || m_height <= 0) return;

    auto cellH = [&](int x, int z) -> float {
        const size_t i = static_cast<size_t>(z) * m_width + x;
        return i < m_cellHeights.size() ? m_cellHeights[i] : m_bounds.min.y;
    };

    // Greedy maximal rectangles of connected, near-coplanar, unassigned cells.
    for (int z = 0; z < m_height; ++z) {
        for (int x = 0; x < m_width; ++x) {
            const int idx = Index(x, z);
            if (!IsWalkable(x, z) || m_cellPoly[static_cast<size_t>(idx)] != -1) continue;
            const float baseH = cellH(x, z);

            int x1 = x;
            while (x1 + 1 < m_width && IsWalkable(x1 + 1, z) &&
                   m_cellPoly[static_cast<size_t>(Index(x1 + 1, z))] == -1 &&
                   std::fabs(cellH(x1 + 1, z) - baseH) <= m_maxStepHeight)
                ++x1;

            int z1 = z;
            bool grow = true;
            while (grow && z1 + 1 < m_height) {
                for (int xi = x; xi <= x1; ++xi) {
                    if (!IsWalkable(xi, z1 + 1) ||
                        m_cellPoly[static_cast<size_t>(Index(xi, z1 + 1))] != -1 ||
                        std::fabs(cellH(xi, z1 + 1) - baseH) > m_maxStepHeight) {
                        grow = false;
                        break;
                    }
                }
                if (grow) ++z1;
            }

            const int pid = static_cast<int>(m_polys.size());
            Poly p;
            p.x0 = x; p.z0 = z; p.x1 = x1; p.z1 = z1;
            double hsum = 0.0;
            int n = 0;
            for (int zz = z; zz <= z1; ++zz)
                for (int xx = x; xx <= x1; ++xx) {
                    m_cellPoly[static_cast<size_t>(Index(xx, zz))] = pid;
                    hsum += cellH(xx, zz);
                    ++n;
                }
            p.height = n ? static_cast<float>(hsum / n) : baseH;
            p.center = {m_bounds.min.x + (static_cast<float>(x + x1) * 0.5f + 0.5f) * m_cellSize,
                        p.height,
                        m_bounds.min.z + (static_cast<float>(z + z1) * 0.5f + 0.5f) * m_cellSize};
            m_polys.push_back(p);
        }
    }

    m_polyEdges.assign(m_polys.size(), {});
    auto addEdge = [&](int from, int to, Math::Vec3 a, Math::Vec3 b) {
        Edge e;
        e.to = to;
        e.a = a;
        e.b = b;
        e.cost = Distance(m_polys[static_cast<size_t>(from)].center,
                          m_polys[static_cast<size_t>(to)].center);
        m_polyEdges[static_cast<size_t>(from)].push_back(e);
    };

    // Portals: only scan each poly's +x and +z borders so every adjacency is
    // visited once; add the edge to both polygons (the portal is shared).
    for (int pid = 0; pid < static_cast<int>(m_polys.size()); ++pid) {
        const Poly& p = m_polys[static_cast<size_t>(pid)];
        const float portalY = p.height;

        // Right border (neighbors at column x1+1).
        if (p.x1 + 1 < m_width) {
            const int nx = p.x1 + 1;
            int z = p.z0;
            while (z <= p.z1) {
                const int nb = IsWalkable(nx, z) ? m_cellPoly[static_cast<size_t>(Index(nx, z))] : -1;
                if (nb < 0 || nb == pid ||
                    std::fabs(cellH(nx, z) - cellH(p.x1, z)) > m_maxStepHeight) {
                    ++z;
                    continue;
                }
                const int zStart = z;
                while (z <= p.z1 && IsWalkable(nx, z) &&
                       m_cellPoly[static_cast<size_t>(Index(nx, z))] == nb &&
                       std::fabs(cellH(nx, z) - cellH(p.x1, z)) <= m_maxStepHeight)
                    ++z;
                const int zEnd = z - 1;
                const float wx = m_bounds.min.x + static_cast<float>(nx) * m_cellSize;
                const float za = m_bounds.min.z + static_cast<float>(zStart) * m_cellSize;
                const float zb = m_bounds.min.z + static_cast<float>(zEnd + 1) * m_cellSize;
                const float y = (portalY + m_polys[static_cast<size_t>(nb)].height) * 0.5f;
                addEdge(pid, nb, {wx, y, za}, {wx, y, zb});
                addEdge(nb, pid, {wx, y, za}, {wx, y, zb});
            }
        }
        // Bottom border (neighbors at row z1+1).
        if (p.z1 + 1 < m_height) {
            const int nz = p.z1 + 1;
            int x = p.x0;
            while (x <= p.x1) {
                const int nb = IsWalkable(x, nz) ? m_cellPoly[static_cast<size_t>(Index(x, nz))] : -1;
                if (nb < 0 || nb == pid ||
                    std::fabs(cellH(x, nz) - cellH(x, p.z1)) > m_maxStepHeight) {
                    ++x;
                    continue;
                }
                const int xStart = x;
                while (x <= p.x1 && IsWalkable(x, nz) &&
                       m_cellPoly[static_cast<size_t>(Index(x, nz))] == nb &&
                       std::fabs(cellH(x, nz) - cellH(x, p.z1)) <= m_maxStepHeight)
                    ++x;
                const int xEnd = x - 1;
                const float wz = m_bounds.min.z + static_cast<float>(nz) * m_cellSize;
                const float xa = m_bounds.min.x + static_cast<float>(xStart) * m_cellSize;
                const float xb = m_bounds.min.x + static_cast<float>(xEnd + 1) * m_cellSize;
                const float y = (portalY + m_polys[static_cast<size_t>(nb)].height) * 0.5f;
                addEdge(pid, nb, {xa, y, wz}, {xb, y, wz});
                addEdge(nb, pid, {xa, y, wz}, {xb, y, wz});
            }
        }
    }
}

void NavigationService::BuildLinks(const std::vector<BuildSettings::Link>& links) {
    for (const BuildSettings::Link& link : links) {
        const int from = NearestPoly(link.start);
        const int to = NearestPoly(link.end);
        if (from < 0 || to < 0 || from == to) continue;
        const float cost = std::max(link.traversalCost, kEpsilon);
        Edge e;
        e.to = to;
        e.a = link.start;
        e.b = link.end;
        e.cost = cost;
        e.isLink = true;
        m_polyEdges[static_cast<size_t>(from)].push_back(e);
        if (link.bidirectional) {
            Edge back;
            back.to = from;
            back.a = link.end;
            back.b = link.start;
            back.cost = cost;
            back.isLink = true;
            m_polyEdges[static_cast<size_t>(to)].push_back(back);
        }
    }
}

int NavigationService::PolyAt(Math::Vec3 point) const {
    int x = 0, z = 0;
    if (!ToCell(point, x, z)) return -1;
    if (!IsWalkable(x, z)) return -1;
    const size_t i = static_cast<size_t>(Index(x, z));
    return i < m_cellPoly.size() ? m_cellPoly[i] : -1;
}

int NavigationService::NearestPoly(Math::Vec3 point) const {
    const int direct = PolyAt(point);
    if (direct >= 0) return direct;
    int x = 0, z = 0;
    if (NearestWalkable(point, x, z)) {
        const size_t i = static_cast<size_t>(Index(x, z));
        if (i < m_cellPoly.size() && m_cellPoly[i] >= 0) return m_cellPoly[i];
    }
    // Fallback: closest polygon centre.
    int best = -1;
    float bestDist = std::numeric_limits<float>::infinity();
    for (int pid = 0; pid < static_cast<int>(m_polys.size()); ++pid) {
        const float d = Distance(point, m_polys[static_cast<size_t>(pid)].center);
        if (d < bestDist) { bestDist = d; best = pid; }
    }
    return best;
}

float NavigationService::PolyHeightAt(int poly, Math::Vec3 point) const {
    if (poly < 0 || poly >= static_cast<int>(m_polys.size())) return point.y;
    (void)point;
    return m_polys[static_cast<size_t>(poly)].height;
}

// --- Pathfinding: polygon A* + funnel string-pulling ---------------------------

Path NavigationService::FindPath(Math::Vec3 start, Math::Vec3 goal, bool allowPartial) const {
    Path path;
    if (m_polys.empty()) return path;
    const int startPoly = NearestPoly(start);
    const int goalPoly = NearestPoly(goal);
    if (startPoly < 0 || goalPoly < 0) return path;

    const int count = static_cast<int>(m_polys.size());
    std::vector<float> cost(static_cast<size_t>(count), std::numeric_limits<float>::infinity());
    std::vector<int> previous(static_cast<size_t>(count), -1);
    const auto heuristic = [&](int p) {
        return Distance(m_polys[static_cast<size_t>(p)].center, m_polys[static_cast<size_t>(goalPoly)].center);
    };
    struct Open {
        float priority;
        int poly;
        bool operator<(const Open& o) const { return priority > o.priority; }
    };
    std::priority_queue<Open> open;
    cost[static_cast<size_t>(startPoly)] = 0.0f;
    open.push({heuristic(startPoly), startPoly});
    int best = startPoly;
    float bestH = heuristic(startPoly);

    while (!open.empty()) {
        const int current = open.top().poly;
        open.pop();
        if (current == goalPoly) { best = current; break; }
        const float h = heuristic(current);
        if (h < bestH) { bestH = h; best = current; }
        for (const Edge& e : m_polyEdges[static_cast<size_t>(current)]) {
            if (e.to < 0 || e.to >= count) continue;
            const float next = cost[static_cast<size_t>(current)] + e.cost * m_areaCost;
            if (next >= cost[static_cast<size_t>(e.to)]) continue;
            cost[static_cast<size_t>(e.to)] = next;
            previous[static_cast<size_t>(e.to)] = current;
            open.push({next + heuristic(e.to), e.to});
        }
    }

    const bool reached = (best == goalPoly);
    if (!reached && !allowPartial) return {};

    // Reconstruct the polygon corridor.
    std::vector<int> corridor;
    for (int p = best; p >= 0; p = previous[static_cast<size_t>(p)]) corridor.push_back(p);
    std::reverse(corridor.begin(), corridor.end());
    if (corridor.empty()) return {};

    const Math::Vec3 endPoint = reached ? goal : m_polys[static_cast<size_t>(best)].center;

    // Split the corridor at off-mesh links; funnel each contiguous run, then
    // stitch the link endpoints between runs.
    std::vector<Math::Vec3> waypoints;
    auto appendPoint = [&](const Math::Vec3& p) {
        if (waypoints.empty() || !SamePointXZ(waypoints.back(), p) ||
            std::fabs(waypoints.back().y - p.y) > kEpsilon)
            waypoints.push_back(p);
    };

    Math::Vec3 runStart = start;
    runStart.y = PolyHeightAt(corridor.front(), start);
    std::vector<std::pair<Math::Vec3, Math::Vec3>> portals;
    portals.push_back({runStart, runStart});

    for (size_t i = 0; i + 1 < corridor.size(); ++i) {
        const int a = corridor[i];
        const int b = corridor[i + 1];
        const Edge* edge = nullptr;
        for (const Edge& e : m_polyEdges[static_cast<size_t>(a)])
            if (e.to == b) { edge = &e; break; }
        if (edge == nullptr) continue;

        if (edge->isLink) {
            // Close this run at the link's start, funnel it, emit the link hop,
            // and begin a fresh funnel on the far side.
            Math::Vec3 linkStart = edge->a;
            portals.push_back({linkStart, linkStart});
            for (const Math::Vec3& w : Funnel(portals)) appendPoint(w);
            appendPoint(edge->a);
            appendPoint(edge->b);
            portals.clear();
            Math::Vec3 next = edge->b;
            portals.push_back({next, next});
        } else {
            // Order the portal endpoints left/right for the travel direction.
            const Math::Vec3 from = m_polys[static_cast<size_t>(a)].center;
            const Math::Vec3 to = m_polys[static_cast<size_t>(b)].center;
            const Math::Vec3 dir = to - from;
            const float sa = dir.x * (edge->a.z - from.z) - dir.z * (edge->a.x - from.x);
            const float sb = dir.x * (edge->b.z - from.z) - dir.z * (edge->b.x - from.x);
            // In X/Z with the funnel's TriArea2 convention, the right-hand portal
            // vertex is the one with the larger cross vs. the travel direction.
            const Math::Vec3 right = sa >= sb ? edge->a : edge->b;
            const Math::Vec3 left = sa >= sb ? edge->b : edge->a;
            portals.push_back({left, right});
        }
    }

    Math::Vec3 runGoal = endPoint;
    runGoal.y = PolyHeightAt(corridor.back(), endPoint);
    portals.push_back({runGoal, runGoal});
    for (const Math::Vec3& w : Funnel(portals)) appendPoint(w);

    if (waypoints.empty()) return {};
    waypoints.front() = start;
    if (reached) waypoints.back() = goal;

    path.points = std::move(waypoints);
    path.partial = !reached;
    for (size_t i = 1; i < path.points.size(); ++i)
        path.length += Distance(path.points[i - 1], path.points[i]);
    return path;
}

bool NavigationService::ProjectPoint(Math::Vec3 point, Math::Vec3& projected) const {
    int x, z;
    if (!NearestWalkable(point, x, z)) return false;
    projected = CellCenter(x, z);
    return true;
}

bool NavigationService::RandomReachablePoint(Math::Vec3 origin, float radius, unsigned int seed, Math::Vec3& point) const {
    int ox, oz;
    if (!NearestWalkable(origin, ox, oz) || radius < 0.0f) return false;
    std::vector<int> candidates;
    for (int z = 0; z < m_height; ++z) for (int x = 0; x < m_width; ++x)
        if (IsWalkable(x, z) && Distance(CellCenter(x, z), CellCenter(ox, oz)) <= radius)
            candidates.push_back(Index(x, z));
    if (candidates.empty()) return false;
    std::mt19937 generator(seed);
    const int cell = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(generator)];
    point = CellCenter(cell % m_width, cell / m_width);
    return true;
}

bool NavigationService::IsReachable(Math::Vec3 start, Math::Vec3 goal) const { return static_cast<bool>(FindPath(start, goal, false)); }
void NavigationService::SetAreaCost(float cost) { m_areaCost = std::max(cost, kEpsilon); }
float NavigationService::AreaCost() const noexcept { return m_areaCost; }
bool NavigationService::IsBuilt() const noexcept { return m_width > 0 && m_height > 0 && !m_walkable.empty(); }
unsigned int NavigationService::Revision() const noexcept { return m_revision; }

std::vector<DebugCell> NavigationService::DebugCells() const {
    std::vector<DebugCell> cells;
    cells.reserve(m_walkable.size());
    for (int z = 0; z < m_height; ++z) for (int x = 0; x < m_width; ++x)
        cells.push_back({CellCenter(x, z), IsWalkable(x, z), x, z});
    return cells;
}

std::vector<DebugPoly> NavigationService::DebugPolys() const {
    std::vector<DebugPoly> out;
    out.reserve(m_polys.size());
    for (int pid = 0; pid < static_cast<int>(m_polys.size()); ++pid) {
        const Poly& p = m_polys[static_cast<size_t>(pid)];
        const float x0 = m_bounds.min.x + static_cast<float>(p.x0) * m_cellSize;
        const float x1 = m_bounds.min.x + static_cast<float>(p.x1 + 1) * m_cellSize;
        const float z0 = m_bounds.min.z + static_cast<float>(p.z0) * m_cellSize;
        const float z1 = m_bounds.min.z + static_cast<float>(p.z1 + 1) * m_cellSize;
        const float y = p.height;
        DebugPoly dp;
        dp.id = pid;
        dp.center = p.center;
        dp.corners = {{x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}};  // CCW on X/Z
        out.push_back(std::move(dp));
    }
    return out;
}

}  // namespace Luma::Navigation

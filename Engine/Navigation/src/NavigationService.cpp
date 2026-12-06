#include "Luma/Navigation/NavigationService.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <random>

namespace Luma::Navigation {
namespace {
constexpr float kEpsilon = 1e-4f;

float Distance(const Math::Vec3& a, const Math::Vec3& b) {
    const Math::Vec3 d = a - b;
    return std::sqrt(Math::Dot(d, d));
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
    m_linkEdges.assign(m_walkable.size(), {});
    for (const BuildSettings::Link& link : settings.links) {
        int startX = 0, startZ = 0, endX = 0, endZ = 0;
        if (!NearestWalkable(link.start, startX, startZ) || !NearestWalkable(link.end, endX, endZ)) continue;
        const int start = Index(startX, startZ);
        const int end = Index(endX, endZ);
        if (start == end) continue;
        const float cost = std::max(link.traversalCost, kEpsilon);
        m_linkEdges[static_cast<size_t>(start)].push_back({end, cost});
        if (link.bidirectional) m_linkEdges[static_cast<size_t>(end)].push_back({start, cost});
    }
    ++m_revision;
    return true;
}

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

Path NavigationService::FindPath(Math::Vec3 start, Math::Vec3 goal, bool allowPartial) const {
    Path path;
    int startX, startZ, goalX, goalZ;
    if (!NearestWalkable(start, startX, startZ) || !NearestWalkable(goal, goalX, goalZ)) return path;
    const int startIndex = Index(startX, startZ), goalIndex = Index(goalX, goalZ);
    const int count = m_width * m_height;
    std::vector<float> cost(static_cast<size_t>(count), std::numeric_limits<float>::infinity());
    std::vector<int> previous(static_cast<size_t>(count), -1);
    struct Open { float priority; int index; bool operator<(const Open& other) const { return priority > other.priority; } };
    std::priority_queue<Open> open;
    cost[startIndex] = 0.0f;
    open.push({0.0f, startIndex});
    int best = startIndex;
    const auto heuristic = [&](int index) { return Distance(CellCenter(index % m_width, index / m_width), CellCenter(goalX, goalZ)); };
    constexpr int directions[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};
    while (!open.empty()) {
        const int current = open.top().index; open.pop();
        if (current == goalIndex) { best = current; break; }
        if (heuristic(current) < heuristic(best)) best = current;
        const int x = current % m_width, z = current / m_width;
        for (const auto& direction : directions) {
            const int nx = x + direction[0], nz = z + direction[1];
            if (!IsWalkable(nx, nz)) continue;
            if (std::fabs(CellCenter(x, z).y - CellCenter(nx, nz).y) > m_maxStepHeight) continue;
            // No diagonal corner cutting through two blocked cells.
            if (direction[0] && direction[1] && (!IsWalkable(x + direction[0], z) || !IsWalkable(x, z + direction[1]))) continue;
            const int next = Index(nx, nz);
            const float step = (direction[0] && direction[1] ? 1.41421356f : 1.0f) * m_cellSize * m_areaCost;
            if (cost[current] + step >= cost[next]) continue;
            cost[next] = cost[current] + step;
            previous[next] = current;
            open.push({cost[next] + heuristic(next), next});
        }
        for (const LinkEdge& edge : m_linkEdges[static_cast<size_t>(current)]) {
            if (edge.destination < 0 || edge.destination >= count) continue;
            if (cost[current] + edge.cost >= cost[edge.destination]) continue;
            cost[edge.destination] = cost[current] + edge.cost;
            previous[edge.destination] = current;
            open.push({cost[edge.destination] + heuristic(edge.destination), edge.destination});
        }
    }
    if (best != goalIndex && !allowPartial) return {};
    for (int current = best; current >= 0; current = previous[current]) path.points.push_back(CellCenter(current % m_width, current / m_width));
    std::reverse(path.points.begin(), path.points.end());
    if (path.points.empty()) return {};
    path.points.front() = start;
    if (best == goalIndex) path.points.back() = goal; else path.partial = true;
    for (size_t i = 1; i < path.points.size(); ++i) path.length += Distance(path.points[i - 1], path.points[i]);
    return path;
}

bool NavigationService::ProjectPoint(Math::Vec3 point, Math::Vec3& projected) const {
    int x, z; if (!NearestWalkable(point, x, z)) return false; projected = CellCenter(x, z); return true;
}

bool NavigationService::RandomReachablePoint(Math::Vec3 origin, float radius, unsigned int seed, Math::Vec3& point) const {
    int ox, oz; if (!NearestWalkable(origin, ox, oz) || radius < 0.0f) return false;
    std::vector<int> candidates;
    for (int z = 0; z < m_height; ++z) for (int x = 0; x < m_width; ++x) if (IsWalkable(x, z) && Distance(CellCenter(x, z), CellCenter(ox, oz)) <= radius) candidates.push_back(Index(x, z));
    if (candidates.empty()) return false;
    std::mt19937 generator(seed); const int cell = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(generator)];
    point = CellCenter(cell % m_width, cell / m_width); return true;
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

}  // namespace Luma::Navigation

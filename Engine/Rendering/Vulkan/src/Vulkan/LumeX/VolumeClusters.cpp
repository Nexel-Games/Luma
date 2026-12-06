#include "Vulkan/LumeX/VolumeClusters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <unordered_map>

namespace Luma {

namespace {

struct Group {
    Math::Vec3 bmin;
    Math::Vec3 bmax;
    std::vector<u32> particles;
};

f32 MaxSpan(const Math::Vec3& a, const Math::Vec3& b) {
    return std::max({b.x - a.x, b.y - a.y, b.z - a.z});
}

bool Overlaps(const Group& a, const Group& b) {
    return a.bmin.x <= b.bmax.x && b.bmin.x <= a.bmax.x &&
           a.bmin.y <= b.bmax.y && b.bmin.y <= a.bmax.y &&
           a.bmin.z <= b.bmax.z && b.bmin.z <= a.bmax.z;
}

void MergeInto(Group& dst, Group& src) {
    dst.bmin = {std::min(dst.bmin.x, src.bmin.x), std::min(dst.bmin.y, src.bmin.y),
                std::min(dst.bmin.z, src.bmin.z)};
    dst.bmax = {std::max(dst.bmax.x, src.bmax.x), std::max(dst.bmax.y, src.bmax.y),
                std::max(dst.bmax.z, src.bmax.z)};
    dst.particles.insert(dst.particles.end(), src.particles.begin(), src.particles.end());
    src.particles.clear();
}

struct DisjointSet {
    std::vector<u32> parent;
    explicit DisjointSet(usize n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
    u32 Find(u32 x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void Unite(u32 a, u32 b) {
        a = Find(a);
        b = Find(b);
        if (a != b) parent[std::max(a, b)] = std::min(a, b);
    }
};

u64 CellKey(i32 x, i32 y, i32 z) {
    constexpr u64 kMask = (1ull << 21) - 1ull;
    return ((static_cast<u64>(static_cast<u32>(x)) & kMask) << 42) |
           ((static_cast<u64>(static_cast<u32>(y)) & kMask) << 21) |
           (static_cast<u64>(static_cast<u32>(z)) & kMask);
}

// Connected groups of particles whose `cell`-sized cells touch.
std::vector<Group> ConnectedGroups(const Math::Vec3* centers, const Math::Vec3* extents, u32 count,
                                   f32 cell) {
    const f32 inv = 1.0f / cell;
    std::unordered_map<u64, u32> cellIndex;
    cellIndex.reserve(count);
    std::vector<u32> particleCell(count);
    std::vector<std::array<i32, 3>> cellCoords;
    for (u32 i = 0; i < count; ++i) {
        const i32 cx = static_cast<i32>(std::floor(centers[i].x * inv));
        const i32 cy = static_cast<i32>(std::floor(centers[i].y * inv));
        const i32 cz = static_cast<i32>(std::floor(centers[i].z * inv));
        const auto [it, inserted] =
            cellIndex.try_emplace(CellKey(cx, cy, cz), static_cast<u32>(cellCoords.size()));
        if (inserted) cellCoords.push_back({cx, cy, cz});
        particleCell[i] = it->second;
    }

    DisjointSet sets(cellCoords.size());
    for (u32 c = 0; c < cellCoords.size(); ++c) {
        const auto& p = cellCoords[c];
        for (i32 dz = -1; dz <= 1; ++dz)
            for (i32 dy = -1; dy <= 1; ++dy)
                for (i32 dx = -1; dx <= 1; ++dx) {
                    const auto it = cellIndex.find(CellKey(p[0] + dx, p[1] + dy, p[2] + dz));
                    if (it != cellIndex.end()) sets.Unite(c, it->second);
                }
    }

    std::unordered_map<u32, u32> rootGroup;
    std::vector<Group> groups;
    for (u32 i = 0; i < count; ++i) {
        const u32 root = sets.Find(particleCell[i]);
        const auto [it, inserted] = rootGroup.try_emplace(root, static_cast<u32>(groups.size()));
        const Math::Vec3 lo = centers[i] - extents[i];
        const Math::Vec3 hi = centers[i] + extents[i];
        if (inserted) {
            groups.push_back({lo, hi, {}});
        } else {
            Group& g = groups[it->second];
            g.bmin = {std::min(g.bmin.x, lo.x), std::min(g.bmin.y, lo.y), std::min(g.bmin.z, lo.z)};
            g.bmax = {std::max(g.bmax.x, hi.x), std::max(g.bmax.y, hi.y), std::max(g.bmax.z, hi.z)};
        }
        groups[it->second].particles.push_back(i);
    }
    return groups;
}

}  // namespace

std::vector<VolumeCluster> BuildVolumeClusters(const Math::Vec3* centers, const Math::Vec3* extents,
                                               u32 count, u32 maxClusters, f32 linkDistance) {
    std::vector<VolumeCluster> out;
    if (count == 0 || centers == nullptr || extents == nullptr) return out;
    maxClusters = std::max(1u, maxClusters);

    // Sparse particle sets can fragment into many groups; coarsen the link
    // distance until the pairwise merge below stays cheap.
    constexpr usize kMaxGroups = 64;
    f32 cell = std::max(0.05f, linkDistance);
    std::vector<Group> groups = ConnectedGroups(centers, extents, count, cell);
    while (groups.size() > kMaxGroups) {
        cell *= 2.0f;
        groups = ConnectedGroups(centers, extents, count, cell);
    }

    auto compact = [&]() {
        groups.erase(std::remove_if(groups.begin(), groups.end(),
                                    [](const Group& g) { return g.particles.empty(); }),
                     groups.end());
    };

    // Overlapping volumes must become one (they could not be sorted back to
    // front); a budget merge can create new overlaps, so repeat both.
    for (;;) {
        for (bool merged = true; merged;) {
            merged = false;
            for (usize a = 0; a < groups.size() && !merged; ++a) {
                for (usize b = a + 1; b < groups.size(); ++b) {
                    if (Overlaps(groups[a], groups[b])) {
                        MergeInto(groups[a], groups[b]);
                        compact();
                        merged = true;
                        break;
                    }
                }
            }
        }

        // Respect the volume budget: merge the pair whose merged grid is smallest.
        if (groups.size() <= maxClusters) break;

        usize bestA = 0, bestB = 1;
        f32 best = std::numeric_limits<f32>::max();
        for (usize a = 0; a < groups.size(); ++a) {
            for (usize b = a + 1; b < groups.size(); ++b) {
                const Math::Vec3 lo{std::min(groups[a].bmin.x, groups[b].bmin.x),
                                    std::min(groups[a].bmin.y, groups[b].bmin.y),
                                    std::min(groups[a].bmin.z, groups[b].bmin.z)};
                const Math::Vec3 hi{std::max(groups[a].bmax.x, groups[b].bmax.x),
                                    std::max(groups[a].bmax.y, groups[b].bmax.y),
                                    std::max(groups[a].bmax.z, groups[b].bmax.z)};
                const f32 span = MaxSpan(lo, hi);
                if (span < best) {
                    best = span;
                    bestA = a;
                    bestB = b;
                }
            }
        }
        MergeInto(groups[bestA], groups[bestB]);
        compact();
    }

    out.reserve(groups.size());
    for (auto& g : groups) {
        std::sort(g.particles.begin(), g.particles.end());
        out.push_back({g.bmin, g.bmax, std::move(g.particles)});
    }
    std::sort(out.begin(), out.end(), [](const VolumeCluster& a, const VolumeCluster& b) {
        return a.particles.front() < b.particles.front();
    });
    return out;
}

}  // namespace Luma

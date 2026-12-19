// Tests for the polygon navmesh + funnel that distinguish it from a grid: open
// areas merge into few polygons and yield near-straight paths, obstacle detours
// are string-pulled to hug corners (not stepped cell-to-cell), and the mesh is
// inspectable via DebugPolys while the grid overlay (DebugCells) is retained.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>

#include "Luma/Navigation/NavigationService.h"

using namespace Luma;
using namespace Luma::Navigation;

namespace {
BuildSettings FlatField() {
    BuildSettings s;
    s.bounds = {{0, 0, 0}, {1000, 10, 1000}};
    s.cellSize = 50.0f;  // 20x20 grid
    s.agentRadius = 0.0f;
    s.maxStepHeight = 1.0f;
    s.surfaceSampler = [](float, float, Math::Vec3& p, float& slope) {
        p = {0, 0, 0};
        slope = 0.0f;
        return true;
    };
    return s;
}
float Dist2D(Math::Vec3 a, Math::Vec3 b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
}  // namespace

TEST_CASE("Open ground merges into one polygon and paths run straight", "[navigation][navmesh]") {
    NavigationService nav;
    REQUIRE(nav.Rebuild(FlatField()));
    CHECK(nav.PolygonCount() == 1);              // 400 cells merged into 1 convex polygon
    CHECK(nav.DebugCells().size() == 400);       // grid overlay retained for the editor
    CHECK(nav.DebugPolys().size() == 1);

    const Path p = nav.FindPath({25, 0, 25}, {975, 0, 975});
    REQUIRE(p);
    CHECK_FALSE(p.partial);
    CHECK(p.points.size() <= 3);                 // start + goal (no grid zigzag)
    const float straight = Dist2D({25, 0, 25}, {975, 0, 975});
    CHECK(p.length == Catch::Approx(straight).epsilon(0.02));
}

TEST_CASE("Funnel string-pulls around an obstacle, hugging its corners", "[navigation][navmesh]") {
    NavigationService nav;
    BuildSettings s = FlatField();
    s.obstacles.push_back({{450, 0, 0}, {550, 10, 700}});  // wall with a gap to the north
    REQUIRE(nav.Rebuild(s));
    CHECK(nav.PolygonCount() >= 3);

    const Path p = nav.FindPath({100, 0, 100}, {900, 0, 100});
    REQUIRE(p);
    CHECK_FALSE(p.partial);
    CHECK(p.points.size() < 8);                  // a few corners, not ~cell count
    const float straight = Dist2D({100, 0, 100}, {900, 0, 100});
    CHECK(p.length > straight * 1.2f);           // real detour

    bool hugsCorner = false;
    for (const Math::Vec3& w : p.points)
        if (w.x > 430 && w.x < 620 && w.z > 640 && w.z < 820) hugsCorner = true;
    CHECK(hugsCorner);                           // a waypoint sits at the wall's top corner
}

TEST_CASE("A full wall blocks, a link reconnects", "[navigation][navmesh]") {
    NavigationService nav;
    BuildSettings s = FlatField();
    s.obstacles.push_back({{450, 0, 0}, {550, 10, 1000}});  // spans the whole field
    REQUIRE(nav.Rebuild(s));
    CHECK_FALSE(nav.IsReachable({100, 0, 500}, {900, 0, 500}));
    CHECK(nav.FindPath({100, 0, 500}, {900, 0, 500}, true).partial);
    CHECK_FALSE(static_cast<bool>(nav.FindPath({100, 0, 500}, {900, 0, 500}, false)));

    s.links.push_back({{400, 0, 500}, {600, 0, 500}, true, 1.0f});
    REQUIRE(nav.Rebuild(s));
    CHECK(nav.IsReachable({100, 0, 500}, {900, 0, 500}));
    const Path p = nav.FindPath({100, 0, 500}, {900, 0, 500});
    bool start = false, end = false;
    for (const Math::Vec3& w : p.points) {
        if (Dist2D(w, {400, 0, 500}) < 1.0f) start = true;
        if (Dist2D(w, {600, 0, 500}) < 1.0f) end = true;
    }
    CHECK((start && end));                       // the path hops across the link
}

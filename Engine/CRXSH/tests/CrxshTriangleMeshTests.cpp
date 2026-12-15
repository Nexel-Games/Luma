// CRXSH triangle-mesh (concave) collider tests: BVH build/query, ray
// intersection, and convex-vs-triangle-mesh narrowphase. These guard the
// capability that distinguishes a triangle mesh from a convex hull — concave
// interiors collide correctly instead of as a solid hull.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <Luma/CRXSH/Collision/Narrowphase.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Queries/Raycast.hpp>

#include <cmath>
#include <memory>

using namespace Luma::CRXSH;
using Luma::CRXSH::Math::Transform;
using Luma::CRXSH::Math::Vec3;
using Catch::Matchers::WithinAbs;

namespace {

// Open-top container: floor at y=0, four walls up to y=h, interior half-size e.
std::shared_ptr<Collision::TriangleMeshData> makeContainer(float e = 2.0f, float h = 2.0f) {
    auto d = std::make_shared<Collision::TriangleMeshData>();
    const Vec3 v[8] = {
        {-e, 0, -e}, {e, 0, -e}, {e, 0, e}, {-e, 0, e},
        {-e, h, -e}, {e, h, -e}, {e, h, e}, {-e, h, e},
    };
    for (const auto& p : v) d->vertices.push_back(p);
    auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t dd) {
        d->indices.insert(d->indices.end(), {a, b, c, a, c, dd});
    };
    quad(0, 1, 2, 3);  // floor
    quad(0, 4, 5, 1);  // -z wall
    quad(1, 5, 6, 2);  // +x wall
    quad(2, 6, 7, 3);  // +z wall
    quad(3, 7, 4, 0);  // -x wall
    d->build();
    return d;
}

Collision::ColliderDesc meshCollider(std::shared_ptr<Collision::TriangleMeshData> d) {
    Collision::ColliderDesc c;
    c.shape = Collision::TriangleMeshShape{std::move(d)};
    return c;
}

Collision::ColliderDesc sphereCollider(float r) {
    Collision::ColliderDesc c;
    c.shape = Collision::SphereShape{r};
    return c;
}

}  // namespace

TEST_CASE("Triangle mesh BVH builds over all triangles", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    REQUIRE(mesh->valid());
    REQUIRE(mesh->triangleCount() == 10);
    REQUIRE_FALSE(mesh->nodes.empty());
    REQUIRE(mesh->order.size() == 10);
    CHECK_THAT(mesh->bounds.min.y, WithinAbs(0.0f, 1e-4f));
    CHECK_THAT(mesh->bounds.max.y, WithinAbs(2.0f, 1e-4f));
}

TEST_CASE("Triangle mesh AABB query returns only overlapping triangles", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    Math::AABB box{Vec3{-0.5f, -0.1f, -0.5f}, Vec3{0.5f, 0.1f, 0.5f}};
    std::vector<uint32_t> tris;
    mesh->queryAABB(box, tris);
    REQUIRE_FALSE(tris.empty());
    bool floor = false, farWall = false;
    for (uint32_t t : tris) {
        if (t == 0 || t == 1) floor = true;     // floor triangles
        if (t == 4 || t == 5) farWall = true;   // +x wall triangles
    }
    CHECK(floor);
    CHECK_FALSE(farWall);  // a centred box must not pull in the far wall
}

TEST_CASE("Triangle mesh raycast hits the nearest surface", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    Collision::ColliderDesc col = meshCollider(mesh);

    Queries::Ray ray;
    ray.origin = Vec3{0, 5, 0};
    ray.direction = Vec3{0, -1, 0};
    ray.maxDistance = 100.0f;
    Queries::RaycastHit hit;
    REQUIRE(Queries::Raycaster::intersectCollider(ray, col, Transform::identity(), hit));
    CHECK(hit.hasHit);
    CHECK_THAT(hit.distance, WithinAbs(5.0f, 1e-3f));  // floor at y=0
    CHECK(hit.normal.y > 0.9f);                        // faces the ray origin

    SECTION("a ray that misses the mesh reports no hit") {
        Queries::Ray miss;
        miss.origin = Vec3{100, 5, 0};
        miss.direction = Vec3{0, -1, 0};
        miss.maxDistance = 100.0f;
        Queries::RaycastHit h2;
        CHECK_FALSE(Queries::Raycaster::intersectCollider(miss, col, Transform::identity(), h2));
    }
}

TEST_CASE("Sphere penetrating a triangle-mesh floor produces a contact", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    Collision::ContactManifold m;
    // Centre y=0.2, r=0.3 -> bottom 0.1 below the floor.
    const bool hit = Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{0, 0.2f, 0}}, meshCollider(mesh), Transform::identity(), m);
    REQUIRE(hit);
    REQUIRE(m.hasContact());
    CHECK(m.points[0].normal.y < -0.5f);              // A(sphere)->B(mesh): into the floor
    CHECK(m.points[0].penetrationDepth > 0.05f);
}

TEST_CASE("A concave triangle mesh is hollow, unlike its convex hull", "[crxsh][trimesh]") {
    auto mesh = makeContainer();

    // A sphere floating in the hollow centre touches no triangle.
    Collision::ContactManifold hollow;
    const bool hollowHit = Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{0, 1.0f, 0}}, meshCollider(mesh), Transform::identity(), hollow);
    CHECK_FALSE(hollowHit);
    CHECK_FALSE(hollow.hasContact());

    // The convex hull of the SAME vertices is solid, so it DOES contain it.
    Collision::ConvexShape hull;
    for (const auto& p : mesh->vertices) hull.points.push_back(p);
    Collision::ColliderDesc hullCol;
    hullCol.shape = hull;
    Collision::ContactManifold solid;
    const bool solidHit = Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{0, 1.0f, 0}}, hullCol, Transform::identity(), solid);
    CHECK(solidHit);
    CHECK(solid.hasContact());
}

TEST_CASE("Sphere collides with an interior wall of a triangle mesh", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    Collision::ContactManifold m;
    // Just inside the +x wall (x=2), mid-height.
    const bool hit = Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{1.85f, 1.0f, 0}}, meshCollider(mesh), Transform::identity(), m);
    REQUIRE(hit);
    REQUIRE(m.hasContact());
    CHECK(std::fabs(m.points[0].normal.x) > 0.5f);  // normal mostly along x
}

TEST_CASE("Triangle-mesh collision honors the body transform", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    // Translate the whole container +10 in x. A sphere penetrating the floor at
    // the translated location collides; the same sphere at the origin does not.
    const Transform moved{Vec3{10.0f, 0.0f, 0.0f}};

    Collision::ContactManifold atMoved;
    CHECK(Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{10.0f, 0.2f, 0.0f}}, meshCollider(mesh), moved, atMoved));

    Collision::ContactManifold atOrigin;
    CHECK_FALSE(Collision::Narrowphase::testCollision(
        sphereCollider(0.3f), Transform{Vec3{0.0f, 0.2f, 0.0f}}, meshCollider(mesh), moved, atOrigin));
}

TEST_CASE("Triangle mesh and heightfield (both static) do not contact", "[crxsh][trimesh]") {
    auto mesh = makeContainer();
    auto hf = std::make_shared<Collision::HeightfieldData>();
    hf->samplesX = 2;
    hf->samplesZ = 2;
    hf->spacingX = 1.0f;
    hf->spacingZ = 1.0f;
    hf->heights = {0.0f, 0.0f, 0.0f, 0.0f};
    hf->updateBounds();
    Collision::ColliderDesc hfCol;
    hfCol.shape = Collision::HeightfieldShape{hf};

    Collision::ContactManifold m;
    // Must simply not crash and report no contact (both are static geometry).
    CHECK_FALSE(Collision::Narrowphase::testCollision(
        meshCollider(mesh), Transform::identity(), hfCol, Transform::identity(), m));
}

#include <gtest/gtest.h>
#include <cmath>
#include <utility>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Collision/Narrowphase.hpp>
#include <Luma/CRXSH/Collision/Broadphase.hpp>
#include <Luma/CRXSH/Queries/Raycast.hpp>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Collision;
using namespace Luma::CRXSH::Queries;

TEST(CollisionNarrowphaseTest, SphereSphereOverlap) {
    SphereShape sA{1.0f};
    SphereShape sB{1.0f};

    Math::Transform tA{Math::Vec3{0.0f, 0.0f, 0.0f}};
    Math::Transform tB{Math::Vec3{1.5f, 0.0f, 0.0f}}; // Overlap by 0.5

    ContactManifold manifold;
    EXPECT_TRUE(Narrowphase::testSphereSphere(sA, tA, sB, tB, manifold));
    ASSERT_TRUE(manifold.hasContact());
    EXPECT_NEAR(manifold.points[0].penetrationDepth, 0.5f, 1e-4f);
    EXPECT_NEAR(manifold.points[0].normal.x, 1.0f, 1e-4f);

    // Non-overlapping
    Math::Transform tFar{Math::Vec3{3.0f, 0.0f, 0.0f}};
    manifold.clear();
    EXPECT_FALSE(Narrowphase::testSphereSphere(sA, tA, sB, tFar, manifold));
}

TEST(CollisionNarrowphaseTest, SpherePlaneContact) {
    SphereShape sphere{0.5f};
    PlaneShape plane{Math::Vec3::up(), 0.0f}; // Plane at y = 0

    Math::Transform sphereTrans{Math::Vec3{0.0f, 0.2f, 0.0f}}; // Center at 0.2, bottom at -0.3
    Math::Transform planeTrans{Math::Vec3::zero()};

    ContactManifold manifold;
    EXPECT_TRUE(Narrowphase::testSpherePlane(sphere, sphereTrans, plane, planeTrans, manifold));
    ASSERT_TRUE(manifold.hasContact());
    EXPECT_NEAR(manifold.points[0].penetrationDepth, 0.3f, 1e-4f);
    EXPECT_NEAR(manifold.points[0].normal.y, -1.0f, 1e-4f); // Points from sphere towards plane
}

TEST(CollisionNarrowphaseTest, SphereBoxContact) {
    SphereShape sphere{0.5f};
    BoxShape box{Math::Vec3{1.0f, 1.0f, 1.0f}};

    Math::Transform sphereTrans{Math::Vec3{1.3f, 0.0f, 0.0f}}; // Overlaps box face at x = 1.0 by 0.2
    Math::Transform boxTrans{Math::Vec3::zero()};

    ContactManifold manifold;
    EXPECT_TRUE(Narrowphase::testSphereBox(sphere, sphereTrans, box, boxTrans, manifold));
    ASSERT_TRUE(manifold.hasContact());
    EXPECT_NEAR(manifold.points[0].penetrationDepth, 0.2f, 1e-4f);
}

TEST(CollisionNarrowphaseTest, BoxPlaneContactCorners) {
    BoxShape box{Math::Vec3{0.5f, 0.5f, 0.5f}};
    PlaneShape plane{Math::Vec3::up(), 0.0f};

    // Box centered at y = 0.3; bottom 4 corners are at y = -0.2 (penetrating by 0.2)
    Math::Transform boxTrans{Math::Vec3{0.0f, 0.3f, 0.0f}};
    Math::Transform planeTrans{Math::Vec3::zero()};

    ContactManifold manifold;
    EXPECT_TRUE(Narrowphase::testBoxPlane(box, boxTrans, plane, planeTrans, manifold));
    ASSERT_TRUE(manifold.hasContact());
    EXPECT_EQ(manifold.pointCount, 4);
    for (uint8_t i = 0; i < manifold.pointCount; ++i) {
        EXPECT_NEAR(manifold.points[i].penetrationDepth, 0.2f, 1e-4f);
    }
}

TEST(CollisionNarrowphaseTest, BoxBoxSAT) {
    BoxShape bA{Math::Vec3{1.0f, 1.0f, 1.0f}};
    BoxShape bB{Math::Vec3{1.0f, 1.0f, 1.0f}};

    Math::Transform tA{Math::Vec3{0.0f, 0.0f, 0.0f}};
    Math::Transform tB{Math::Vec3{1.8f, 0.0f, 0.0f}}; // Overlaps by 0.2 along X

    ContactManifold manifold;
    EXPECT_TRUE(Narrowphase::testBoxBox(bA, tA, bB, tB, manifold));
    ASSERT_TRUE(manifold.hasContact());
    EXPECT_NEAR(manifold.points[0].penetrationDepth, 0.2f, 1e-4f);

    // Separated along X
    Math::Transform tSeparated{Math::Vec3{2.5f, 0.0f, 0.0f}};
    manifold.clear();
    EXPECT_FALSE(Narrowphase::testBoxBox(bA, tA, bB, tSeparated, manifold));
}

namespace {
// A convex hull of a box with the given half extents (8 corners, local space).
ConvexShape makeConvexBox(float hx, float hy, float hz) {
    ConvexShape c;
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                c.points.push_back(Math::Vec3{hx * sx, hy * sy, hz * sz});
    return c;
}
ColliderDesc makeDesc(ShapeData shape) {
    ColliderDesc d;
    d.shape = std::move(shape);
    return d;
}
}  // namespace

TEST(CollisionNarrowphaseTest, ConvexVsBoxPenetration) {
    ColliderDesc a = makeDesc(makeConvexBox(0.5f, 0.5f, 0.5f));
    ColliderDesc b = makeDesc(BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}});
    Math::Transform tA{Math::Vec3{0.9f, 0.0f, 0.0f}};  // convex spans 0.4..1.4
    Math::Transform tB{Math::Vec3::zero()};            // box spans -0.5..0.5 -> overlap 0.1

    ContactManifold m;
    EXPECT_TRUE(Narrowphase::testCollision(a, tA, b, tB, m));
    ASSERT_TRUE(m.hasContact());
    EXPECT_GT(m.points[0].penetrationDepth, 0.0f);
    EXPECT_NEAR(m.points[0].penetrationDepth, 0.1f, 0.03f);
    EXPECT_GT(std::fabs(m.points[0].normal.x), 0.9f);

    // Clearly separated -> no contact.
    Math::Transform tFar{Math::Vec3{3.0f, 0.0f, 0.0f}};
    m.clear();
    EXPECT_FALSE(Narrowphase::testCollision(a, tFar, b, tB, m));
}

TEST(CollisionNarrowphaseTest, ConvexVsPlaneRestsOnTop) {
    ColliderDesc a = makeDesc(makeConvexBox(0.5f, 0.5f, 0.5f));
    ColliderDesc b = makeDesc(PlaneShape{Math::Vec3::up(), 0.0f});  // y = 0
    Math::Transform tA{Math::Vec3{0.0f, 0.3f, 0.0f}};  // bottom corners at y = -0.2
    Math::Transform tB{Math::Vec3::zero()};

    ContactManifold m;
    EXPECT_TRUE(Narrowphase::testCollision(a, tA, b, tB, m));
    ASSERT_TRUE(m.hasContact());
    EXPECT_EQ(m.pointCount, 4);
    for (uint8_t i = 0; i < m.pointCount; ++i) {
        EXPECT_NEAR(m.points[i].penetrationDepth, 0.2f, 1e-4f);
        // Normal points from the convex (A) down into the plane (B).
        EXPECT_NEAR(m.points[i].normal.y, -1.0f, 1e-4f);
    }
}

TEST(CollisionNarrowphaseTest, ConvexVsConvexOverlap) {
    ColliderDesc a = makeDesc(makeConvexBox(1.0f, 1.0f, 1.0f));
    ColliderDesc b = makeDesc(makeConvexBox(1.0f, 1.0f, 1.0f));
    Math::Transform tA{Math::Vec3::zero()};
    Math::Transform tB{Math::Vec3{1.8f, 0.0f, 0.0f}};  // overlap 0.2 along X

    ContactManifold m;
    EXPECT_TRUE(Narrowphase::testCollision(a, tA, b, tB, m));
    ASSERT_TRUE(m.hasContact());
    EXPECT_NEAR(m.points[0].penetrationDepth, 0.2f, 0.03f);
    EXPECT_GT(std::fabs(m.points[0].normal.x), 0.9f);

    Math::Transform tSep{Math::Vec3{2.5f, 0.0f, 0.0f}};
    m.clear();
    EXPECT_FALSE(Narrowphase::testCollision(a, tA, b, tSep, m));
}

TEST(CollisionBroadphaseTest, DynamicAABBTreeInsertionAndQuery) {
    DynamicAABBTree tree;

    BodyHandle h1{1, 1};
    BodyHandle h2{2, 1};
    BodyHandle h3{3, 1};

    tree.insertLeaf(h1, Math::AABB{Math::Vec3{0.0f}, Math::Vec3{1.0f}});
    tree.insertLeaf(h2, Math::AABB{Math::Vec3{0.5f}, Math::Vec3{1.5f}}); // Overlaps h1
    tree.insertLeaf(h3, Math::AABB{Math::Vec3{10.0f}, Math::Vec3{11.0f}}); // Isolated

    std::vector<std::pair<BodyHandle, BodyHandle>> pairs;
    tree.queryPairs(pairs);

    EXPECT_EQ(pairs.size(), 1u);
    if (!pairs.empty()) {
        const bool match = (pairs[0].first == h1 && pairs[0].second == h2) ||
                           (pairs[0].first == h2 && pairs[0].second == h1);
        EXPECT_TRUE(match);
    }

    std::vector<BodyHandle> queryResults;
    tree.queryOverlaps(Math::AABB{Math::Vec3{9.5f}, Math::Vec3{10.5f}}, queryResults);
    EXPECT_EQ(queryResults.size(), 1u);
    if (!queryResults.empty()) {
        EXPECT_EQ(queryResults[0], h3);
    }
}

TEST(CollisionQueryTest, RaycastHitsAndMisses) {
    SphereShape sphere{1.0f};
    Math::Transform transform{Math::Vec3{0.0f, 5.0f, 0.0f}};

    RaycastHit hit;
    // Ray shooting upwards from origin towards sphere
    Ray rayHit{Math::Vec3{0.0f, 0.0f, 0.0f}, Math::Vec3::up(), 10.0f};
    EXPECT_TRUE(Raycaster::intersectSphere(rayHit, sphere, transform, hit));
    EXPECT_TRUE(hit.hasHit);
    EXPECT_NEAR(hit.distance, 4.0f, 1e-4f); // 5.0 - 1.0 = 4.0
    EXPECT_NEAR(hit.position.y, 4.0f, 1e-4f);
    EXPECT_NEAR(hit.normal.y, -1.0f, 1e-4f); // Points down towards ray origin

    // Ray shooting sideways, misses
    Ray rayMiss{Math::Vec3{0.0f, 0.0f, 0.0f}, Math::Vec3::unitX(), 10.0f};
    hit = {};
    EXPECT_FALSE(Raycaster::intersectSphere(rayMiss, sphere, transform, hit));
}

TEST(CollisionWorldTest, RestingBodyOnGroundPlane) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);

    // 1. Static ground plane at y = 0
    RigidBodyDesc groundDesc;
    groundDesc.motionType = MotionType::Static;
    groundDesc.transform.position = Math::Vec3::zero();

    auto groundResult = world.createBody(groundDesc);
    ASSERT_TRUE(groundResult.isSuccess());
    BodyHandle ground = groundResult.value();

    ColliderDesc groundCollider;
    groundCollider.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(ground, groundCollider);

    // 2. Dynamic box falling from y = 2.0
    RigidBodyDesc boxDesc;
    boxDesc.motionType = MotionType::Dynamic;
    boxDesc.mass = 2.0f;
    boxDesc.transform.position = Math::Vec3{0.0f, 2.0f, 0.0f};

    auto boxResult = world.createBody(boxDesc);
    ASSERT_TRUE(boxResult.isSuccess());
    BodyHandle box = boxResult.value();

    ColliderDesc boxCollider;
    boxCollider.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}}; // Bottom at y = -0.5
    world.setBodyCollider(box, boxCollider);

    // Step world for 60 steps (1 second)
    for (int i = 0; i < 60; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto finalTransform = world.getBodyTransform(box).value();
    // Since half-extent is 0.5 and plane is at y = 0, resting height of box center is y = 0.5
    EXPECT_NEAR(finalTransform.position.y, 0.5f, 0.05f);

    // Check world raycast against resting box
    Ray rayDown{Math::Vec3{0.0f, 10.0f, 0.0f}, Math::Vec3::down(), 20.0f};
    RaycastHit sceneHit;
    EXPECT_TRUE(world.raycast(rayDown, sceneHit));
    EXPECT_EQ(sceneHit.bodyHandle, box);
    EXPECT_NEAR(sceneHit.position.y, 1.0f, 0.05f); // Top of box at y = 1.0
}

TEST(CollisionWorldTest, CollisionFilteringDisjointLayers) {
    PhysicsWorld world;

    RigidBodyDesc d1;
    d1.motionType = MotionType::Dynamic;
    d1.transform.position = Math::Vec3{0.0f, 0.0f, 0.0f};
    BodyHandle h1 = world.createBody(d1).value();

    ColliderDesc col1;
    col1.shape = SphereShape{1.0f};
    col1.filter.layer = 0x01;
    col1.filter.mask = 0x01; // Only collides with layer 0x01
    world.setBodyCollider(h1, col1);

    RigidBodyDesc d2;
    d2.motionType = MotionType::Dynamic;
    d2.transform.position = Math::Vec3{0.5f, 0.0f, 0.0f}; // Overlapping h1
    BodyHandle h2 = world.createBody(d2).value();

    ColliderDesc col2;
    col2.shape = SphereShape{1.0f};
    col2.filter.layer = 0x02; // Layer 0x02
    col2.filter.mask = 0x02; // Only collides with layer 0x02
    world.setBodyCollider(h2, col2);

    world.step(1.0f / 60.0f);
    // Since layer masks do not match, no contact manifolds should be created
    EXPECT_EQ(world.getActiveContactManifolds().size(), 0u);
}

#include <gtest/gtest.h>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Collision/CollisionEvents.hpp>
#include <Luma/CRXSH/Dynamics/Joints.hpp>
#include <Luma/CRXSH/Serialization/SceneSerializer.hpp>
#include <vector>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Collision;
using namespace Luma::CRXSH::Dynamics;
using namespace Luma::CRXSH::Serialization;

class TestCollisionListener : public ICollisionEventListener {
public:
    std::vector<CollisionEventType> eventLog;

    void onCollisionEvent(const CollisionEvent& event) override {
        eventLog.push_back(event.type);
    }
};

TEST(Phase4EventsTest, CollisionEnterStayExitSequence) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -9.81f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);
    TestCollisionListener listener;
    world.setCollisionEventListener(&listener);

    // Static floor at y = 0
    RigidBodyDesc floorDesc;
    floorDesc.motionType = MotionType::Static;
    BodyHandle floor = world.createBody(floorDesc).value();
    ColliderDesc floorCol;
    floorCol.shape = PlaneShape{Math::Vec3::up(), 0.0f};
    world.setBodyCollider(floor, floorCol);

    // Dynamic sphere starting at y = 0.5 (touching the plane right away)
    RigidBodyDesc sphereDesc;
    sphereDesc.motionType = MotionType::Dynamic;
    sphereDesc.mass = 1.0f;
    sphereDesc.transform.position = Math::Vec3{0.0f, 0.5f, 0.0f};
    BodyHandle sphere = world.createBody(sphereDesc).value();
    ColliderDesc sphereCol;
    sphereCol.shape = SphereShape{0.5f};
    world.setBodyCollider(sphere, sphereCol);

    // Step 1: should receive CollisionEnter
    world.step(desc.fixedDeltaTime);
    ASSERT_FALSE(listener.eventLog.empty());
    EXPECT_EQ(listener.eventLog.back(), CollisionEventType::CollisionEnter);

    // Step 2: should receive CollisionStay
    world.step(desc.fixedDeltaTime);
    EXPECT_EQ(listener.eventLog.back(), CollisionEventType::CollisionStay);

    // Move sphere far away (to y = 20.0)
    world.setBodyTransform(sphere, Math::Transform{Math::Vec3{0.0f, 20.0f, 0.0f}});

    // Step 3: should receive CollisionExit
    world.step(desc.fixedDeltaTime);
    EXPECT_EQ(listener.eventLog.back(), CollisionEventType::CollisionExit);
}

TEST(Phase4EventsTest, TriggerSensorEnterAndStay) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3::zero(); // zero-g
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);
    TestCollisionListener listener;
    world.setCollisionEventListener(&listener);

    // Sensor box at origin
    RigidBodyDesc sensorDesc;
    sensorDesc.motionType = MotionType::Static;
    BodyHandle sensor = world.createBody(sensorDesc).value();
    ColliderDesc sensorCol;
    sensorCol.shape = BoxShape{Math::Vec3{1.0f, 1.0f, 1.0f}};
    sensorCol.filter.isSensor = true; // Sensor trigger
    world.setBodyCollider(sensor, sensorCol);

    // Dynamic sphere entering sensor
    RigidBodyDesc sphereDesc;
    sphereDesc.motionType = MotionType::Dynamic;
    sphereDesc.mass = 1.0f;
    sphereDesc.transform.position = Math::Vec3{0.0f, 0.5f, 0.0f}; // Inside sensor
    BodyHandle sphere = world.createBody(sphereDesc).value();
    ColliderDesc sphereCol;
    sphereCol.shape = SphereShape{0.5f};
    world.setBodyCollider(sphere, sphereCol);

    world.step(desc.fixedDeltaTime);
    ASSERT_FALSE(listener.eventLog.empty());
    EXPECT_EQ(listener.eventLog.back(), CollisionEventType::TriggerEnter);

    world.step(desc.fixedDeltaTime);
    EXPECT_EQ(listener.eventLog.back(), CollisionEventType::TriggerStay);
}

TEST(Phase4JointsTest, HingeMotorAngularSpin) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3::zero();
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld world(desc);

    // Fixed anchor
    RigidBodyDesc anchorDesc;
    anchorDesc.motionType = MotionType::Static;
    BodyHandle anchor = world.createBody(anchorDesc).value();

    // Propeller / door body
    RigidBodyDesc propDesc;
    propDesc.motionType = MotionType::Dynamic;
    propDesc.mass = 2.0f;
    propDesc.transform.position = Math::Vec3{1.0f, 0.0f, 0.0f};
    BodyHandle prop = world.createBody(propDesc).value();

    HingeJointDesc hinge;
    hinge.bodyA = anchor;
    hinge.bodyB = prop;
    hinge.localAnchorA = Math::Vec3::zero();
    hinge.localAnchorB = Math::Vec3{-1.0f, 0.0f, 0.0f};
    hinge.localAxisA = Math::Vec3::unitY();
    hinge.localAxisB = Math::Vec3::unitY();
    hinge.enableMotor = true;
    hinge.motorTargetVelocity = 4.0f; // 4 rad/s
    hinge.maxMotorTorque = 100.0f;

    world.createHingeJoint(hinge);

    // Simulate 30 steps
    for (int i = 0; i < 30; ++i) {
        world.step(desc.fixedDeltaTime);
    }

    auto angVel = world.getBodyAngularVelocity(prop).value();
    // Motor should have spun body up towards target velocity
    EXPECT_GT(angVel.y, 2.0f);
}

TEST(Phase4SerializationTest, JSONRoundTripGravity) {
    PhysicsWorldDesc desc;
    desc.gravity = Math::Vec3{0.0f, -4.5f, 0.0f};
    desc.fixedDeltaTime = 1.0f / 60.0f;

    PhysicsWorld sourceWorld(desc);
    std::string jsonStr = SceneSerializer::serializeToJSON(sourceWorld);
    EXPECT_FALSE(jsonStr.empty());
    EXPECT_NE(jsonStr.find("\"gravity\""), std::string::npos);

    PhysicsWorld restoredWorld;
    ResultStatus status = SceneSerializer::deserializeFromJSON(restoredWorld, jsonStr);
    EXPECT_EQ(status, ResultStatus::Success);
    EXPECT_FLOAT_EQ(restoredWorld.getGravity().y, -4.5f);
}

TEST(Phase4CompoundTest, BarbellLocalAABBExtents) {
    CompoundShape compound;

    CompoundChild leftWeight;
    leftWeight.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    leftWeight.localTransform = Math::Transform{Math::Vec3{-2.0f, 0.0f, 0.0f}};

    CompoundChild rightWeight;
    rightWeight.shape = BoxShape{Math::Vec3{0.5f, 0.5f, 0.5f}};
    rightWeight.localTransform = Math::Transform{Math::Vec3{2.0f, 0.0f, 0.0f}};

    compound.children.push_back(leftWeight);
    compound.children.push_back(rightWeight);

    Math::AABB aabb = compound.computeLocalAABB();
    EXPECT_FLOAT_EQ(aabb.min.x, -2.5f);
    EXPECT_FLOAT_EQ(aabb.max.x, 2.5f);
    EXPECT_FLOAT_EQ(aabb.min.y, -0.5f);
    EXPECT_FLOAT_EQ(aabb.max.y, 0.5f);
}

#include <Luma/CRXSH/Gameplay/Ragdoll.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Dynamics/Joints.hpp>
#include <iostream>

namespace Luma::CRXSH::Gameplay {

Ragdoll::Ragdoll(PhysicsWorld& world, const RagdollDesc& desc)
    : m_desc(desc) {
    buildHumanoid(world, desc);
}

Ragdoll::~Ragdoll() = default;

Ragdoll::Ragdoll(Ragdoll&& other) noexcept
    : m_boneBodies(std::move(other.m_boneBodies)),
      m_jointHandles(std::move(other.m_jointHandles)),
      m_desc(other.m_desc) {
}

Ragdoll& Ragdoll::operator=(Ragdoll&& other) noexcept {
    if (this != &other) {
        m_boneBodies = std::move(other.m_boneBodies);
        m_jointHandles = std::move(other.m_jointHandles);
        m_desc = other.m_desc;
    }
    return *this;
}

void Ragdoll::buildHumanoid(PhysicsWorld& world, const RagdollDesc& desc) {
    m_boneBodies.resize(static_cast<size_t>(BoneId::Count), NullBodyHandle);

    const Math::Vec3 root = desc.rootPosition;

    struct BoneSetup {
        BoneId id;
        Math::Vec3 offset;
        Math::Vec3 halfExtents;
        bool isSphere;
        Real radius;
        Real mass;
    };

    const BoneSetup setups[] = {
        { BoneId::Pelvis,        Math::Vec3{ 0.00f,  0.00f,  0.00f}, Math::Vec3{0.18f, 0.12f, 0.14f}, false, 0.0f,  14.0f },
        { BoneId::Spine,         Math::Vec3{ 0.00f,  0.30f,  0.00f}, Math::Vec3{0.18f, 0.16f, 0.14f}, false, 0.0f,  20.0f },
        { BoneId::Head,          Math::Vec3{ 0.00f,  0.62f,  0.05f}, Math::Vec3{0.15f, 0.15f, 0.15f}, true,  0.15f,  5.0f },
        { BoneId::LeftUpperArm,  Math::Vec3{-0.22f,  0.32f, -0.05f}, Math::Vec3{0.06f, 0.14f, 0.06f}, false, 0.0f,   4.0f },
        { BoneId::LeftLowerArm,  Math::Vec3{-0.30f, -0.12f, -0.10f}, Math::Vec3{0.05f, 0.14f, 0.05f}, false, 0.0f,   3.0f },
        { BoneId::RightUpperArm, Math::Vec3{ 0.22f,  0.32f,  0.05f}, Math::Vec3{0.06f, 0.14f, 0.06f}, false, 0.0f,   4.0f },
        { BoneId::RightLowerArm, Math::Vec3{ 0.30f, -0.12f,  0.10f}, Math::Vec3{0.05f, 0.14f, 0.05f}, false, 0.0f,   3.0f },
        { BoneId::LeftUpperLeg,  Math::Vec3{-0.12f, -0.32f, -0.05f}, Math::Vec3{0.08f, 0.20f, 0.08f}, false, 0.0f,   8.0f },
        { BoneId::LeftLowerLeg,  Math::Vec3{-0.11f, -0.79f, -0.10f}, Math::Vec3{0.07f, 0.22f, 0.07f}, false, 0.0f,   5.0f },
        { BoneId::RightUpperLeg, Math::Vec3{ 0.12f, -0.32f,  0.05f}, Math::Vec3{0.08f, 0.20f, 0.08f}, false, 0.0f,   8.0f },
        { BoneId::RightLowerLeg, Math::Vec3{ 0.11f, -0.79f,  0.10f}, Math::Vec3{0.07f, 0.22f, 0.07f}, false, 0.0f,   5.0f }
    };

    // 1. Create rigid bodies
    for (const auto& s : setups) {
        RigidBodyDesc bDesc;
        bDesc.motionType = MotionType::Dynamic;
        bDesc.mass = s.mass;
        bDesc.transform.position = root + s.offset;
        bDesc.linearDamping = desc.linearDamping;
        bDesc.angularDamping = desc.angularDamping;

        auto res = world.createBody(bDesc);
        if (res.isSuccess()) {
            BodyHandle handle = res.value();
            m_boneBodies[static_cast<size_t>(s.id)] = handle;

            Collision::ColliderDesc cDesc;
            if (s.isSphere) {
                cDesc.shape = Collision::SphereShape{s.radius};
            } else {
                cDesc.shape = Collision::BoxShape{s.halfExtents};
            }
            cDesc.friction = 0.5f;
            cDesc.restitution = 0.1f;
            cDesc.filter.layer = desc.collisionLayer;
            cDesc.filter.mask = ~desc.collisionLayer; // Collide with world/environment, but exclude self-ragdoll bones

            world.setBodyCollider(handle, cDesc);
        }
    }

    // Helper lambda to create a ball-and-socket joint
    auto addBallSocket = [&](BoneId bA, BoneId bB, const Math::Vec3& anchorA, const Math::Vec3& anchorB) {
        BodyHandle hA = m_boneBodies[static_cast<size_t>(bA)];
        BodyHandle hB = m_boneBodies[static_cast<size_t>(bB)];
        if (!world.isBodyValid(hA) || !world.isBodyValid(hB)) return;

        Dynamics::BallSocketJointDesc jDesc;
        jDesc.bodyA = hA;
        jDesc.bodyB = hB;
        jDesc.localAnchorA = anchorA;
        jDesc.localAnchorB = anchorB;

        auto res = world.createBallSocketJoint(jDesc);
        if (res.isSuccess()) {
            m_jointHandles.push_back(res.value());
        }
    };

    // Helper lambda to create a hinge joint (elbows / knees)
    auto addHinge = [&](BoneId bA, BoneId bB, const Math::Vec3& anchorA, const Math::Vec3& anchorB, const Math::Vec3& axis, Real minA, Real maxA) {
        BodyHandle hA = m_boneBodies[static_cast<size_t>(bA)];
        BodyHandle hB = m_boneBodies[static_cast<size_t>(bB)];
        if (!world.isBodyValid(hA) || !world.isBodyValid(hB)) return;

        Dynamics::HingeJointDesc jDesc;
        jDesc.bodyA = hA;
        jDesc.bodyB = hB;
        jDesc.localAnchorA = anchorA;
        jDesc.localAnchorB = anchorB;
        jDesc.localAxisA = axis;
        jDesc.localAxisB = axis;
        jDesc.enableLimit = true;
        jDesc.minAngle = minA;
        jDesc.maxAngle = maxA;

        auto res = world.createHingeJoint(jDesc);
        if (res.isSuccess()) {
            m_jointHandles.push_back(res.value());
        }
    };

    // 2. Connect bones via joints with exact matching rest positions
    // Spine to Pelvis
    addBallSocket(BoneId::Pelvis, BoneId::Spine, Math::Vec3{0.0f, 0.15f, 0.0f}, Math::Vec3{0.0f, -0.15f, 0.0f});

    // Head to Spine (Neck)
    addBallSocket(BoneId::Spine, BoneId::Head, Math::Vec3{0.0f, 0.18f, 0.025f}, Math::Vec3{0.0f, -0.14f, -0.025f});

    // Left Arm: Shoulder (ball-socket) and Elbow (hinge)
    addBallSocket(BoneId::Spine, BoneId::LeftUpperArm, Math::Vec3{-0.15f, 0.02f, -0.025f}, Math::Vec3{0.07f, 0.0f, 0.025f});
    addHinge(BoneId::LeftUpperArm, BoneId::LeftLowerArm, Math::Vec3{-0.04f, -0.22f, -0.025f}, Math::Vec3{0.04f, 0.22f, 0.025f}, Math::Vec3::unitX(), -2.2f, 0.0f);

    // Right Arm: Shoulder (ball-socket) and Elbow (hinge)
    addBallSocket(BoneId::Spine, BoneId::RightUpperArm, Math::Vec3{0.15f, 0.02f, 0.025f}, Math::Vec3{-0.07f, 0.0f, -0.025f});
    addHinge(BoneId::RightUpperArm, BoneId::RightLowerArm, Math::Vec3{0.04f, -0.22f, 0.025f}, Math::Vec3{-0.04f, 0.22f, -0.025f}, Math::Vec3::unitX(), -2.2f, 0.0f);

    // Left Leg: Hip (ball-socket) and Knee (hinge)
    addBallSocket(BoneId::Pelvis, BoneId::LeftUpperLeg, Math::Vec3{-0.12f, -0.12f, -0.025f}, Math::Vec3{0.0f, 0.20f, 0.025f});
    addHinge(BoneId::LeftUpperLeg, BoneId::LeftLowerLeg, Math::Vec3{0.005f, -0.23f, -0.025f}, Math::Vec3{-0.005f, 0.24f, 0.025f}, Math::Vec3::unitX(), 0.0f, 2.4f);

    // Right Leg: Hip (ball-socket) and Knee (hinge)
    addBallSocket(BoneId::Pelvis, BoneId::RightUpperLeg, Math::Vec3{0.12f, -0.12f, 0.025f}, Math::Vec3{0.0f, 0.20f, -0.025f});
    addHinge(BoneId::RightUpperLeg, BoneId::RightLowerLeg, Math::Vec3{-0.005f, -0.23f, 0.025f}, Math::Vec3{0.005f, 0.24f, -0.025f}, Math::Vec3::unitX(), 0.0f, 2.4f);
}

BodyHandle Ragdoll::getBoneBody(BoneId bone) const noexcept {
    const size_t idx = static_cast<size_t>(bone);
    if (idx < m_boneBodies.size()) {
        return m_boneBodies[idx];
    }
    return NullBodyHandle;
}

Math::Transform Ragdoll::getBoneTransform(const PhysicsWorld& world, BoneId bone) const {
    BodyHandle handle = getBoneBody(bone);
    if (world.isBodyValid(handle)) {
        auto res = world.getBodyTransform(handle);
        if (res.isSuccess()) {
            return res.value();
        }
    }
    return Math::Transform::identity();
}

Math::Vec3 Ragdoll::computeCenterOfMass(const PhysicsWorld& world) const {
    Math::Vec3 com = Math::Vec3::zero();
    Real totalM = 0.0f;

    for (const auto& handle : m_boneBodies) {
        if (!world.isBodyValid(handle)) continue;
        auto tfRes = world.getBodyTransform(handle);
        auto mRes = world.getBodyMass(handle);
        if (tfRes.isSuccess() && mRes.isSuccess()) {
            const Real m = mRes.value();
            com += tfRes.value().position * m;
            totalM += m;
        }
    }

    if (totalM > Math::Epsilon) {
        return com / totalM;
    }
    return m_desc.rootPosition;
}

void Ragdoll::applyImpulse(PhysicsWorld& world, const Math::Vec3& impulse) {
    const Math::Vec3 perBoneImpulse = impulse / static_cast<Real>(m_boneBodies.size());
    for (BodyHandle handle : m_boneBodies) {
        if (world.isBodyValid(handle)) {
            world.applyCentralImpulse(handle, perBoneImpulse);
            world.wakeBody(handle);
        }
    }
}

void Ragdoll::applyImpulseToBone(PhysicsWorld& world, BoneId bone, const Math::Vec3& impulse) {
    BodyHandle handle = getBoneBody(bone);
    if (world.isBodyValid(handle)) {
        world.applyCentralImpulse(handle, impulse);
        world.wakeBody(handle);
    }
}

void Ragdoll::destroy(PhysicsWorld& world) {
    for (uint32_t jHandle : m_jointHandles) {
        world.destroyBallSocketJoint(jHandle);
        world.destroyHingeJoint(jHandle);
    }
    m_jointHandles.clear();

    for (BodyHandle bHandle : m_boneBodies) {
        if (world.isBodyValid(bHandle)) {
            world.destroyBody(bHandle);
        }
    }
    m_boneBodies.clear();
}

} // namespace Luma::CRXSH::Gameplay

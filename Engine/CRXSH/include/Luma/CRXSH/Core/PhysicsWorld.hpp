#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Result.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Core/BodyTypes.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Mat3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Collision/Shapes.hpp>
#include <Luma/CRXSH/Collision/ContactManifold.hpp>
#include <Luma/CRXSH/Collision/CollisionEvents.hpp>
#include <Luma/CRXSH/Collision/Broadphase.hpp>
#include <Luma/CRXSH/Queries/Raycast.hpp>
#include <Luma/CRXSH/Dynamics/Inertia.hpp>
#include <Luma/CRXSH/Dynamics/ContactSolver.hpp>
#include <Luma/CRXSH/Dynamics/Joints.hpp>
#include <Luma/CRXSH/SoftBody/SoftBodySimulator.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp>
#include <vector>
#include <memory>
#include <optional>
#include <set>

namespace Luma::CRXSH {

struct PhysicsWorldDesc {
    Math::Vec3 gravity{0.0f, -9.81f, 0.0f};
    Real fixedDeltaTime{DefaultFixedDeltaTime};
    uint32_t maxSubSteps{4};
    uint32_t velocityIterations{12};
    uint32_t initialBodyCapacity{128};
    bool enableSleeping{true};
    bool enableCCD{true};
};

class LUMA_API PhysicsWorld {
public:
    explicit PhysicsWorld(const PhysicsWorldDesc& desc = {});
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld&);
    PhysicsWorld& operator=(const PhysicsWorld&);
    PhysicsWorld(PhysicsWorld&&) noexcept;
    PhysicsWorld& operator=(PhysicsWorld&&) noexcept;

    // Body lifecycle
    Result<BodyHandle> createBody(const RigidBodyDesc& desc);
    ResultStatus destroyBody(BodyHandle handle);
    [[nodiscard]] bool isBodyValid(BodyHandle handle) const noexcept;

    // Body transform & linear motion
    [[nodiscard]] Result<Math::Transform> getBodyTransform(BodyHandle handle) const noexcept;
    ResultStatus setBodyTransform(BodyHandle handle, const Math::Transform& transform) noexcept;

    [[nodiscard]] Result<Math::Vec3> getBodyLinearVelocity(BodyHandle handle) const noexcept;
    ResultStatus setBodyLinearVelocity(BodyHandle handle, const Math::Vec3& velocity) noexcept;

    // Angular motion & inertia
    [[nodiscard]] Result<Math::Vec3> getBodyAngularVelocity(BodyHandle handle) const noexcept;
    ResultStatus setBodyAngularVelocity(BodyHandle handle, const Math::Vec3& angVel) noexcept;

    [[nodiscard]] Result<MotionType> getBodyMotionType(BodyHandle handle) const noexcept;
    [[nodiscard]] Result<Real> getBodyMass(BodyHandle handle) const noexcept;

    // Sleep / Wake state
    [[nodiscard]] Result<bool> isBodySleeping(BodyHandle handle) const noexcept;
    ResultStatus wakeBody(BodyHandle handle) noexcept;

    // Collider management
    ResultStatus setBodyCollider(BodyHandle handle, const Collision::ColliderDesc& colliderDesc);
    [[nodiscard]] Result<Collision::ColliderDesc> getBodyCollider(BodyHandle handle) const noexcept;

    // Forces, Torques and Impulses
    ResultStatus applyCentralForce(BodyHandle handle, const Math::Vec3& force) noexcept;
    ResultStatus applyForceAtWorldPoint(BodyHandle handle, const Math::Vec3& force,
                                        const Math::Vec3& worldPoint) noexcept;
    ResultStatus applyCentralImpulse(BodyHandle handle, const Math::Vec3& impulse) noexcept;
    ResultStatus applyTorque(BodyHandle handle, const Math::Vec3& torque) noexcept;
    ResultStatus applyAngularImpulse(BodyHandle handle, const Math::Vec3& impulse) noexcept;

    // Joints
    Result<uint32_t> createDistanceJoint(const Dynamics::DistanceJointDesc& desc);
    Result<uint32_t> createBallSocketJoint(const Dynamics::BallSocketJointDesc& desc);
    Result<uint32_t> createHingeJoint(const Dynamics::HingeJointDesc& desc);
    Result<uint32_t> createSliderJoint(const Dynamics::SliderJointDesc& desc);

    ResultStatus destroyDistanceJoint(uint32_t id);
    ResultStatus destroyBallSocketJoint(uint32_t id);
    ResultStatus destroyHingeJoint(uint32_t id);
    ResultStatus destroySliderJoint(uint32_t id);

    [[nodiscard]] bool isDistanceJointValid(uint32_t id) const noexcept;
    [[nodiscard]] bool isBallSocketJointValid(uint32_t id) const noexcept;
    [[nodiscard]] bool isHingeJointValid(uint32_t id) const noexcept;
    [[nodiscard]] bool isSliderJointValid(uint32_t id) const noexcept;

    // Soft Body lifecycle & control
    Result<SoftBodyHandle> createSoftBody(const SoftBody::SoftBodyDesc& desc);
    ResultStatus destroySoftBody(SoftBodyHandle handle);
    [[nodiscard]] bool isSoftBodyValid(SoftBodyHandle handle) const noexcept;

    [[nodiscard]] Result<Math::Vec3> getSoftBodyCenterOfMass(SoftBodyHandle handle) const noexcept;
    [[nodiscard]] Result<Math::Transform> getSoftBodyTransform(SoftBodyHandle handle) const noexcept;
    [[nodiscard]] Result<Math::AABB> getSoftBodyAABB(SoftBodyHandle handle) const noexcept;

    ResultStatus setSoftBodyStiffness(SoftBodyHandle handle, Real stiffness, Real volumePreservation) noexcept;
    ResultStatus applySoftBodyForce(SoftBodyHandle handle, const Math::Vec3& force) noexcept;
    ResultStatus applySoftBodyImpulse(SoftBodyHandle handle, const Math::Vec3& impulse) noexcept;

    ResultStatus getSoftBodyRenderMesh(
        SoftBodyHandle handle,
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

    [[nodiscard]] Result<const SoftBody::SoftBodySimulator*> getSoftBodySimulator(SoftBodyHandle handle) const noexcept;
    [[nodiscard]] Result<SoftBody::SoftBodySimulator*> getSoftBodySimulator(SoftBodyHandle handle) noexcept;

    [[nodiscard]] uint32_t getActiveSoftBodyCount() const noexcept;

    // Cloth lifecycle & control
    Result<ClothHandle> createCloth(const Particles::ClothDesc& desc);
    ResultStatus destroyCloth(ClothHandle handle);
    [[nodiscard]] bool isClothValid(ClothHandle handle) const noexcept;

    [[nodiscard]] Result<Math::Vec3> getClothCenterOfMass(ClothHandle handle) const noexcept;
    [[nodiscard]] Result<Math::AABB> getClothAABB(ClothHandle handle) const noexcept;

    ResultStatus setClothProperties(ClothHandle handle, Real bendingCompliance, Real structuralCompliance, Real friction, bool selfCollision) noexcept;

    ResultStatus getClothRenderMesh(
        ClothHandle handle,
        std::vector<Math::Vec3>& outPositions,
        std::vector<Math::Vec3>& outNormals,
        std::vector<uint32_t>& outIndices) const;

    [[nodiscard]] Result<const Particles::ClothSimulator*> getClothSimulator(ClothHandle handle) const noexcept;
    [[nodiscard]] Result<Particles::ClothSimulator*> getClothSimulator(ClothHandle handle) noexcept;

    [[nodiscard]] uint32_t getActiveClothCount() const noexcept;

    // Collision Event Listener
    void setCollisionEventListener(Collision::ICollisionEventListener* listener) noexcept {
        m_eventListener = listener;
    }

    // Spatial Queries
    bool raycast(const Queries::Ray& ray, Queries::RaycastHit& outHit, uint32_t layerMask = 0xFFFFFFFF) const;
    void overlapAABB(const Math::AABB& aabb, std::vector<BodyHandle>& outBodies, uint32_t layerMask = 0xFFFFFFFF) const;

    // Simulation stepping
    void step(Real deltaTime);

    // Queries & State
    [[nodiscard]] uint32_t getActiveBodyCount() const noexcept;
    [[nodiscard]] Real getSimulationTime() const noexcept;
    [[nodiscard]] uint64_t getStepCount() const noexcept;
    [[nodiscard]] const std::vector<Collision::ContactManifold>& getActiveContactManifolds() const noexcept;

    [[nodiscard]] const PhysicsWorldDesc& getDesc() const noexcept { return m_desc; }
    void setGravity(const Math::Vec3& gravity) noexcept { m_desc.gravity = gravity; }
    [[nodiscard]] Math::Vec3 getGravity() const noexcept { return m_desc.gravity; }

private:
    struct BodyRecord {
        RigidBodyDesc desc;
        std::optional<Collision::ColliderDesc> collider;
        uint32_t broadphaseLeaf{Collision::DynamicAABBTree::NullNode};

        Math::Vec3 localInertia{Math::Vec3::one()};
        Math::Vec3 localInvInertia{Math::Vec3::one()};
        Math::Mat3 worldInvInertia{Math::Mat3::identity()};

        Math::Vec3 accumulatedForce{Math::Vec3::zero()};
        Math::Vec3 accumulatedImpulse{Math::Vec3::zero()};
        Math::Vec3 accumulatedTorque{Math::Vec3::zero()};
        Math::Vec3 accumulatedAngularImpulse{Math::Vec3::zero()};

        Real invMass{0.0f};
        Real sleepTimer{0.0f};
        bool isSleeping{false};
        uint32_t generation{1};
        bool isAlive{false};
    };

    void subStep(Real dt);
    void updateInertiaTensor(uint32_t index);
    void updateBroadphaseForBody(uint32_t index);
    void buildContactConstraints(Real dt);
    void solveVelocityConstraints(Real dt);
    void solveJointConstraints(Real dt);
    void processCollisionEvents();

    PhysicsWorldDesc m_desc;
    Real m_timeAccumulator{0.0f};
    Real m_simulationTime{0.0f};
    uint64_t m_stepCount{0};

    std::vector<BodyRecord> m_bodies;
    std::vector<uint32_t> m_freeIndices;
    uint32_t m_activeBodyCount{0};

    Collision::DynamicAABBTree m_broadphase;
    std::vector<Collision::ContactManifold> m_activeManifolds;
    std::vector<Dynamics::ContactConstraint> m_contactConstraints;

    std::vector<Dynamics::DistanceJointDesc> m_distanceJoints;
    std::vector<Dynamics::BallSocketJointDesc> m_ballSocketJoints;
    std::vector<Dynamics::HingeJointDesc> m_hingeJoints;
    std::vector<Dynamics::SliderJointDesc> m_sliderJoints;

    Collision::ICollisionEventListener* m_eventListener{nullptr};
    std::set<std::pair<BodyHandle, BodyHandle>> m_previousContactPairs;
    std::set<std::pair<BodyHandle, BodyHandle>> m_currentContactPairs;

    struct SoftBodyRecord {
        SoftBody::SoftBodyDesc desc;
        std::unique_ptr<SoftBody::SoftBodySimulator> simulator;
        uint32_t generation{1};
        bool isAlive{false};

        SoftBodyRecord() = default;
        SoftBodyRecord(const SoftBodyRecord& other)
            : desc(other.desc)
            , simulator(other.simulator ? std::make_unique<SoftBody::SoftBodySimulator>(*other.simulator) : nullptr)
            , generation(other.generation)
            , isAlive(other.isAlive) {}

        SoftBodyRecord& operator=(const SoftBodyRecord& other) {
            if (this != &other) {
                desc = other.desc;
                simulator = other.simulator ? std::make_unique<SoftBody::SoftBodySimulator>(*other.simulator) : nullptr;
                generation = other.generation;
                isAlive = other.isAlive;
            }
            return *this;
        }

        SoftBodyRecord(SoftBodyRecord&&) noexcept = default;
        SoftBodyRecord& operator=(SoftBodyRecord&&) noexcept = default;
    };

    std::vector<SoftBodyRecord> m_softBodies;
    std::vector<uint32_t> m_freeSoftBodyIndices;
    uint32_t m_activeSoftBodyCount{0};

    struct ClothRecord {
        Particles::ClothDesc desc;
        std::unique_ptr<Particles::ClothSimulator> simulator;
        uint32_t generation{1};
        bool isAlive{false};

        ClothRecord() = default;
        ClothRecord(const ClothRecord& other)
            : desc(other.desc)
            , simulator(other.simulator ? std::make_unique<Particles::ClothSimulator>(*other.simulator) : nullptr)
            , generation(other.generation)
            , isAlive(other.isAlive) {}

        ClothRecord& operator=(const ClothRecord& other) {
            if (this != &other) {
                desc = other.desc;
                simulator = other.simulator ? std::make_unique<Particles::ClothSimulator>(*other.simulator) : nullptr;
                generation = other.generation;
                isAlive = other.isAlive;
            }
            return *this;
        }

        ClothRecord(ClothRecord&&) noexcept = default;
        ClothRecord& operator=(ClothRecord&&) noexcept = default;
    };

    std::vector<ClothRecord> m_cloths;
    std::vector<uint32_t> m_freeClothIndices;
    uint32_t m_activeClothCount{0};
};

} // namespace Luma::CRXSH

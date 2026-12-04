#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Collision/Narrowphase.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH {

PhysicsWorld::PhysicsWorld(const PhysicsWorldDesc& desc)
    : m_desc(desc) {
    if (m_desc.fixedDeltaTime <= Real(0.0)) {
        m_desc.fixedDeltaTime = DefaultFixedDeltaTime;
    }
    if (m_desc.maxSubSteps == 0) {
        m_desc.maxSubSteps = 1;
    }
    if (m_desc.velocityIterations == 0) {
        m_desc.velocityIterations = 12;
    }
    m_bodies.reserve(m_desc.initialBodyCapacity);
}

PhysicsWorld::~PhysicsWorld() = default;
PhysicsWorld::PhysicsWorld(const PhysicsWorld&) = default;
PhysicsWorld& PhysicsWorld::operator=(const PhysicsWorld&) = default;
PhysicsWorld::PhysicsWorld(PhysicsWorld&&) noexcept = default;
PhysicsWorld& PhysicsWorld::operator=(PhysicsWorld&&) noexcept = default;

Result<BodyHandle> PhysicsWorld::createBody(const RigidBodyDesc& desc) {
    if (!desc.transform.isFinite() || !desc.linearVelocity.isFinite() || !desc.angularVelocity.isFinite()) {
        return Result<BodyHandle>(ResultStatus::InvalidArgument);
    }

    if (desc.motionType == MotionType::Dynamic) {
        if (desc.mass <= Real(0.0) || !Math::isFinite(desc.mass)) {
            return Result<BodyHandle>(ResultStatus::InvalidArgument);
        }
    }

    if (desc.linearDamping < Real(0.0) || desc.angularDamping < Real(0.0)) {
        return Result<BodyHandle>(ResultStatus::InvalidArgument);
    }

    uint32_t index = 0;
    if (!m_freeIndices.empty()) {
        index = m_freeIndices.back();
        m_freeIndices.pop_back();
    } else {
        index = static_cast<uint32_t>(m_bodies.size());
        m_bodies.emplace_back();
    }

    BodyRecord& record = m_bodies[index];
    record.desc = desc;
    record.collider.reset();
    record.broadphaseLeaf = Collision::DynamicAABBTree::NullNode;
    record.accumulatedForce = Math::Vec3::zero();
    record.accumulatedImpulse = Math::Vec3::zero();
    record.accumulatedTorque = Math::Vec3::zero();
    record.accumulatedAngularImpulse = Math::Vec3::zero();
    record.sleepTimer = 0.0f;
    record.isSleeping = false;
    record.isAlive = true;

    if (desc.motionType == MotionType::Dynamic) {
        record.invMass = Real(1.0) / desc.mass;
        record.localInertia = Dynamics::InertiaCalculator::computeBoxInertia(Math::Vec3{0.5f}, desc.mass);
        record.localInvInertia = Math::Vec3{1.0f / record.localInertia.x, 1.0f / record.localInertia.y, 1.0f / record.localInertia.z};
    } else {
        record.invMass = Real(0.0);
        record.localInertia = Math::Vec3::zero();
        record.localInvInertia = Math::Vec3::zero();
    }

    if (record.generation == 0) {
        record.generation = 1;
    }

    updateInertiaTensor(index);
    m_activeBodyCount++;

    BodyHandle handle;
    handle.index = index;
    handle.generation = record.generation;
    return Result<BodyHandle>(handle);
}

ResultStatus PhysicsWorld::destroyBody(BodyHandle handle) {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }

    BodyRecord& record = m_bodies[handle.index];
    if (record.broadphaseLeaf != Collision::DynamicAABBTree::NullNode) {
        m_broadphase.removeLeaf(record.broadphaseLeaf);
        record.broadphaseLeaf = Collision::DynamicAABBTree::NullNode;
    }

    record.isAlive = false;
    record.collider.reset();
    record.generation++;
    if (record.generation == 0) {
        record.generation = 1;
    }

    m_freeIndices.push_back(handle.index);
    m_activeBodyCount--;

    return ResultStatus::Success;
}

bool PhysicsWorld::isBodyValid(BodyHandle handle) const noexcept {
    if (!handle.isValid() || handle.index >= m_bodies.size()) {
        return false;
    }
    const BodyRecord& record = m_bodies[handle.index];
    return record.isAlive && (record.generation == handle.generation);
}

Result<Math::Transform> PhysicsWorld::getBodyTransform(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<Math::Transform>(ResultStatus::InvalidHandle);
    }
    return Result<Math::Transform>(m_bodies[handle.index].desc.transform);
}

ResultStatus PhysicsWorld::setBodyTransform(BodyHandle handle, const Math::Transform& transform) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!transform.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    m_bodies[handle.index].desc.transform = transform;
    updateInertiaTensor(handle.index);
    updateBroadphaseForBody(handle.index);
    return ResultStatus::Success;
}

Result<Math::Vec3> PhysicsWorld::getBodyLinearVelocity(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<Math::Vec3>(ResultStatus::InvalidHandle);
    }
    return Result<Math::Vec3>(m_bodies[handle.index].desc.linearVelocity);
}

ResultStatus PhysicsWorld::setBodyLinearVelocity(BodyHandle handle, const Math::Vec3& velocity) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!velocity.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    m_bodies[handle.index].desc.linearVelocity = velocity;
    wakeBody(handle);
    return ResultStatus::Success;
}

Result<Math::Vec3> PhysicsWorld::getBodyAngularVelocity(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<Math::Vec3>(ResultStatus::InvalidHandle);
    }
    return Result<Math::Vec3>(m_bodies[handle.index].desc.angularVelocity);
}

ResultStatus PhysicsWorld::setBodyAngularVelocity(BodyHandle handle, const Math::Vec3& angVel) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!angVel.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    m_bodies[handle.index].desc.angularVelocity = angVel;
    wakeBody(handle);
    return ResultStatus::Success;
}

Result<MotionType> PhysicsWorld::getBodyMotionType(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<MotionType>(ResultStatus::InvalidHandle);
    }
    return Result<MotionType>(m_bodies[handle.index].desc.motionType);
}

Result<Real> PhysicsWorld::getBodyMass(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<Real>(ResultStatus::InvalidHandle);
    }
    return Result<Real>(m_bodies[handle.index].desc.mass);
}

Result<bool> PhysicsWorld::isBodySleeping(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<bool>(ResultStatus::InvalidHandle);
    }
    return Result<bool>(m_bodies[handle.index].isSleeping);
}

ResultStatus PhysicsWorld::wakeBody(BodyHandle handle) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_bodies[handle.index].isSleeping = false;
    m_bodies[handle.index].sleepTimer = 0.0f;
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::setBodyCollider(BodyHandle handle, const Collision::ColliderDesc& colliderDesc) {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }

    BodyRecord& record = m_bodies[handle.index];
    record.collider = colliderDesc;

    if (record.desc.motionType == MotionType::Dynamic) {
        record.localInertia = Dynamics::InertiaCalculator::computeInertiaFromCollider(colliderDesc, record.desc.mass);
        record.localInvInertia = Math::Vec3{
            (record.localInertia.x > Math::Epsilon) ? (1.0f / record.localInertia.x) : 0.0f,
            (record.localInertia.y > Math::Epsilon) ? (1.0f / record.localInertia.y) : 0.0f,
            (record.localInertia.z > Math::Epsilon) ? (1.0f / record.localInertia.z) : 0.0f
        };
    }

    updateInertiaTensor(handle.index);
    updateBroadphaseForBody(handle.index);
    return ResultStatus::Success;
}

Result<Collision::ColliderDesc> PhysicsWorld::getBodyCollider(BodyHandle handle) const noexcept {
    if (!isBodyValid(handle)) {
        return Result<Collision::ColliderDesc>(ResultStatus::InvalidHandle);
    }
    const BodyRecord& record = m_bodies[handle.index];
    if (!record.collider.has_value()) {
        return Result<Collision::ColliderDesc>(ResultStatus::NotFound);
    }
    return Result<Collision::ColliderDesc>(record.collider.value());
}

void PhysicsWorld::updateInertiaTensor(uint32_t index) {
    BodyRecord& record = m_bodies[index];
    if (record.desc.motionType == MotionType::Dynamic) {
        record.worldInvInertia = Dynamics::InertiaCalculator::computeWorldInvInertia(
            record.localInvInertia, record.desc.transform.rotation);
    } else {
        record.worldInvInertia = Math::Mat3::zero();
    }
}

void PhysicsWorld::updateBroadphaseForBody(uint32_t index) {
    BodyRecord& record = m_bodies[index];
    if (!record.isAlive || !record.collider.has_value()) {
        return;
    }

    const Math::AABB worldAABB = record.collider->computeWorldAABB(record.desc.transform);
    BodyHandle handle{index, record.generation};

    if (record.broadphaseLeaf == Collision::DynamicAABBTree::NullNode) {
        record.broadphaseLeaf = m_broadphase.insertLeaf(handle, worldAABB);
    } else {
        m_broadphase.updateLeaf(record.broadphaseLeaf, worldAABB);
    }
}

ResultStatus PhysicsWorld::applyCentralForce(BodyHandle handle, const Math::Vec3& force) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!force.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    if (m_bodies[handle.index].desc.motionType != MotionType::Dynamic) {
        return ResultStatus::Success;
    }
    m_bodies[handle.index].accumulatedForce += force;
    wakeBody(handle);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applyForceAtWorldPoint(BodyHandle handle, const Math::Vec3& force,
                                                   const Math::Vec3& worldPoint) noexcept {
    if (!isBodyValid(handle)) return ResultStatus::InvalidHandle;
    if (!force.isFinite() || !worldPoint.isFinite()) return ResultStatus::InvalidArgument;
    BodyRecord& body = m_bodies[handle.index];
    if (body.desc.motionType != MotionType::Dynamic) return ResultStatus::Success;
    body.accumulatedForce += force;
    body.accumulatedTorque += (worldPoint - body.desc.transform.position).cross(force);
    wakeBody(handle);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applyCentralImpulse(BodyHandle handle, const Math::Vec3& impulse) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!impulse.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    if (m_bodies[handle.index].desc.motionType != MotionType::Dynamic) {
        return ResultStatus::Success;
    }
    m_bodies[handle.index].accumulatedImpulse += impulse;
    wakeBody(handle);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applyTorque(BodyHandle handle, const Math::Vec3& torque) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!torque.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    if (m_bodies[handle.index].desc.motionType != MotionType::Dynamic) {
        return ResultStatus::Success;
    }
    m_bodies[handle.index].accumulatedTorque += torque;
    wakeBody(handle);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applyAngularImpulse(BodyHandle handle, const Math::Vec3& impulse) noexcept {
    if (!isBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    if (!impulse.isFinite()) {
        return ResultStatus::InvalidArgument;
    }
    if (m_bodies[handle.index].desc.motionType != MotionType::Dynamic) {
        return ResultStatus::Success;
    }
    m_bodies[handle.index].accumulatedAngularImpulse += impulse;
    wakeBody(handle);
    return ResultStatus::Success;
}

Result<uint32_t> PhysicsWorld::createDistanceJoint(const Dynamics::DistanceJointDesc& desc) {
    if (!isBodyValid(desc.bodyA) || !isBodyValid(desc.bodyB)) {
        return Result<uint32_t>(ResultStatus::InvalidHandle);
    }
    const uint32_t id = static_cast<uint32_t>(m_distanceJoints.size());
    m_distanceJoints.push_back(desc);
    return Result<uint32_t>(id);
}

Result<uint32_t> PhysicsWorld::createBallSocketJoint(const Dynamics::BallSocketJointDesc& desc) {
    if (!isBodyValid(desc.bodyA) || !isBodyValid(desc.bodyB)) {
        return Result<uint32_t>(ResultStatus::InvalidHandle);
    }
    const uint32_t id = static_cast<uint32_t>(m_ballSocketJoints.size());
    m_ballSocketJoints.push_back(desc);
    return Result<uint32_t>(id);
}

Result<uint32_t> PhysicsWorld::createHingeJoint(const Dynamics::HingeJointDesc& desc) {
    if (!isBodyValid(desc.bodyA) || !isBodyValid(desc.bodyB)) {
        return Result<uint32_t>(ResultStatus::InvalidHandle);
    }
    const uint32_t id = static_cast<uint32_t>(m_hingeJoints.size());
    m_hingeJoints.push_back(desc);
    return Result<uint32_t>(id);
}

Result<uint32_t> PhysicsWorld::createSliderJoint(const Dynamics::SliderJointDesc& desc) {
    if (!isBodyValid(desc.bodyA) || !isBodyValid(desc.bodyB)) {
        return Result<uint32_t>(ResultStatus::InvalidHandle);
    }
    const uint32_t id = static_cast<uint32_t>(m_sliderJoints.size());
    m_sliderJoints.push_back(desc);
    return Result<uint32_t>(id);
}

ResultStatus PhysicsWorld::destroyDistanceJoint(uint32_t id) {
    if (id >= m_distanceJoints.size() || !isDistanceJointValid(id)) {
        return ResultStatus::NotFound;
    }
    m_distanceJoints[id].bodyA = NullBodyHandle;
    m_distanceJoints[id].bodyB = NullBodyHandle;
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::destroyBallSocketJoint(uint32_t id) {
    if (id >= m_ballSocketJoints.size() || !isBallSocketJointValid(id)) {
        return ResultStatus::NotFound;
    }
    m_ballSocketJoints[id].bodyA = NullBodyHandle;
    m_ballSocketJoints[id].bodyB = NullBodyHandle;
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::destroyHingeJoint(uint32_t id) {
    if (id >= m_hingeJoints.size() || !isHingeJointValid(id)) {
        return ResultStatus::NotFound;
    }
    m_hingeJoints[id].bodyA = NullBodyHandle;
    m_hingeJoints[id].bodyB = NullBodyHandle;
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::destroySliderJoint(uint32_t id) {
    if (id >= m_sliderJoints.size() || !isSliderJointValid(id)) {
        return ResultStatus::NotFound;
    }
    m_sliderJoints[id].bodyA = NullBodyHandle;
    m_sliderJoints[id].bodyB = NullBodyHandle;
    return ResultStatus::Success;
}

bool PhysicsWorld::isDistanceJointValid(uint32_t id) const noexcept {
    if (id >= m_distanceJoints.size()) return false;
    return isBodyValid(m_distanceJoints[id].bodyA) && isBodyValid(m_distanceJoints[id].bodyB);
}

bool PhysicsWorld::isBallSocketJointValid(uint32_t id) const noexcept {
    if (id >= m_ballSocketJoints.size()) return false;
    return isBodyValid(m_ballSocketJoints[id].bodyA) && isBodyValid(m_ballSocketJoints[id].bodyB);
}

bool PhysicsWorld::isHingeJointValid(uint32_t id) const noexcept {
    if (id >= m_hingeJoints.size()) return false;
    return isBodyValid(m_hingeJoints[id].bodyA) && isBodyValid(m_hingeJoints[id].bodyB);
}

bool PhysicsWorld::isSliderJointValid(uint32_t id) const noexcept {
    if (id >= m_sliderJoints.size()) return false;
    return isBodyValid(m_sliderJoints[id].bodyA) && isBodyValid(m_sliderJoints[id].bodyB);
}

bool PhysicsWorld::raycast(const Queries::Ray& ray, Queries::RaycastHit& outHit, uint32_t layerMask) const {
    Real closestDistance = ray.maxDistance;
    bool hitFound = false;

    for (uint32_t i = 0; i < m_bodies.size(); ++i) {
        const BodyRecord& record = m_bodies[i];
        if (!record.isAlive || !record.collider.has_value()) {
            continue;
        }

        if ((record.collider->filter.layer & layerMask) == 0) {
            continue;
        }

        Queries::RaycastHit currentHit;
        if (Queries::Raycaster::intersectCollider(ray, record.collider.value(), record.desc.transform, currentHit)) {
            if (currentHit.distance < closestDistance) {
                closestDistance = currentHit.distance;
                outHit = currentHit;
                outHit.bodyHandle = BodyHandle{i, record.generation};
                hitFound = true;
            }
        }
    }

    return hitFound;
}

void PhysicsWorld::overlapAABB(const Math::AABB& aabb, std::vector<BodyHandle>& outBodies, uint32_t layerMask) const {
    std::vector<BodyHandle> broadphaseHits;
    m_broadphase.queryOverlaps(aabb, broadphaseHits);

    for (const BodyHandle& handle : broadphaseHits) {
        if (!isBodyValid(handle)) continue;
        const BodyRecord& record = m_bodies[handle.index];
        if (record.collider.has_value() && (record.collider->filter.layer & layerMask) != 0) {
            outBodies.push_back(handle);
        }
    }
}

void PhysicsWorld::step(Real deltaTime) {
    if (deltaTime <= Real(0.0) || !Math::isFinite(deltaTime)) {
        return;
    }

    m_timeAccumulator += deltaTime;
    const Real fixedDt = m_desc.fixedDeltaTime;

    uint32_t subStepCount = 0;
    while (m_timeAccumulator >= fixedDt && subStepCount < m_desc.maxSubSteps) {
        subStep(fixedDt);
        m_timeAccumulator -= fixedDt;
        m_simulationTime += fixedDt;
        m_stepCount++;
        subStepCount++;
    }

    if (subStepCount >= m_desc.maxSubSteps) {
        m_timeAccumulator = std::min(m_timeAccumulator, fixedDt);
    }
}

void PhysicsWorld::subStep(Real dt) {
    // 1. Semi-implicit Euler integration
    for (uint32_t i = 0; i < m_bodies.size(); ++i) {
        BodyRecord& record = m_bodies[i];
        if (!record.isAlive || record.isSleeping) {
            continue;
        }

        if (record.desc.motionType == MotionType::Dynamic) {
            Math::Vec3 totalAcceleration = Math::Vec3::zero();
            if (record.desc.gravityEnabled) {
                totalAcceleration += m_desc.gravity;
            }
            totalAcceleration += record.accumulatedForce * record.invMass;

            record.desc.linearVelocity += record.accumulatedImpulse * record.invMass;
            record.desc.linearVelocity += totalAcceleration * dt;

            record.desc.angularVelocity += record.worldInvInertia * record.accumulatedAngularImpulse;
            record.desc.angularVelocity += (record.worldInvInertia * record.accumulatedTorque) * dt;

            if (record.desc.linearDamping > Real(0.0)) {
                const Real d = std::max(Real(0.0), Real(1.0) - record.desc.linearDamping * dt);
                record.desc.linearVelocity *= d;
            }
            if (record.desc.angularDamping > Real(0.0)) {
                const Real d = std::max(Real(0.0), Real(1.0) - record.desc.angularDamping * dt);
                record.desc.angularVelocity *= d;
            }

            Math::Vec3 displacement = record.desc.linearVelocity * dt;
            if (m_desc.enableCCD && displacement.lengthSquared() > 0.25f) {
                Queries::Ray ray{record.desc.transform.position, record.desc.linearVelocity.safeNormalize(), displacement.length()};
                Queries::RaycastHit hit;
                if (this->raycast(ray, hit)) {
                    if (hit.distance < displacement.length()) {
                        displacement = ray.direction * std::max(0.0f, hit.distance - 0.05f);
                    }
                }
            }

            record.desc.transform.position += displacement;

            const Real angSpeed = record.desc.angularVelocity.length();
            if (angSpeed > Math::Epsilon) {
                const Math::Quat deltaRot = Math::Quat::fromAxisAngle(record.desc.angularVelocity / angSpeed, angSpeed * dt);
                record.desc.transform.rotation = (deltaRot * record.desc.transform.rotation).safeNormalize();
                updateInertiaTensor(i);
            }

            record.accumulatedForce = Math::Vec3::zero();
            record.accumulatedImpulse = Math::Vec3::zero();
            record.accumulatedTorque = Math::Vec3::zero();
            record.accumulatedAngularImpulse = Math::Vec3::zero();

            updateBroadphaseForBody(i);
        } else if (record.desc.motionType == MotionType::Kinematic) {
            record.desc.transform.position += record.desc.linearVelocity * dt;
            const Real angSpeed = record.desc.angularVelocity.length();
            if (angSpeed > Math::Epsilon) {
                const Math::Quat deltaRot = Math::Quat::fromAxisAngle(record.desc.angularVelocity / angSpeed, angSpeed * dt);
                record.desc.transform.rotation = (deltaRot * record.desc.transform.rotation).safeNormalize();
            }
            updateBroadphaseForBody(i);
        }
    }

    // 2. Collision detection & constraints
    buildContactConstraints(dt);

    // 3. Iterative solver
    for (uint32_t iter = 0; iter < m_desc.velocityIterations; ++iter) {
        solveVelocityConstraints(dt);
        solveJointConstraints(dt);
    }

    // 4. Collision Event Dispatching (Enter, Stay, Exit)
    processCollisionEvents();

    // 5. Sleep evaluation
    if (m_desc.enableSleeping) {
        constexpr Real LinearSleepThreshold = 0.25f;
        constexpr Real AngularSleepThreshold = 0.25f;
        constexpr Real TimeSleepThreshold = 0.4f;

        for (uint32_t i = 0; i < m_bodies.size(); ++i) {
            BodyRecord& record = m_bodies[i];
            if (!record.isAlive || record.desc.motionType != MotionType::Dynamic) {
                continue;
            }

            if (record.desc.linearVelocity.lengthSquared() < LinearSleepThreshold * LinearSleepThreshold &&
                record.desc.angularVelocity.lengthSquared() < AngularSleepThreshold * AngularSleepThreshold) {
                record.sleepTimer += dt;
                if (record.sleepTimer >= TimeSleepThreshold) {
                    record.isSleeping = true;
                    record.desc.linearVelocity = Math::Vec3::zero();
                    record.desc.angularVelocity = Math::Vec3::zero();
                }
            } else {
                record.sleepTimer = 0.0f;
                record.isSleeping = false;
            }
        }
    }

    auto syncColliders = [this](auto& sim) {
        sim.clearColliders();
        for (uint32_t bIdx = 0; bIdx < m_bodies.size(); ++bIdx) {
            const auto& b = m_bodies[bIdx];
            if (!b.isAlive || !b.collider.has_value()) continue;

            const auto& col = b.collider.value();
            const Math::Transform colWorldTf = b.desc.transform * col.localTransform;

            if (std::holds_alternative<Collision::SphereShape>(col.shape)) {
                const auto& sphere = std::get<Collision::SphereShape>(col.shape);
                Particles::SphereCollider sc;
                sc.center = colWorldTf.position;
                sc.radius = sphere.radius;
                sim.addSphereCollider(sc);
            } else if (std::holds_alternative<Collision::BoxShape>(col.shape)) {
                const auto& box = std::get<Collision::BoxShape>(col.shape);
                Particles::BoxCollider bc;
                bc.center = colWorldTf.position;
                bc.halfExtents = box.halfExtents;
                sim.addBoxCollider(bc);
            }
        }
    };

    // 6. Simulate active Soft Bodies
    for (uint32_t i = 0; i < m_softBodies.size(); ++i) {
        auto& sbRecord = m_softBodies[i];
        if (!sbRecord.isAlive || !sbRecord.simulator) continue;

        if (sbRecord.desc.collideWithRigidBodies) {
            syncColliders(*sbRecord.simulator);
        }

        sbRecord.simulator->step(dt, m_desc.gravity);
    }

    // 7. Simulate active Cloths
    for (uint32_t i = 0; i < m_cloths.size(); ++i) {
        auto& clothRecord = m_cloths[i];
        if (!clothRecord.isAlive || !clothRecord.simulator) continue;

        if (clothRecord.desc.collideWithRigidBodies) {
            syncColliders(*clothRecord.simulator);
        }

        clothRecord.simulator->step(dt, m_desc.gravity, nullptr, m_simulationTime);
    }
}

void PhysicsWorld::buildContactConstraints(Real dt) {
    m_activeManifolds.clear();
    m_contactConstraints.clear();

    std::vector<std::pair<BodyHandle, BodyHandle>> broadphasePairs;
    m_broadphase.queryPairs(broadphasePairs);

    for (const auto& [handleA, handleB] : broadphasePairs) {
        if (!isBodyValid(handleA) || !isBodyValid(handleB)) continue;

        BodyRecord& bodyA = m_bodies[handleA.index];
        BodyRecord& bodyB = m_bodies[handleB.index];

        if (!bodyA.collider.has_value() || !bodyB.collider.has_value()) continue;
        if (bodyA.desc.motionType != MotionType::Dynamic && bodyB.desc.motionType != MotionType::Dynamic) continue;
        if (bodyA.isSleeping && bodyB.isSleeping) continue;

        Collision::ContactManifold manifold;
        manifold.bodyA = handleA;
        manifold.bodyB = handleB;

        if (Collision::Narrowphase::testCollision(
                bodyA.collider.value(), bodyA.desc.transform,
                bodyB.collider.value(), bodyB.desc.transform,
                manifold)) {
            m_activeManifolds.push_back(manifold);

            if (manifold.isSensor) continue;

            if (bodyA.isSleeping && bodyB.desc.motionType == MotionType::Dynamic && !bodyB.isSleeping) {
                wakeBody(handleA);
            }
            if (bodyB.isSleeping && bodyA.desc.motionType == MotionType::Dynamic && !bodyA.isSleeping) {
                wakeBody(handleB);
            }

            Dynamics::ContactConstraint constraint;
            constraint.bodyA = handleA;
            constraint.bodyB = handleB;
            constraint.pointCount = manifold.pointCount;
            constraint.friction = std::sqrt(bodyA.collider->friction * bodyB.collider->friction);
            constraint.restitution = bodyA.collider->restitution * bodyB.collider->restitution;

            for (uint8_t p = 0; p < manifold.pointCount; ++p) {
                const auto& pt = manifold.points[p];
                auto& cp = constraint.points[p];

                cp.rA = pt.position - bodyA.desc.transform.position;
                cp.rB = pt.position - bodyB.desc.transform.position;
                cp.normal = pt.normal;

                Math::Vec3 tangentRef = (std::abs(pt.normal.y) < 0.9f) ? Math::Vec3::up() : Math::Vec3::unitX();
                cp.tangent1 = pt.normal.cross(tangentRef).safeNormalize(Math::Vec3::unitZ());
                cp.tangent2 = pt.normal.cross(cp.tangent1);

                const Math::Vec3 rnA = cp.rA.cross(cp.normal);
                const Math::Vec3 rnB = cp.rB.cross(cp.normal);
                const Real kn = bodyA.invMass + bodyB.invMass +
                                rnA.dot(bodyA.worldInvInertia * rnA) +
                                rnB.dot(bodyB.worldInvInertia * rnB);
                cp.normalMass = (kn > Math::Epsilon) ? (1.0f / kn) : 0.0f;

                const Math::Vec3 rt1A = cp.rA.cross(cp.tangent1);
                const Math::Vec3 rt1B = cp.rB.cross(cp.tangent1);
                const Real kt1 = bodyA.invMass + bodyB.invMass +
                                 rt1A.dot(bodyA.worldInvInertia * rt1A) +
                                 rt1B.dot(bodyB.worldInvInertia * rt1B);
                cp.tangentMass1 = (kt1 > Math::Epsilon) ? (1.0f / kt1) : 0.0f;

                const Math::Vec3 rt2A = cp.rA.cross(cp.tangent2);
                const Math::Vec3 rt2B = cp.rB.cross(cp.tangent2);
                const Real kt2 = bodyA.invMass + bodyB.invMass +
                                 rt2A.dot(bodyA.worldInvInertia * rt2A) +
                                 rt2B.dot(bodyB.worldInvInertia * rt2B);
                cp.tangentMass2 = (kt2 > Math::Epsilon) ? (1.0f / kt2) : 0.0f;

                constexpr Real beta = 0.2f;
                constexpr Real slop = 0.002f;
                cp.normalBias = (beta / dt) * std::max(0.0f, pt.penetrationDepth - slop);

                const Math::Vec3 vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(cp.rB)) -
                                        (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(cp.rA));
                const Real vNormal = vRel.dot(cp.normal);
                if (vNormal < -0.5f) {
                    cp.normalBias += -constraint.restitution * vNormal;
                }

                cp.accumulatedNormalImpulse = 0.0f;
                cp.accumulatedTangentImpulse1 = 0.0f;
                cp.accumulatedTangentImpulse2 = 0.0f;
            }

            m_contactConstraints.push_back(constraint);
        }
    }
}

void PhysicsWorld::solveVelocityConstraints(Real dt) {
    (void)dt;

    for (auto& constraint : m_contactConstraints) {
        BodyRecord& bodyA = m_bodies[constraint.bodyA.index];
        BodyRecord& bodyB = m_bodies[constraint.bodyB.index];

        for (uint8_t p = 0; p < constraint.pointCount; ++p) {
            auto& cp = constraint.points[p];

            // Tangent 1
            Math::Vec3 vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(cp.rB)) -
                              (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(cp.rA));
            const Real vt1 = vRel.dot(cp.tangent1);
            Real dPt1 = cp.tangentMass1 * (-vt1);
            const Real maxFriction = constraint.friction * cp.accumulatedNormalImpulse;

            const Real oldPt1 = cp.accumulatedTangentImpulse1;
            cp.accumulatedTangentImpulse1 = std::clamp(oldPt1 + dPt1, -maxFriction, maxFriction);
            dPt1 = cp.accumulatedTangentImpulse1 - oldPt1;

            const Math::Vec3 impulseT1 = cp.tangent1 * dPt1;
            if (bodyA.desc.motionType == MotionType::Dynamic) {
                bodyA.desc.linearVelocity -= impulseT1 * bodyA.invMass;
                bodyA.desc.angularVelocity -= bodyA.worldInvInertia * cp.rA.cross(impulseT1);
            }
            if (bodyB.desc.motionType == MotionType::Dynamic) {
                bodyB.desc.linearVelocity += impulseT1 * bodyB.invMass;
                bodyB.desc.angularVelocity += bodyB.worldInvInertia * cp.rB.cross(impulseT1);
            }

            // Tangent 2
            vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(cp.rB)) -
                   (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(cp.rA));
            const Real vt2 = vRel.dot(cp.tangent2);
            Real dPt2 = cp.tangentMass2 * (-vt2);

            const Real oldPt2 = cp.accumulatedTangentImpulse2;
            cp.accumulatedTangentImpulse2 = std::clamp(oldPt2 + dPt2, -maxFriction, maxFriction);
            dPt2 = cp.accumulatedTangentImpulse2 - oldPt2;

            const Math::Vec3 impulseT2 = cp.tangent2 * dPt2;
            if (bodyA.desc.motionType == MotionType::Dynamic) {
                bodyA.desc.linearVelocity -= impulseT2 * bodyA.invMass;
                bodyA.desc.angularVelocity -= bodyA.worldInvInertia * cp.rA.cross(impulseT2);
            }
            if (bodyB.desc.motionType == MotionType::Dynamic) {
                bodyB.desc.linearVelocity += impulseT2 * bodyB.invMass;
                bodyB.desc.angularVelocity += bodyB.worldInvInertia * cp.rB.cross(impulseT2);
            }

            // Normal impulse
            vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(cp.rB)) -
                   (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(cp.rA));
            const Real vn = vRel.dot(cp.normal);

            Real dPn = cp.normalMass * (-(vn - cp.normalBias));
            const Real oldPn = cp.accumulatedNormalImpulse;
            cp.accumulatedNormalImpulse = std::max(0.0f, oldPn + dPn);
            dPn = cp.accumulatedNormalImpulse - oldPn;

            const Math::Vec3 impulseN = cp.normal * dPn;
            if (bodyA.desc.motionType == MotionType::Dynamic) {
                bodyA.desc.linearVelocity -= impulseN * bodyA.invMass;
                bodyA.desc.angularVelocity -= bodyA.worldInvInertia * cp.rA.cross(impulseN);
            }
            if (bodyB.desc.motionType == MotionType::Dynamic) {
                bodyB.desc.linearVelocity += impulseN * bodyB.invMass;
                bodyB.desc.angularVelocity += bodyB.worldInvInertia * cp.rB.cross(impulseN);
            }
        }
    }
}

static Math::Mat3 skewSymmetric(const Math::Vec3& r) {
    return Math::Mat3{
        Math::Vec3{0.0f, -r.z, r.y},
        Math::Vec3{r.z, 0.0f, -r.x},
        Math::Vec3{-r.y, r.x, 0.0f}
    };
}

static Math::Mat3 computePointConstraintK(
    Real invMassA, const Math::Mat3& invInertiaA, const Math::Vec3& rA,
    Real invMassB, const Math::Mat3& invInertiaB, const Math::Vec3& rB)
{
    Math::Mat3 K = Math::Mat3::diagonal(invMassA + invMassB, invMassA + invMassB, invMassA + invMassB);
    if (invMassA > 0.0f) {
        const Math::Mat3 skewA = skewSymmetric(rA);
        K = K - skewA * invInertiaA * skewA;
    }
    if (invMassB > 0.0f) {
        const Math::Mat3 skewB = skewSymmetric(rB);
        K = K - skewB * invInertiaB * skewB;
    }
    return K;
}

void PhysicsWorld::solveJointConstraints(Real dt) {
    // 1. Distance joints
    for (const auto& joint : m_distanceJoints) {
        if (!isBodyValid(joint.bodyA) || !isBodyValid(joint.bodyB)) continue;

        BodyRecord& bodyA = m_bodies[joint.bodyA.index];
        BodyRecord& bodyB = m_bodies[joint.bodyB.index];

        const Math::Vec3 worldAnchorA = bodyA.desc.transform.transformPoint(joint.localAnchorA);
        const Math::Vec3 worldAnchorB = bodyB.desc.transform.transformPoint(joint.localAnchorB);

        const Math::Vec3 delta = worldAnchorB - worldAnchorA;
        const Real currentDist = delta.length();
        if (currentDist < Math::Epsilon) continue;

        const Math::Vec3 u = delta / currentDist;
        const Real C = currentDist - joint.targetDistance;

        const Math::Vec3 rA = worldAnchorA - bodyA.desc.transform.position;
        const Math::Vec3 rB = worldAnchorB - bodyB.desc.transform.position;

        const Math::Vec3 ruA = rA.cross(u);
        const Math::Vec3 ruB = rB.cross(u);

        const Real effectiveMass = bodyA.invMass + bodyB.invMass +
                                   ruA.dot(bodyA.worldInvInertia * ruA) +
                                   ruB.dot(bodyB.worldInvInertia * ruB);
        if (effectiveMass <= Math::Epsilon) continue;

        const Math::Vec3 vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(rB)) -
                                (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(rA));
        const Real vDotU = vRel.dot(u);

        constexpr Real biasFactor = 0.2f;
        const Real bias = (biasFactor / dt) * C;
        const Real impulseMag = (-(vDotU + bias)) / effectiveMass;

        const Math::Vec3 impulse = u * (impulseMag * joint.stiffness);
        if (bodyA.desc.motionType == MotionType::Dynamic) {
            bodyA.desc.linearVelocity -= impulse * bodyA.invMass;
            bodyA.desc.angularVelocity -= bodyA.worldInvInertia * rA.cross(impulse);
        }
        if (bodyB.desc.motionType == MotionType::Dynamic) {
            bodyB.desc.linearVelocity += impulse * bodyB.invMass;
            bodyB.desc.angularVelocity += bodyB.worldInvInertia * rB.cross(impulse);
        }
    }

    // 2. Ball-and-socket joints
    for (const auto& joint : m_ballSocketJoints) {
        if (!isBodyValid(joint.bodyA) || !isBodyValid(joint.bodyB)) continue;

        BodyRecord& bodyA = m_bodies[joint.bodyA.index];
        BodyRecord& bodyB = m_bodies[joint.bodyB.index];

        const Math::Vec3 worldAnchorA = bodyA.desc.transform.transformPoint(joint.localAnchorA);
        const Math::Vec3 worldAnchorB = bodyB.desc.transform.transformPoint(joint.localAnchorB);
        const Math::Vec3 delta = worldAnchorB - worldAnchorA;

        const Math::Vec3 rA = worldAnchorA - bodyA.desc.transform.position;
        const Math::Vec3 rB = worldAnchorB - bodyB.desc.transform.position;

        const Math::Mat3 K = computePointConstraintK(
            bodyA.invMass, bodyA.worldInvInertia, rA,
            bodyB.invMass, bodyB.worldInvInertia, rB);
        const Math::Mat3 invK = K.safeInvert(Math::Mat3::zero());

        const Math::Vec3 vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(rB)) -
                                (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(rA));
        constexpr Real biasFactor = 0.2f;
        const Math::Vec3 bias = delta * (biasFactor / dt);
        const Math::Vec3 impulse = invK * (-(vRel + bias));

        if (bodyA.desc.motionType == MotionType::Dynamic) {
            bodyA.desc.linearVelocity -= impulse * bodyA.invMass;
            bodyA.desc.angularVelocity -= bodyA.worldInvInertia * rA.cross(impulse);
        }
        if (bodyB.desc.motionType == MotionType::Dynamic) {
            bodyB.desc.linearVelocity += impulse * bodyB.invMass;
            bodyB.desc.angularVelocity += bodyB.worldInvInertia * rB.cross(impulse);
        }
    }

    // 3. Hinge joints
    for (const auto& joint : m_hingeJoints) {
        if (!isBodyValid(joint.bodyA) || !isBodyValid(joint.bodyB)) continue;

        BodyRecord& bodyA = m_bodies[joint.bodyA.index];
        BodyRecord& bodyB = m_bodies[joint.bodyB.index];

        // Linear point-to-point constraint
        const Math::Vec3 worldAnchorA = bodyA.desc.transform.transformPoint(joint.localAnchorA);
        const Math::Vec3 worldAnchorB = bodyB.desc.transform.transformPoint(joint.localAnchorB);
        const Math::Vec3 delta = worldAnchorB - worldAnchorA;

        const Math::Vec3 rA = worldAnchorA - bodyA.desc.transform.position;
        const Math::Vec3 rB = worldAnchorB - bodyB.desc.transform.position;

        const Math::Mat3 K = computePointConstraintK(
            bodyA.invMass, bodyA.worldInvInertia, rA,
            bodyB.invMass, bodyB.worldInvInertia, rB);
        const Math::Mat3 invK = K.safeInvert(Math::Mat3::zero());

        const Math::Vec3 vRel = (bodyB.desc.linearVelocity + bodyB.desc.angularVelocity.cross(rB)) -
                                (bodyA.desc.linearVelocity + bodyA.desc.angularVelocity.cross(rA));
        constexpr Real biasFactor = 0.2f;
        const Math::Vec3 bias = delta * (biasFactor / dt);
        const Math::Vec3 impulse = invK * (-(vRel + bias));

        if (bodyA.desc.motionType == MotionType::Dynamic) {
            bodyA.desc.linearVelocity -= impulse * bodyA.invMass;
            bodyA.desc.angularVelocity -= bodyA.worldInvInertia * rA.cross(impulse);
        }
        if (bodyB.desc.motionType == MotionType::Dynamic) {
            bodyB.desc.linearVelocity += impulse * bodyB.invMass;
            bodyB.desc.angularVelocity += bodyB.worldInvInertia * rB.cross(impulse);
        }

        // Angular motor constraint
        if (joint.enableMotor) {
            const Math::Vec3 worldAxis = bodyA.desc.transform.transformVector(joint.localAxisA).safeNormalize(Math::Vec3::unitY());
            const Real currentAngVel = (bodyB.desc.angularVelocity - bodyA.desc.angularVelocity).dot(worldAxis);
            const Real dVel = joint.motorTargetVelocity - currentAngVel;

            const Real kAng = worldAxis.dot(bodyA.worldInvInertia * worldAxis) + worldAxis.dot(bodyB.worldInvInertia * worldAxis);
            if (kAng > Math::Epsilon) {
                Real motorImpulse = dVel / kAng;
                motorImpulse = std::clamp(motorImpulse, -joint.maxMotorTorque * dt, joint.maxMotorTorque * dt);

                if (bodyA.desc.motionType == MotionType::Dynamic) {
                    bodyA.desc.angularVelocity -= (bodyA.worldInvInertia * worldAxis) * motorImpulse;
                }
                if (bodyB.desc.motionType == MotionType::Dynamic) {
                    bodyB.desc.angularVelocity += (bodyB.worldInvInertia * worldAxis) * motorImpulse;
                }
            }
        }
    }
}

void PhysicsWorld::processCollisionEvents() {
    if (!m_eventListener) return;

    m_currentContactPairs.clear();
    for (const auto& manifold : m_activeManifolds) {
        auto pair = std::minmax(manifold.bodyA, manifold.bodyB);
        m_currentContactPairs.insert(pair);

        if (m_previousContactPairs.find(pair) == m_previousContactPairs.end()) {
            Collision::CollisionEvent evt;
            evt.type = manifold.isSensor ? Collision::CollisionEventType::TriggerEnter : Collision::CollisionEventType::CollisionEnter;
            evt.bodyA = manifold.bodyA;
            evt.bodyB = manifold.bodyB;
            evt.manifold = manifold;
            m_eventListener->onCollisionEvent(evt);
        } else {
            Collision::CollisionEvent evt;
            evt.type = manifold.isSensor ? Collision::CollisionEventType::TriggerStay : Collision::CollisionEventType::CollisionStay;
            evt.bodyA = manifold.bodyA;
            evt.bodyB = manifold.bodyB;
            evt.manifold = manifold;
            m_eventListener->onCollisionEvent(evt);
        }
    }

    // Check for Exit events
    for (const auto& prevPair : m_previousContactPairs) {
        if (m_currentContactPairs.find(prevPair) == m_currentContactPairs.end()) {
            Collision::CollisionEvent evt;
            evt.type = Collision::CollisionEventType::CollisionExit;
            evt.bodyA = prevPair.first;
            evt.bodyB = prevPair.second;
            m_eventListener->onCollisionEvent(evt);
        }
    }

    m_previousContactPairs = m_currentContactPairs;
}

uint32_t PhysicsWorld::getActiveBodyCount() const noexcept {
    return m_activeBodyCount;
}

Real PhysicsWorld::getSimulationTime() const noexcept {
    return m_simulationTime;
}

uint64_t PhysicsWorld::getStepCount() const noexcept {
    return m_stepCount;
}

const std::vector<Collision::ContactManifold>& PhysicsWorld::getActiveContactManifolds() const noexcept {
    return m_activeManifolds;
}

// ---------------------------------------------------------------------------
// Soft Body Management
// ---------------------------------------------------------------------------

Result<SoftBodyHandle> PhysicsWorld::createSoftBody(const SoftBody::SoftBodyDesc& desc) {
    uint32_t index = 0;
    if (!m_freeSoftBodyIndices.empty()) {
        index = m_freeSoftBodyIndices.back();
        m_freeSoftBodyIndices.pop_back();
    } else {
        index = static_cast<uint32_t>(m_softBodies.size());
        m_softBodies.emplace_back();
    }

    SoftBodyRecord& record = m_softBodies[index];
    record.desc = desc;
    record.simulator = std::make_unique<SoftBody::SoftBodySimulator>(desc);
    record.isAlive = true;
    m_activeSoftBodyCount++;

    SoftBodyHandle handle;
    handle.index = index;
    handle.generation = record.generation;
    return handle;
}

ResultStatus PhysicsWorld::destroySoftBody(SoftBodyHandle handle) {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }

    SoftBodyRecord& record = m_softBodies[handle.index];
    record.isAlive = false;
    record.simulator.reset();
    record.generation++;
    m_freeSoftBodyIndices.push_back(handle.index);
    m_activeSoftBodyCount--;
    return ResultStatus::Success;
}

bool PhysicsWorld::isSoftBodyValid(SoftBodyHandle handle) const noexcept {
    if (!handle.isValid() || handle.index >= m_softBodies.size()) {
        return false;
    }
    const SoftBodyRecord& record = m_softBodies[handle.index];
    return record.isAlive && record.generation == handle.generation;
}

Result<Math::Vec3> PhysicsWorld::getSoftBodyCenterOfMass(SoftBodyHandle handle) const noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_softBodies[handle.index].simulator->computeCenterOfMass();
}

Result<Math::Transform> PhysicsWorld::getSoftBodyTransform(SoftBodyHandle handle) const noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_softBodies[handle.index].simulator->computePrincipalTransform();
}

Result<Math::AABB> PhysicsWorld::getSoftBodyAABB(SoftBodyHandle handle) const noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_softBodies[handle.index].simulator->computeAABB();
}

ResultStatus PhysicsWorld::setSoftBodyStiffness(SoftBodyHandle handle, Real stiffness, Real volumePreservation) noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_softBodies[handle.index].simulator->setStiffness(stiffness, volumePreservation);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applySoftBodyForce(SoftBodyHandle handle, const Math::Vec3& force) noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_softBodies[handle.index].simulator->applyCentralForce(force);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::applySoftBodyImpulse(SoftBodyHandle handle, const Math::Vec3& impulse) noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_softBodies[handle.index].simulator->applyCentralImpulse(impulse);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::getSoftBodyRenderMesh(
    SoftBodyHandle handle,
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_softBodies[handle.index].simulator->extractRenderMesh(outPositions, outNormals, outIndices);
    return ResultStatus::Success;
}

Result<const SoftBody::SoftBodySimulator*> PhysicsWorld::getSoftBodySimulator(SoftBodyHandle handle) const noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_softBodies[handle.index].simulator.get();
}

Result<SoftBody::SoftBodySimulator*> PhysicsWorld::getSoftBodySimulator(SoftBodyHandle handle) noexcept {
    if (!isSoftBodyValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_softBodies[handle.index].simulator.get();
}

uint32_t PhysicsWorld::getActiveSoftBodyCount() const noexcept {
    return m_activeSoftBodyCount;
}

// ---------------------------------------------------------------------------
// Cloth Management
// ---------------------------------------------------------------------------

Result<ClothHandle> PhysicsWorld::createCloth(const Particles::ClothDesc& desc) {
    uint32_t index = 0;
    if (!m_freeClothIndices.empty()) {
        index = m_freeClothIndices.back();
        m_freeClothIndices.pop_back();
    } else {
        index = static_cast<uint32_t>(m_cloths.size());
        m_cloths.emplace_back();
    }

    ClothRecord& record = m_cloths[index];
    record.desc = desc;
    record.simulator = std::make_unique<Particles::ClothSimulator>(desc);
    record.isAlive = true;
    m_activeClothCount++;

    ClothHandle handle;
    handle.index = index;
    handle.generation = record.generation;
    return handle;
}

ResultStatus PhysicsWorld::destroyCloth(ClothHandle handle) {
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }

    ClothRecord& record = m_cloths[handle.index];
    record.isAlive = false;
    record.simulator.reset();
    record.generation++;
    m_freeClothIndices.push_back(handle.index);
    m_activeClothCount--;
    return ResultStatus::Success;
}

bool PhysicsWorld::isClothValid(ClothHandle handle) const noexcept {
    if (!handle.isValid() || handle.index >= m_cloths.size()) {
        return false;
    }
    const ClothRecord& record = m_cloths[handle.index];
    return record.isAlive && record.generation == handle.generation;
}

Result<Math::Vec3> PhysicsWorld::getClothCenterOfMass(ClothHandle handle) const noexcept {
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_cloths[handle.index].simulator->computeCenterOfMass();
}

Result<Math::AABB> PhysicsWorld::getClothAABB(ClothHandle handle) const noexcept {
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_cloths[handle.index].simulator->computeAABB();
}

ResultStatus PhysicsWorld::setClothProperties(
    ClothHandle handle,
    Real bendingCompliance,
    Real structuralCompliance,
    Real friction,
    bool selfCollision) noexcept
{
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    auto& sim = *m_cloths[handle.index].simulator;
    sim.setBendingCompliance(bendingCompliance);
    sim.setStructuralCompliance(structuralCompliance);
    sim.setFriction(friction);
    sim.setSelfCollision(selfCollision);
    return ResultStatus::Success;
}

ResultStatus PhysicsWorld::getClothRenderMesh(
    ClothHandle handle,
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    m_cloths[handle.index].simulator->extractRenderMesh(outPositions, outNormals, outIndices);
    return ResultStatus::Success;
}

Result<const Particles::ClothSimulator*> PhysicsWorld::getClothSimulator(ClothHandle handle) const noexcept {
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_cloths[handle.index].simulator.get();
}

Result<Particles::ClothSimulator*> PhysicsWorld::getClothSimulator(ClothHandle handle) noexcept {
    if (!isClothValid(handle)) {
        return ResultStatus::InvalidHandle;
    }
    return m_cloths[handle.index].simulator.get();
}

uint32_t PhysicsWorld::getActiveClothCount() const noexcept {
    return m_activeClothCount;
}

} // namespace Luma::CRXSH

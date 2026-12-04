#include <Luma/CRXSH/Destruction/BreakableJoint.hpp>
#include <cmath>

namespace Luma::CRXSH::Destruction {

uint32_t BreakableJointManager::registerBreakableJoint(const BreakableJointDesc& desc) {
    const uint32_t id = static_cast<uint32_t>(m_joints.size());
    m_joints.push_back({desc, false});
    return id;
}

bool BreakableJointManager::isBroken(uint32_t index) const noexcept {
    if (index >= m_joints.size()) return true;
    return m_joints[index].broken;
}

size_t BreakableJointManager::getActiveJointCount() const noexcept {
    size_t count = 0;
    for (const auto& j : m_joints) {
        if (!j.broken) count++;
    }
    return count;
}

void BreakableJointManager::step(Real dt) {
    if (!m_world || dt <= Math::Epsilon) return;

    for (size_t i = 0; i < m_joints.size(); ++i) {
        auto& mj = m_joints[i];
        if (mj.broken) continue;

        if (!m_world->isBodyValid(mj.desc.bodyA) || !m_world->isBodyValid(mj.desc.bodyB)) {
            mj.broken = true;
            continue;
        }

        auto transA = m_world->getBodyTransform(mj.desc.bodyA);
        auto transB = m_world->getBodyTransform(mj.desc.bodyB);
        auto velA = m_world->getBodyLinearVelocity(mj.desc.bodyA);
        auto velB = m_world->getBodyLinearVelocity(mj.desc.bodyB);
        if (!transA.isSuccess() || !transB.isSuccess() || !velA.isSuccess() || !velB.isSuccess()) continue;

        // Estimate current joint reaction force
        Real reactionForce = 0.0f;

        if (mj.desc.type == Dynamics::JointType::Distance) {
            const Math::Vec3 delta = transB.value().position - transA.value().position;
            const Real dist = delta.length();
            const Math::Vec3 vRel = velB.value() - velA.value();

            // Spring force + damping estimate
            constexpr Real kSpring = 25000.0f;
            constexpr Real cDamper = 500.0f;
            reactionForce = std::abs(kSpring * (dist - 1.0f) + cDamper * vRel.dot(delta.safeNormalize(Math::Vec3::up())));
        } else {
            // General point-to-point tension
            const Math::Vec3 delta = transB.value().position - transA.value().position;
            const Math::Vec3 vRel = velB.value() - velA.value();
            constexpr Real kRigid = 40000.0f;
            reactionForce = delta.length() * kRigid + vRel.length() * 1000.0f;
        }

        if (reactionForce > mj.desc.maxBreakForce) {
            // Break the joint!
            mj.broken = true;
            if (mj.desc.type == Dynamics::JointType::Distance) {
                m_world->destroyDistanceJoint(mj.desc.jointId);
            } else if (mj.desc.type == Dynamics::JointType::Hinge) {
                m_world->destroyHingeJoint(mj.desc.jointId);
            } else if (mj.desc.type == Dynamics::JointType::BallAndSocket) {
                m_world->destroyBallSocketJoint(mj.desc.jointId);
            } else if (mj.desc.type == Dynamics::JointType::Slider) {
                m_world->destroySliderJoint(mj.desc.jointId);
            }

            m_world->wakeBody(mj.desc.bodyA);
            m_world->wakeBody(mj.desc.bodyB);

            if (m_onBreak) {
                m_onBreak(static_cast<uint32_t>(i), mj.desc.bodyA, mj.desc.bodyB);
            }
        }
    }
}

} // namespace Luma::CRXSH::Destruction

#include <Luma/CRXSH/Coupling/MultiphysicsCoupler.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Coupling {

MultiphysicsCoupler::MultiphysicsCoupler(PhysicsWorld* world)
    : m_world(world)
{
}

void MultiphysicsCoupler::attachRopeToBody(
    Particles::RopeSimulator* rope,
    uint32_t particleIndex,
    BodyHandle bodyHandle,
    const Math::Vec3& localAnchor,
    AttachmentType type,
    Real stiffness)
{
    if (!rope) return;
    m_ropeAttachments.push_back({rope, particleIndex, bodyHandle, localAnchor, type, stiffness});
    rope->pinParticle(particleIndex, true);
}

void MultiphysicsCoupler::attachClothToBody(
    Particles::ClothSimulator* cloth,
    uint32_t particleIndex,
    BodyHandle bodyHandle,
    const Math::Vec3& localAnchor,
    AttachmentType type,
    Real stiffness)
{
    if (!cloth) return;
    m_clothAttachments.push_back({cloth, particleIndex, bodyHandle, localAnchor, type, stiffness});
    cloth->pinParticle(particleIndex, true);
}

void MultiphysicsCoupler::attachSoftBodyToBody(
    SoftBody::SoftBodySimulator* softBody,
    uint32_t particleIndex,
    BodyHandle bodyHandle,
    const Math::Vec3& localAnchor,
    AttachmentType type,
    Real stiffness)
{
    if (!softBody) return;
    m_softBodyAttachments.push_back({softBody, particleIndex, bodyHandle, localAnchor, type, stiffness});
    auto& particles = softBody->getParticles();
    if (particleIndex < particles.size()) {
        particles[particleIndex].invMass = 0.0f;
    }
}

void MultiphysicsCoupler::clearAttachments() noexcept {
    m_ropeAttachments.clear();
    m_clothAttachments.clear();
    m_softBodyAttachments.clear();
}

void MultiphysicsCoupler::preStep(Real dt) {
    if (!m_world || dt <= Math::Epsilon) return;

    // 1. Sync rope attached particles
    for (const auto& att : m_ropeAttachments) {
        if (!att.rope || !m_world->isBodyValid(att.bodyHandle)) continue;
        auto transformRes = m_world->getBodyTransform(att.bodyHandle);
        auto linVelRes = m_world->getBodyLinearVelocity(att.bodyHandle);
        auto angVelRes = m_world->getBodyAngularVelocity(att.bodyHandle);
        if (!transformRes.isSuccess() || !linVelRes.isSuccess() || !angVelRes.isSuccess()) continue;

        const Math::Transform& trans = transformRes.value();
        const Math::Vec3 r = trans.rotation.rotate(att.localAnchor);
        const Math::Vec3 worldAnchor = trans.position + r;
        const Math::Vec3 worldVel = linVelRes.value() + angVelRes.value().cross(r);

        auto& particles = att.rope->getParticles();
        if (att.particleIndex < particles.size()) {
            auto& p = particles[att.particleIndex];
            p.position = worldAnchor;
            p.prevPosition = worldAnchor - worldVel * dt;
            p.velocity = worldVel;
            p.invMass = 0.0f;
        }
    }

    // 2. Sync cloth attached particles
    for (const auto& att : m_clothAttachments) {
        if (!att.cloth || !m_world->isBodyValid(att.bodyHandle)) continue;
        auto transformRes = m_world->getBodyTransform(att.bodyHandle);
        auto linVelRes = m_world->getBodyLinearVelocity(att.bodyHandle);
        auto angVelRes = m_world->getBodyAngularVelocity(att.bodyHandle);
        if (!transformRes.isSuccess() || !linVelRes.isSuccess() || !angVelRes.isSuccess()) continue;

        const Math::Transform& trans = transformRes.value();
        const Math::Vec3 r = trans.rotation.rotate(att.localAnchor);
        const Math::Vec3 worldAnchor = trans.position + r;
        const Math::Vec3 worldVel = linVelRes.value() + angVelRes.value().cross(r);

        auto& particles = att.cloth->getParticles();
        if (att.particleIndex < particles.size()) {
            auto& p = particles[att.particleIndex];
            p.position = worldAnchor;
            p.prevPosition = worldAnchor - worldVel * dt;
            p.velocity = worldVel;
            p.invMass = 0.0f;
        }
    }

    // 3. Sync soft body attached particles
    for (const auto& att : m_softBodyAttachments) {
        if (!att.softBody || !m_world->isBodyValid(att.bodyHandle)) continue;
        auto transformRes = m_world->getBodyTransform(att.bodyHandle);
        auto linVelRes = m_world->getBodyLinearVelocity(att.bodyHandle);
        auto angVelRes = m_world->getBodyAngularVelocity(att.bodyHandle);
        if (!transformRes.isSuccess() || !linVelRes.isSuccess() || !angVelRes.isSuccess()) continue;

        const Math::Transform& trans = transformRes.value();
        const Math::Vec3 r = trans.rotation.rotate(att.localAnchor);
        const Math::Vec3 worldAnchor = trans.position + r;
        const Math::Vec3 worldVel = linVelRes.value() + angVelRes.value().cross(r);

        auto& particles = att.softBody->getParticles();
        if (att.particleIndex < particles.size()) {
            auto& p = particles[att.particleIndex];
            p.position = worldAnchor;
            p.prevPosition = worldAnchor - worldVel * dt;
            p.velocity = worldVel;
            p.invMass = 0.0f;
        }
    }
}

void MultiphysicsCoupler::postStep(Real dt) {
    if (!m_world || dt <= Math::Epsilon) return;

    // Reaction forces from Rope
    for (const auto& att : m_ropeAttachments) {
        if (att.type != AttachmentType::TwoWay || !att.rope || !m_world->isBodyValid(att.bodyHandle)) continue;
        const auto& particles = att.rope->getParticles();
        if (att.particleIndex >= particles.size()) continue;

        // Determine adjacent neighbor index
        uint32_t adjIdx = (att.particleIndex == 0) ? 1 : att.particleIndex - 1;
        if (adjIdx >= particles.size()) continue;

        const auto& pAnchor = particles[att.particleIndex];
        const auto& pAdj = particles[adjIdx];

        const Math::Vec3 delta = pAdj.position - pAnchor.position;
        const Real dist = delta.length();
        const Real restLen = att.rope->getDesc().totalLength / static_cast<Real>(att.rope->getDesc().segmentCount);

        if (dist > restLen && dist > Math::Epsilon) {
            const Math::Vec3 dir = delta / dist;
            const Real stretch = dist - restLen;
            const Real forceMag = att.stiffness * stretch;
            const Math::Vec3 force = dir * forceMag;

            auto transRes = m_world->getBodyTransform(att.bodyHandle);
            if (transRes.isSuccess()) {
                const Math::Transform& trans = transRes.value();
                const Math::Vec3 r = trans.rotation.rotate(att.localAnchor);
                const Math::Vec3 torque = r.cross(force);

                m_world->applyCentralForce(att.bodyHandle, force);
                m_world->applyTorque(att.bodyHandle, torque);
                m_world->wakeBody(att.bodyHandle);
            }
        }
    }

    // Reaction forces from Cloth
    for (const auto& att : m_clothAttachments) {
        if (att.type != AttachmentType::TwoWay || !att.cloth || !m_world->isBodyValid(att.bodyHandle)) continue;
        const auto& particles = att.cloth->getParticles();
        if (att.particleIndex >= particles.size()) continue;

        const auto& pAnchor = particles[att.particleIndex];
        const uint32_t resX = att.cloth->getDesc().resolutionX;
        const uint32_t resZ = att.cloth->getDesc().resolutionZ;

        uint32_t ix = att.particleIndex % resX;
        uint32_t iz = att.particleIndex / resX;

        std::vector<uint32_t> neighbors;
        if (ix > 0) neighbors.push_back(att.particleIndex - 1);
        if (ix + 1 < resX) neighbors.push_back(att.particleIndex + 1);
        if (iz > 0) neighbors.push_back(att.particleIndex - resX);
        if (iz + 1 < resZ) neighbors.push_back(att.particleIndex + resX);

        Math::Vec3 totalForce = Math::Vec3::zero();
        const Real restDx = att.cloth->getDesc().width / static_cast<Real>(resX - 1);

        for (uint32_t nIdx : neighbors) {
            const auto& pN = particles[nIdx];
            const Math::Vec3 delta = pN.position - pAnchor.position;
            const Real dist = delta.length();
            if (dist > restDx && dist > Math::Epsilon) {
                const Math::Vec3 dir = delta / dist;
                totalForce += dir * (att.stiffness * (dist - restDx));
            }
        }

        if (totalForce.lengthSquared() > Math::Epsilon) {
            auto transRes = m_world->getBodyTransform(att.bodyHandle);
            if (transRes.isSuccess()) {
                const Math::Transform& trans = transRes.value();
                const Math::Vec3 r = trans.rotation.rotate(att.localAnchor);
                m_world->applyCentralForce(att.bodyHandle, totalForce);
                m_world->applyTorque(att.bodyHandle, r.cross(totalForce));
                m_world->wakeBody(att.bodyHandle);
            }
        }
    }
}

} // namespace Luma::CRXSH::Coupling

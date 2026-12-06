#include <Luma/CRXSH/Water/BuoyancySolver.hpp>
#include <algorithm>

namespace Luma::CRXSH::Water {

void BuoyancySolver::registerBody(const BuoyancyBodyDesc& desc) {
    unregisterBody(desc.handle);
    m_bodies.push_back(desc);
}

void BuoyancySolver::unregisterBody(BodyHandle handle) {
    m_bodies.erase(
        std::remove_if(m_bodies.begin(), m_bodies.end(),
                       [handle](const BuoyancyBodyDesc& d) { return d.handle == handle; }),
        m_bodies.end());
}

void BuoyancySolver::clear() {
    m_bodies.clear();
}

BuoyancyBodyDesc BuoyancySolver::createBoxBuoyancy(
    BodyHandle handle,
    const Math::Vec3& halfExtents,
    Real fluidDensity,
    Real buoyancyScale)
{
    BuoyancyBodyDesc desc;
    desc.handle = handle;
    desc.fluidDensity = fluidDensity;
    desc.buoyancyScale = buoyancyScale;
    desc.totalVolume = Real(8.0) * halfExtents.x * halfExtents.y * halfExtents.z;

    const Real hx = halfExtents.x;
    const Real hy = halfExtents.y;
    const Real hz = halfExtents.z;

    // 8 Corners + Center
    desc.localSamplePoints = {
        Math::Vec3{-hx, -hy, -hz},
        Math::Vec3{ hx, -hy, -hz},
        Math::Vec3{-hx,  hy, -hz},
        Math::Vec3{ hx,  hy, -hz},
        Math::Vec3{-hx, -hy,  hz},
        Math::Vec3{ hx, -hy,  hz},
        Math::Vec3{-hx,  hy,  hz},
        Math::Vec3{ hx,  hy,  hz},
        Math::Vec3{0.0f, 0.0f, 0.0f}
    };

    return desc;
}

BuoyancyBodyDesc BuoyancySolver::createSphereBuoyancy(
    BodyHandle handle,
    Real radius,
    Real fluidDensity,
    Real buoyancyScale)
{
    BuoyancyBodyDesc desc;
    desc.handle = handle;
    desc.fluidDensity = fluidDensity;
    desc.buoyancyScale = buoyancyScale;
    desc.totalVolume = (Real(4.0) / Real(3.0)) * Math::Pi * radius * radius * radius;

    const Real offset = radius * 0.65f;
    desc.localSamplePoints = {
        Math::Vec3{0.0f, 0.0f, 0.0f},
        Math::Vec3{ offset, 0.0f, 0.0f},
        Math::Vec3{-offset, 0.0f, 0.0f},
        Math::Vec3{0.0f,  offset, 0.0f},
        Math::Vec3{0.0f, -offset, 0.0f},
        Math::Vec3{0.0f, 0.0f,  offset},
        Math::Vec3{0.0f, 0.0f, -offset}
    };

    return desc;
}

void BuoyancySolver::step(
    PhysicsWorld& world,
    const IWaterSurface& waterSurface,
    Real dt,
    Real currentTime)
{
    if (dt <= Math::Epsilon || m_bodies.empty()) return;

    const Real g = std::abs(world.getGravity().y);

    for (const auto& body : m_bodies) {
        if (!world.isBodyValid(body.handle)) continue;

        auto motionType = world.getBodyMotionType(body.handle).valueOr(MotionType::Static);
        if (motionType != MotionType::Dynamic) continue;

        auto transform = world.getBodyTransform(body.handle).value();
        auto linVel = world.getBodyLinearVelocity(body.handle).value();
        auto angVel = world.getBodyAngularVelocity(body.handle).value();

        if (body.localSamplePoints.empty()) continue;

        const Real pointVolume = (body.totalVolume / static_cast<Real>(body.localSamplePoints.size())) * body.buoyancyScale;
        const Real probeHeight = std::cbrt(pointVolume);

        Math::Vec3 totalForce = Math::Vec3::zero();
        Math::Vec3 totalTorque = Math::Vec3::zero();
        uint32_t submergedCount = 0;

        for (const auto& localPt : body.localSamplePoints) {
            const Math::Vec3 worldPt = transform.transformPoint(localPt);
            const Real waterH = waterSurface.sampleHeight(worldPt, currentTime);

            if (worldPt.y < waterH) {
                submergedCount++;
                const Real depth = waterH - worldPt.y;
                const Real subFraction = std::clamp(depth / std::max(Real(0.01), probeHeight), Real(0.0), Real(1.0));

                // Archimedes buoyant upward force: F_b = rho * V_sub * g
                const Real displacedVol = pointVolume * subFraction;
                const Math::Vec3 fBuoy{0.0f, body.fluidDensity * displacedVol * g, 0.0f};

                // Hydrodynamic drag & water flow
                const Math::Vec3 waterVel = waterSurface.sampleVelocity(worldPt, currentTime);
                const Math::Vec3 rPt = worldPt - transform.position;
                const Math::Vec3 ptVel = linVel + angVel.cross(rPt);
                const Math::Vec3 vRel = ptVel - waterVel;

                const Real relSpeed = vRel.length();
                Math::Vec3 fDrag = Math::Vec3::zero();
                if (relSpeed > Math::Epsilon) {
                    const Math::Vec3 vRelDir = vRel / relSpeed;
                    const Real dragMag = (Real(0.5) * body.fluidDensity * relSpeed * relSpeed * body.linearDrag * (probeHeight * probeHeight)) +
                                         (body.linearDrag * 50.0f * relSpeed);
                    fDrag = -vRelDir * dragMag;
                }

                const Math::Vec3 netPtForce = fBuoy + fDrag;
                totalForce += netPtForce;
                totalTorque += rPt.cross(netPtForce);
            }
        }

        if (submergedCount > 0) {
            world.wakeBody(body.handle);

            // Additional rotational damping when submerged
            const Real subRatio = static_cast<Real>(submergedCount) / static_cast<Real>(body.localSamplePoints.size());
            totalTorque -= angVel * (body.angularDrag * 20.0f * subRatio);

            world.applyCentralForce(body.handle, totalForce);
            world.applyTorque(body.handle, totalTorque);
        }
    }
}

} // namespace Luma::CRXSH::Water

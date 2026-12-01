#include <Luma/CRXSH/Vehicles/RaycastVehicle.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Vehicles {

RaycastVehicle::RaycastVehicle(const VehicleDesc& desc)
    : m_desc(desc)
    , m_wheels(desc.wheels)
{
    m_wheelStates.resize(m_wheels.size());
}

void RaycastVehicle::setThrottle(Real throttle) noexcept {
    m_throttle = std::clamp(throttle, -1.0f, 1.0f);
}

void RaycastVehicle::setSteer(Real steer) noexcept {
    m_steer = std::clamp(steer, -1.0f, 1.0f);
}

void RaycastVehicle::setBrake(Real brake) noexcept {
    m_brake = std::clamp(brake, 0.0f, 1.0f);
}

Real RaycastVehicle::getForwardSpeed(const PhysicsWorld& world) const {
    if (!world.isBodyValid(m_desc.chassisBody)) return 0.0f;
    auto transRes = world.getBodyTransform(m_desc.chassisBody);
    auto velRes = world.getBodyLinearVelocity(m_desc.chassisBody);
    if (!transRes.isSuccess() || !velRes.isSuccess()) return 0.0f;

    const Math::Vec3 forward = transRes.value().rotation.rotate(Math::Vec3::forward());
    return velRes.value().dot(forward);
}

void RaycastVehicle::update(Real dt, PhysicsWorld& world) {
    if (dt <= Math::Epsilon || !world.isBodyValid(m_desc.chassisBody)) return;

    auto transRes = world.getBodyTransform(m_desc.chassisBody);
    auto linVelRes = world.getBodyLinearVelocity(m_desc.chassisBody);
    auto angVelRes = world.getBodyAngularVelocity(m_desc.chassisBody);
    if (!transRes.isSuccess() || !linVelRes.isSuccess() || !angVelRes.isSuccess()) return;

    const Math::Transform& chassisTrans = transRes.value();
    const Math::Vec3 linVel = linVelRes.value();
    const Math::Vec3 angVel = angVelRes.value();

    const Math::Vec3 forward = chassisTrans.rotation.rotate(Math::Vec3::forward());
    const Math::Vec3 right = chassisTrans.rotation.rotate(Math::Vec3::right());
    const Math::Vec3 up = chassisTrans.rotation.rotate(Math::Vec3::up());

    for (size_t i = 0; i < m_wheels.size(); ++i) {
        const auto& wheel = m_wheels[i];
        auto& state = m_wheelStates[i];

        const Math::Vec3 mountWorld = chassisTrans.transformPoint(wheel.localMountPosition);
        const Math::Vec3 rayDir = -up;
        const Real rayLength = wheel.suspensionRestLength + wheel.wheelRadius;

        Queries::Ray ray{mountWorld, rayDir, rayLength};
        Queries::RaycastHit hit;
        bool inContact = world.raycast(ray, hit);

        // Steering angle on front wheels
        state.steerAngle = wheel.isSteering ? (m_steer * m_desc.maxSteerAngle) : 0.0f;

        Math::Vec3 wheelForward = forward;
        Math::Vec3 wheelRight = right;
        if (std::abs(state.steerAngle) > Math::Epsilon) {
            const Math::Quat steerRot = Math::Quat::fromAxisAngle(up, -state.steerAngle);
            wheelForward = steerRot.rotate(forward);
            wheelRight = steerRot.rotate(right);
        }

        if (inContact && hit.distance <= rayLength) {
            state.inContact = true;
            state.contactPoint = hit.position;
            state.contactNormal = hit.normal;

            const Real compression = std::clamp(rayLength - hit.distance, 0.0f, wheel.suspensionRestLength);
            state.compression = compression;

            // Velocity of suspension anchor
            const Math::Vec3 rMount = mountWorld - chassisTrans.position;
            const Math::Vec3 vMount = linVel + angVel.cross(rMount);
            const Real suspSpeed = vMount.dot(up);

            // 1. Suspension Spring-Damper Force
            const Real springForce = wheel.suspensionStiffness * compression;
            const Real dampingForce = wheel.suspensionDamping * suspSpeed;
            const Real totalSuspForce = std::max(0.0f, springForce - dampingForce);
            state.suspensionForce = totalSuspForce;

            const Math::Vec3 fSusp = up * totalSuspForce;
            world.applyCentralForce(m_desc.chassisBody, fSusp);
            world.applyTorque(m_desc.chassisBody, rMount.cross(fSusp));

            // 2. Tire Traction & Cornering Forces
            const Math::Vec3 rContact = hit.position - chassisTrans.position;
            const Math::Vec3 vContact = linVel + angVel.cross(rContact);

            const Real vForward = vContact.dot(wheelForward);
            const Real vLateral = vContact.dot(wheelRight);

            // Longitudinal Drive / Brake force
            Real fLong = 0.0f;
            if (wheel.isDriven) {
                fLong += m_throttle * (m_desc.maxDriveTorque / wheel.wheelRadius);
            }
            if (m_brake > 0.0f && std::abs(vForward) > 0.1f) {
                const Real brakeMagnitude = m_brake * (m_desc.maxBrakeTorque / wheel.wheelRadius);
                fLong -= std::copysign(brakeMagnitude, vForward);
            }

            // Lateral cornering grip force resisting sideways slide
            Real fLat = -wheel.sideFrictionStiffness * vLateral;

            // Friction limit cone: Coulomb law |F_tire| <= mu * F_susp
            const Real maxGrip = wheel.frictionSlip * totalSuspForce;
            fLong = std::clamp(fLong, -maxGrip, maxGrip);
            fLat = std::clamp(fLat, -maxGrip, maxGrip);

            const Math::Vec3 fTire = wheelForward * fLong + wheelRight * fLat;
            world.applyCentralForce(m_desc.chassisBody, fTire);
            world.applyTorque(m_desc.chassisBody, rContact.cross(fTire));

            // Spin angle update
            state.angularVelocity = vForward / wheel.wheelRadius;
            state.spinAngle += state.angularVelocity * dt;

            world.wakeBody(m_desc.chassisBody);
        } else {
            state.inContact = false;
            state.compression = 0.0f;
            state.suspensionForce = 0.0f;
            state.angularVelocity *= std::clamp(1.0f - 1.0f * dt, 0.0f, 1.0f);
            state.spinAngle += state.angularVelocity * dt;
        }
    }
}

RaycastVehicle RaycastVehicle::createDefaultCar(PhysicsWorld& world, const Math::Vec3& spawnPosition) {
    // 1. Create chassis body
    RigidBodyDesc chassisDesc;
    chassisDesc.motionType = MotionType::Dynamic;
    chassisDesc.mass = 800.0f; // 800 kg car
    chassisDesc.transform.position = spawnPosition;
    chassisDesc.linearDamping = 0.02f;
    chassisDesc.angularDamping = 0.08f;

    auto res = world.createBody(chassisDesc);
    BodyHandle chassisHandle = res.valueOr(NullBodyHandle);

    if (world.isBodyValid(chassisHandle)) {
        Collision::ColliderDesc col;
        col.shape = Collision::BoxShape{Math::Vec3{0.9f, 0.35f, 1.8f}};
        col.friction = 0.6f;
        col.restitution = 0.2f;
        world.setBodyCollider(chassisHandle, col);
    }

    VehicleDesc vDesc;
    vDesc.chassisBody = chassisHandle;

    // 4 wheels: FL, FR, RL, RR
    constexpr Real trackHalfWidth = 0.95f;
    constexpr Real wheelBaseHalfLength = 1.35f;
    constexpr Real mountY = -0.1f;

    // Front Left
    WheelConfig fl;
    fl.localMountPosition = Math::Vec3{-trackHalfWidth, mountY, wheelBaseHalfLength};
    fl.isSteering = true;
    fl.isDriven = true;
    vDesc.wheels.push_back(fl);

    // Front Right
    WheelConfig fr;
    fr.localMountPosition = Math::Vec3{trackHalfWidth, mountY, wheelBaseHalfLength};
    fr.isSteering = true;
    fr.isDriven = true;
    vDesc.wheels.push_back(fr);

    // Rear Left
    WheelConfig rl;
    rl.localMountPosition = Math::Vec3{-trackHalfWidth, mountY, -wheelBaseHalfLength};
    rl.isSteering = false;
    rl.isDriven = true;
    vDesc.wheels.push_back(rl);

    // Rear Right
    WheelConfig rr;
    rr.localMountPosition = Math::Vec3{trackHalfWidth, mountY, -wheelBaseHalfLength};
    rr.isSteering = false;
    rr.isDriven = true;
    vDesc.wheels.push_back(rr);

    return RaycastVehicle(vDesc);
}

} // namespace Luma::CRXSH::Vehicles

#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <vector>

namespace Luma::CRXSH::Vehicles {

struct WheelConfig {
    Math::Vec3 localMountPosition{0.0f, 0.0f, 0.0f}; // Anchor point on chassis
    Real suspensionRestLength{0.5f};                 // Suspension extension (m)
    Real suspensionStiffness{35000.0f};              // Spring constant (N/m)
    Real suspensionDamping{3000.0f};                 // Shock absorber damping (Ns/m)
    Real wheelRadius{0.35f};                         // Wheel radius (m)
    Real wheelWidth{0.25f};                          // Wheel width (m)
    Real frictionSlip{1.2f};                         // Peak tire friction coefficient
    Real sideFrictionStiffness{28000.0f};            // Lateral cornering stiffness
    bool isSteering{false};                          // Front steering wheel
    bool isDriven{false};                            // Connected to engine transmission
};

struct WheelState {
    Real compression{0.0f};
    Real suspensionForce{0.0f};
    bool inContact{false};
    Math::Vec3 contactPoint{0.0f, 0.0f, 0.0f};
    Math::Vec3 contactNormal{0.0f, 1.0f, 0.0f};
    Real spinAngle{0.0f};
    Real angularVelocity{0.0f};
    Real steerAngle{0.0f};
};

struct VehicleDesc {
    BodyHandle chassisBody{};
    std::vector<WheelConfig> wheels;
    Real maxDriveTorque{1500.0f}; // Engine drive torque (Nm)
    Real maxBrakeTorque{3000.0f}; // Brakes torque (Nm)
    Real maxSteerAngle{0.55f};    // Max steering angle in radians (~31.5 deg)
};

class LUMA_API RaycastVehicle {
public:
    explicit RaycastVehicle(const VehicleDesc& desc = {});

    void update(Real dt, PhysicsWorld& world);

    // Controls
    void setThrottle(Real throttle) noexcept; // -1.0 (reverse) to +1.0 (forward)
    void setSteer(Real steer) noexcept;       // -1.0 (left) to +1.0 (right)
    void setBrake(Real brake) noexcept;       // 0.0 to 1.0

    [[nodiscard]] Real getThrottle() const noexcept { return m_throttle; }
    [[nodiscard]] Real getSteer() const noexcept { return m_steer; }
    [[nodiscard]] Real getBrake() const noexcept { return m_brake; }

    [[nodiscard]] BodyHandle getChassisBody() const noexcept { return m_desc.chassisBody; }
    [[nodiscard]] size_t getWheelCount() const noexcept { return m_wheels.size(); }
    [[nodiscard]] const WheelConfig& getWheelConfig(size_t index) const { return m_wheels[index]; }
    [[nodiscard]] const WheelState& getWheelState(size_t index) const { return m_wheelStates[index]; }
    [[nodiscard]] Real getForwardSpeed(const PhysicsWorld& world) const;

    // Factory helper to spawn a full standard 4-wheel vehicle
    static RaycastVehicle createDefaultCar(PhysicsWorld& world, const Math::Vec3& spawnPosition = {0.0f, 1.5f, 0.0f});

private:
    VehicleDesc m_desc;
    std::vector<WheelConfig> m_wheels;
    std::vector<WheelState> m_wheelStates;
    Real m_throttle{0.0f};
    Real m_steer{0.0f};
    Real m_brake{0.0f};
};

} // namespace Luma::CRXSH::Vehicles

#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Dynamics/Joints.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <functional>
#include <vector>

namespace Luma::CRXSH::Destruction {

struct BreakableJointDesc {
    Dynamics::JointType type{Dynamics::JointType::Distance};
    uint32_t jointId{0};
    BodyHandle bodyA{};
    BodyHandle bodyB{};
    Real maxBreakForce{3000.0f};  // Max tension/reaction force before rupture (N)
    Real maxBreakTorque{1200.0f}; // Max torque before snap (Nm)
};

class LUMA_API BreakableJointManager {
public:
    explicit BreakableJointManager(PhysicsWorld* world = nullptr) : m_world(world) {}

    void setWorld(PhysicsWorld* world) noexcept { m_world = world; }
    [[nodiscard]] PhysicsWorld* getWorld() const noexcept { return m_world; }

    uint32_t registerBreakableJoint(const BreakableJointDesc& desc);

    void step(Real dt);

    [[nodiscard]] bool isBroken(uint32_t index) const noexcept;
    [[nodiscard]] size_t getActiveJointCount() const noexcept;
    [[nodiscard]] size_t getTotalJointCount() const noexcept { return m_joints.size(); }

    using BreakCallback = std::function<void(uint32_t jointIndex, BodyHandle bodyA, BodyHandle bodyB)>;
    void setBreakCallback(BreakCallback callback) { m_onBreak = std::move(callback); }

private:
    PhysicsWorld* m_world{nullptr};
    struct ManagedJoint {
        BreakableJointDesc desc;
        bool broken{false};
    };
    std::vector<ManagedJoint> m_joints;
    BreakCallback m_onBreak;
};

} // namespace Luma::CRXSH::Destruction

#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/AABB.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>

namespace Luma::CRXSH::Gameplay {

struct CharacterControllerDesc {
    Math::Vec3 position{0.0f, 1.0f, 0.0f};
    Real height{1.8f};                // Total height
    Real radius{0.35f};               // Half-width radius
    Real stepOffset{0.35f};           // Max step-up obstacle height
    Real slopeLimitDegrees{45.0f};    // Max walkable slope in degrees
    Real walkSpeed{6.0f};             // Target horizontal speed (m/s)
    Real jumpSpeed{5.5f};             // Initial upward jump velocity (m/s)
    Real airControl{0.35f};           // Air control multiplier (0..1)
    Real skinWidth{0.03f};            // Collision skin margin
    Math::Vec3 upDirection{0.0f, 1.0f, 0.0f};
};

class LUMA_API KinematicCharacterController {
public:
    explicit KinematicCharacterController(const CharacterControllerDesc& desc = {});

    void update(Real dt, const Math::Vec3& inputDirection, bool jumpRequested, PhysicsWorld& world);

    // Queries
    [[nodiscard]] bool isGrounded() const noexcept { return m_isGrounded; }
    [[nodiscard]] Math::Vec3 getPosition() const noexcept { return m_position; }
    void setPosition(const Math::Vec3& pos) noexcept { m_position = pos; m_velocity = Math::Vec3::zero(); }
    [[nodiscard]] Math::Vec3 getVelocity() const noexcept { return m_velocity; }
    void setVelocity(const Math::Vec3& vel) noexcept { m_velocity = vel; }
    void setWalkSpeed(Real speed) noexcept { m_desc.walkSpeed = speed; }
    [[nodiscard]] Math::Vec3 getGroundNormal() const noexcept { return m_groundNormal; }
    [[nodiscard]] BodyHandle getGroundBody() const noexcept { return m_groundBody; }
    [[nodiscard]] const CharacterControllerDesc& getDesc() const noexcept { return m_desc; }

    [[nodiscard]] Math::AABB computeAABB() const noexcept;

private:
    CharacterControllerDesc m_desc;
    Math::Vec3 m_position{0.0f, 1.0f, 0.0f};
    Math::Vec3 m_velocity{0.0f, 0.0f, 0.0f};
    bool m_isGrounded{false};
    Math::Vec3 m_groundNormal{0.0f, 1.0f, 0.0f};
    BodyHandle m_groundBody{NullBodyHandle};
    Math::Vec3 m_platformVelocity{0.0f, 0.0f, 0.0f};
};

} // namespace Luma::CRXSH::Gameplay

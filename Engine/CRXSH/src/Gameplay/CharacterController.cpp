#include <Luma/CRXSH/Gameplay/CharacterController.hpp>
#include <algorithm>
#include <cmath>

namespace Luma::CRXSH::Gameplay {

KinematicCharacterController::KinematicCharacterController(const CharacterControllerDesc& desc)
    : m_desc(desc)
    , m_position(desc.position)
    , m_groundNormal(desc.upDirection)
{
}

Math::AABB KinematicCharacterController::computeAABB() const noexcept {
    const Math::Vec3 halfExtents{m_desc.radius, m_desc.height * 0.5f, m_desc.radius};
    return Math::AABB{m_position - halfExtents, m_position + halfExtents};
}

void KinematicCharacterController::update(
    Real dt,
    const Math::Vec3& inputDirection,
    bool jumpRequested,
    PhysicsWorld& world)
{
    if (dt <= Math::Epsilon) return;

    const Real halfHeight = m_desc.height * 0.5f;
    const Real cosSlopeLimit = std::cos(Math::radians(m_desc.slopeLimitDegrees));

    // 1. Ground detection via downward raycast
    const Math::Vec3 rayOrigin = m_position;
    const Math::Vec3 rayDir = -m_desc.upDirection;
    const Real rayDistance = halfHeight + m_desc.stepOffset + m_desc.skinWidth;

    Queries::Ray groundRay{rayOrigin, rayDir, rayDistance};
    Queries::RaycastHit groundHit;
    bool hitGround = world.raycast(groundRay, groundHit);

    m_platformVelocity = Math::Vec3::zero();

    if (hitGround && groundHit.distance <= (halfHeight + m_desc.stepOffset + m_desc.skinWidth)) {
        const Real slopeCos = groundHit.normal.dot(m_desc.upDirection);
        if (slopeCos >= cosSlopeLimit) {
            m_isGrounded = true;
            m_groundNormal = groundHit.normal;
            m_groundBody = groundHit.bodyHandle;

            // Snap vertical position to ground surface if within step tolerance and moving down
            if (m_velocity.y <= 0.0f) {
                const Real targetY = groundHit.position.y + halfHeight;
                if (std::abs(m_position.y - targetY) < (m_desc.stepOffset + 0.1f)) {
                    m_position.y = targetY;
                    m_velocity.y = 0.0f;
                }
            }

            // Sync with moving platform
            if (world.isBodyValid(m_groundBody)) {
                auto pVel = world.getBodyLinearVelocity(m_groundBody);
                if (pVel.isSuccess()) {
                    m_platformVelocity = pVel.value();
                }
            }
        } else {
            // Slope is too steep: slide down!
            m_isGrounded = false;
            m_groundNormal = groundHit.normal;
            m_groundBody = NullBodyHandle;
            // Add lateral slide acceleration along the steep slope
            Math::Vec3 slideDir = (world.getGravity() - groundHit.normal * world.getGravity().dot(groundHit.normal)).safeNormalize(Math::Vec3::down());
            m_velocity += slideDir * (9.81f * dt);
        }
    } else {
        m_isGrounded = false;
        m_groundNormal = m_desc.upDirection;
        m_groundBody = NullBodyHandle;
    }

    // 2. Velocity computation
    Math::Vec3 moveDir = inputDirection;
    moveDir.y = 0.0f;
    if (moveDir.lengthSquared() > 1.0f) {
        moveDir = moveDir.normalized();
    }

    if (m_isGrounded) {
        if (jumpRequested) {
            m_velocity.y = m_desc.jumpSpeed;
            m_isGrounded = false;
        } else {
            // Project desired movement along ground plane
            Math::Vec3 targetVelocity = moveDir * m_desc.walkSpeed;
            targetVelocity = targetVelocity - m_groundNormal * targetVelocity.dot(m_groundNormal);

            constexpr Real groundFriction = 12.0f;
            m_velocity.x += (targetVelocity.x - m_velocity.x) * std::min(1.0f, groundFriction * dt);
            m_velocity.z += (targetVelocity.z - m_velocity.z) * std::min(1.0f, groundFriction * dt);
        }
    } else {
        // In air: apply gravity
        m_velocity += world.getGravity() * dt;

        // Air control
        if (moveDir.lengthSquared() > Math::Epsilon) {
            const Math::Vec3 airAccel = moveDir * (m_desc.walkSpeed * m_desc.airControl * 8.0f * dt);
            m_velocity.x += airAccel.x;
            m_velocity.z += airAccel.z;

            // Clamp max horizontal air speed
            const Real horizSpeed = std::sqrt(m_velocity.x * m_velocity.x + m_velocity.z * m_velocity.z);
            if (horizSpeed > m_desc.walkSpeed) {
                const Real scale = m_desc.walkSpeed / horizSpeed;
                m_velocity.x *= scale;
                m_velocity.z *= scale;
            }
        }
    }

    // 3. Horizontal movement & step climbing
    Math::Vec3 totalVelocity = m_velocity + m_platformVelocity;
    Math::Vec3 displacement = totalVelocity * dt;

    Math::Vec3 horizDisp{displacement.x, 0.0f, displacement.z};
    const Real horizDist = horizDisp.length();

    if (horizDist > Math::Epsilon) {
        const Math::Vec3 moveNorm = horizDisp / horizDist;

        // Low ray: at knee/ankle height
        const Math::Vec3 footOrigin = m_position - m_desc.upDirection * (halfHeight - 0.1f);
        Queries::Ray footRay{footOrigin, moveNorm, m_desc.radius + horizDist + m_desc.skinWidth};
        Queries::RaycastHit footHit;

        if (world.raycast(footRay, footHit)) {
            // High ray: above step offset
            const Math::Vec3 stepOrigin = m_position - m_desc.upDirection * (halfHeight - m_desc.stepOffset - 0.05f);
            Queries::Ray stepRay{stepOrigin, moveNorm, m_desc.radius + horizDist + m_desc.skinWidth};
            Queries::RaycastHit stepHit;

            if (!world.raycast(stepRay, stepHit)) {
                // Step is climbable! Elevate position
                m_position += m_desc.upDirection * (m_desc.stepOffset + 0.02f);
            } else {
                // Wall is too tall: slide along obstacle normal
                displacement = displacement - footHit.normal * displacement.dot(footHit.normal);
                m_velocity = m_velocity - footHit.normal * m_velocity.dot(footHit.normal);
            }
        }
    }

    // 4. Integrate displacement
    m_position += displacement;

    // Hard ground safety clamp
    if (m_position.y < halfHeight) {
        m_position.y = halfHeight;
        if (m_velocity.y < 0.0f) {
            m_velocity.y = 0.0f;
        }
        m_isGrounded = true;
    }
}

} // namespace Luma::CRXSH::Gameplay

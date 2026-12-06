#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Quat.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <vector>
#include <string>
#include <memory>
#include <cstdint>

namespace Luma::CRXSH {
class PhysicsWorld;
}

namespace Luma::CRXSH::Gameplay {

enum class BoneId : uint32_t {
    Pelvis = 0,
    Spine,
    Head,
    LeftUpperArm,
    LeftLowerArm,
    RightUpperArm,
    RightLowerArm,
    LeftUpperLeg,
    LeftLowerLeg,
    RightUpperLeg,
    RightLowerLeg,
    Count
};

struct BoneDesc {
    BoneId id;
    std::string name;
    Math::Vec3 localOffset{0.0f, 0.0f, 0.0f};
    Math::Vec3 halfExtents{0.15f, 0.15f, 0.15f}; // Box collider dimensions
    Real radius{0.12f};                          // For capsule/sphere
    Real mass{4.0f};
    int parentBoneIndex{-1};                     // -1 = root (Pelvis)
    Math::Vec3 jointAnchor{0.0f, 0.0f, 0.0f};    // In world or parent frame
};

struct RagdollDesc {
    Math::Vec3 rootPosition{0.0f, 4.0f, 0.0f};
    Real totalMass{75.0f}; // 75kg humanoid
    Real jointDamping{0.05f};
    Real linearDamping{0.02f};
    Real angularDamping{0.05f};
    uint32_t collisionLayer{1 << 2}; // Layer 2 for ragdoll bones
};

class LUMA_API Ragdoll {
public:
    explicit Ragdoll(PhysicsWorld& world, const RagdollDesc& desc = {});
    ~Ragdoll();

    // Non-copyable, movable
    Ragdoll(const Ragdoll&) = delete;
    Ragdoll& operator=(const Ragdoll&) = delete;
    Ragdoll(Ragdoll&&) noexcept;
    Ragdoll& operator=(Ragdoll&&) noexcept;

    // Apply linear impulse to all bones or a specific bone
    void applyImpulse(PhysicsWorld& world, const Math::Vec3& impulse);
    void applyImpulseToBone(PhysicsWorld& world, BoneId bone, const Math::Vec3& impulse);

    // Get bone body handles
    [[nodiscard]] BodyHandle getBoneBody(BoneId bone) const noexcept;
    [[nodiscard]] const std::vector<BodyHandle>& getAllBones() const noexcept { return m_boneBodies; }

    // World transform of specific bone
    [[nodiscard]] Math::Transform getBoneTransform(const PhysicsWorld& world, BoneId bone) const;

    // Center of mass across all bones
    [[nodiscard]] Math::Vec3 computeCenterOfMass(const PhysicsWorld& world) const;

    // Diagnostics
    [[nodiscard]] bool isValid() const noexcept { return !m_boneBodies.empty(); }
    [[nodiscard]] size_t getBoneCount() const noexcept { return m_boneBodies.size(); }

    // Destroy ragdoll bodies and joints from the physics world
    void destroy(PhysicsWorld& world);

private:
    void buildHumanoid(PhysicsWorld& world, const RagdollDesc& desc);

    std::vector<BodyHandle> m_boneBodies;
    std::vector<uint32_t> m_jointHandles; // Joint IDs if tracked
    RagdollDesc m_desc;
};

} // namespace Luma::CRXSH::Gameplay

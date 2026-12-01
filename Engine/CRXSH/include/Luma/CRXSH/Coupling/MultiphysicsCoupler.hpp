#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Common/Handle.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Particles/RopeSimulator.hpp>
#include <Luma/CRXSH/Particles/ClothSimulator.hpp>
#include <Luma/CRXSH/SoftBody/SoftBodySimulator.hpp>
#include <vector>
#include <cstdint>

namespace Luma::CRXSH::Coupling {

enum class AttachmentType {
    Kinematic,  // Particle matches rigid body anchor exactly
    TwoWay      // Particle matches anchor AND reaction forces/impulses transfer back to rigid body
};

struct RopeAttachment {
    Particles::RopeSimulator* rope{nullptr};
    uint32_t particleIndex{0};
    BodyHandle bodyHandle{};
    Math::Vec3 localAnchor{0.0f, 0.0f, 0.0f};
    AttachmentType type{AttachmentType::TwoWay};
    Real stiffness{50000.0f}; // Effective coupling spring stiffness
};

struct ClothAttachment {
    Particles::ClothSimulator* cloth{nullptr};
    uint32_t particleIndex{0};
    BodyHandle bodyHandle{};
    Math::Vec3 localAnchor{0.0f, 0.0f, 0.0f};
    AttachmentType type{AttachmentType::TwoWay};
    Real stiffness{50000.0f};
};

struct SoftBodyAttachment {
    SoftBody::SoftBodySimulator* softBody{nullptr};
    uint32_t particleIndex{0};
    BodyHandle bodyHandle{};
    Math::Vec3 localAnchor{0.0f, 0.0f, 0.0f};
    AttachmentType type{AttachmentType::TwoWay};
    Real stiffness{50000.0f};
};

class LUMA_API MultiphysicsCoupler {
public:
    explicit MultiphysicsCoupler(PhysicsWorld* world = nullptr);

    void setWorld(PhysicsWorld* world) noexcept { m_world = world; }
    [[nodiscard]] PhysicsWorld* getWorld() const noexcept { return m_world; }

    // Attachment registration
    void attachRopeToBody(
        Particles::RopeSimulator* rope,
        uint32_t particleIndex,
        BodyHandle bodyHandle,
        const Math::Vec3& localAnchor = Math::Vec3::zero(),
        AttachmentType type = AttachmentType::TwoWay,
        Real stiffness = 50000.0f);

    void attachClothToBody(
        Particles::ClothSimulator* cloth,
        uint32_t particleIndex,
        BodyHandle bodyHandle,
        const Math::Vec3& localAnchor = Math::Vec3::zero(),
        AttachmentType type = AttachmentType::TwoWay,
        Real stiffness = 50000.0f);

    void attachSoftBodyToBody(
        SoftBody::SoftBodySimulator* softBody,
        uint32_t particleIndex,
        BodyHandle bodyHandle,
        const Math::Vec3& localAnchor = Math::Vec3::zero(),
        AttachmentType type = AttachmentType::TwoWay,
        Real stiffness = 50000.0f);

    void clearAttachments() noexcept;

    // Execution steps
    // Call preStep BEFORE world.step() and simulator.step() to synchronize anchor positions
    void preStep(Real dt);

    // Call postStep AFTER simulator.step() to apply reaction impulses/forces to rigid bodies
    void postStep(Real dt);

    [[nodiscard]] size_t getRopeAttachmentCount() const noexcept { return m_ropeAttachments.size(); }
    [[nodiscard]] size_t getClothAttachmentCount() const noexcept { return m_clothAttachments.size(); }
    [[nodiscard]] size_t getSoftBodyAttachmentCount() const noexcept { return m_softBodyAttachments.size(); }

private:
    PhysicsWorld* m_world{nullptr};
    std::vector<RopeAttachment> m_ropeAttachments;
    std::vector<ClothAttachment> m_clothAttachments;
    std::vector<SoftBodyAttachment> m_softBodyAttachments;
};

} // namespace Luma::CRXSH::Coupling

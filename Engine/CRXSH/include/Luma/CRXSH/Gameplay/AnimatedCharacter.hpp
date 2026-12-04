#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Math/Transform.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

namespace Luma::CRXSH {
class PhysicsWorld;
}

namespace Luma::CRXSH::Gameplay {

class Ragdoll;

enum class AnimationState {
    Idle,
    Walk,
    Run,
    Jump
};

struct AnimationClip {
    std::string name;
    uint32_t numFrames{0};
    // [frame_index][vertex_index]
    std::vector<std::vector<Math::Vec3>> frames;
};

struct RagdollSkinInfluence {
    uint8_t boneIndices[4]{0, 0, 0, 0};
    float weights[4]{1.0f, 0.0f, 0.0f, 0.0f};
};

class LUMA_API AnimatedCharacter {
public:
    AnimatedCharacter() = default;

    // Load binary character asset containing baked skinned mesh and animation clips
    bool loadFromFile(const std::string& filepath);

    // Update state, timing, frame interpolation, and facing rotation
    void update(Real dt, Real horizontalSpeed, bool isGrounded, bool isRunning, const Math::Vec3& moveDirection = Math::Vec3::zero());

    // Update deformed vertices and normals directly from a physical articulated ragdoll
    void updateFromRagdoll(const Ragdoll& ragdoll, const PhysicsWorld& world);
    [[nodiscard]] bool hasRagdollSkin() const noexcept { return m_hasRagdollSkin; }

    // Force transition to a state
    void setState(AnimationState state);
    [[nodiscard]] AnimationState getState() const noexcept { return m_currentState; }

    // Direct orientation control
    void setFacingDirection(const Math::Vec3& dir);
    void setYaw(Real yawRadians) noexcept { m_yaw = yawRadians; }
    [[nodiscard]] Real getYaw() const noexcept { return m_yaw; }
    [[nodiscard]] Real getYawDegrees() const noexcept { return m_yaw * (180.0f / Math::Pi); }

    // Mesh data for rendering
    [[nodiscard]] bool isLoaded() const noexcept { return m_isLoaded; }
    [[nodiscard]] uint32_t getVertexCount() const noexcept { return m_vertexCount; }
    [[nodiscard]] uint32_t getIndexCount() const noexcept { return static_cast<uint32_t>(m_indices.size()); }
    [[nodiscard]] uint32_t getTriangleCount() const noexcept { return static_cast<uint32_t>(m_indices.size() / 3); }

    [[nodiscard]] const std::vector<uint32_t>& getIndices() const noexcept { return m_indices; }
    [[nodiscard]] const std::vector<Math::Vec3>& getCurrentVertices() const noexcept { return m_currentVertices; }
    [[nodiscard]] const std::vector<Math::Vec3>& getCurrentNormals() const noexcept { return m_currentNormals; }

    [[nodiscard]] const AnimationClip* getClip(const std::string& name) const;
    [[nodiscard]] Real getNormalizedTime() const noexcept { return m_normalizedTime; }

private:
    void computeNormals();
    void updateMeshVertices(const AnimationClip& clip, Real timeInFrames);

    bool m_isLoaded{false};
    uint32_t m_vertexCount{0};
    std::vector<uint32_t> m_indices;
    std::unordered_map<std::string, AnimationClip> m_clips;

    // Ragdoll skinning data
    bool m_hasRagdollSkin{false};
    std::vector<Math::Vec3> m_ragdollBoneOffsets;
    std::vector<Math::Vec3> m_ragdollRestVertices;
    std::vector<RagdollSkinInfluence> m_ragdollSkinInfluences;

    AnimationState m_currentState{AnimationState::Idle};
    Real m_animTime{0.0f};
    Real m_normalizedTime{0.0f};
    Real m_yaw{0.0f}; // Radians around Y axis

    std::vector<Math::Vec3> m_currentVertices;
    std::vector<Math::Vec3> m_currentNormals;
};

} // namespace Luma::CRXSH::Gameplay

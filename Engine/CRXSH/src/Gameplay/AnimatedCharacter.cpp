#include <Luma/CRXSH/Gameplay/AnimatedCharacter.hpp>
#include <Luma/CRXSH/Gameplay/Ragdoll.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <fstream>
#include <cstring>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::Gameplay {

bool AnimatedCharacter::loadFromFile(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) {
        return false;
    }

    char magic[8];
    file.read(magic, 8);
    if (std::strncmp(magic, "LUMACHAR", 8) != 0) {
        return false;
    }

    uint32_t version = 0;
    file.read(reinterpret_cast<char*>(&version), sizeof(version));
    if (version != 1 && version != 2) {
        return false;
    }

    uint32_t numVerts = 0;
    uint32_t numIndices = 0;
    uint32_t numAnims = 0;
    file.read(reinterpret_cast<char*>(&numVerts), sizeof(numVerts));
    file.read(reinterpret_cast<char*>(&numIndices), sizeof(numIndices));
    file.read(reinterpret_cast<char*>(&numAnims), sizeof(numAnims));

    if (numVerts == 0 || numIndices == 0) {
        return false;
    }

    m_vertexCount = numVerts;
    m_indices.resize(numIndices);
    file.read(reinterpret_cast<char*>(m_indices.data()), numIndices * sizeof(uint32_t));

    m_clips.clear();
    for (uint32_t a = 0; a < numAnims; ++a) {
        char nameBuf[32];
        file.read(nameBuf, 32);
        std::string animName(nameBuf);

        uint32_t numFrames = 0;
        file.read(reinterpret_cast<char*>(&numFrames), sizeof(numFrames));

        AnimationClip clip;
        clip.name = animName;
        clip.numFrames = numFrames;
        clip.frames.resize(numFrames);

        for (uint32_t f = 0; f < numFrames; ++f) {
            clip.frames[f].resize(numVerts);
            file.read(reinterpret_cast<char*>(clip.frames[f].data()), numVerts * 3 * sizeof(float));
        }

        m_clips[animName] = std::move(clip);
    }

    // Version 2: Ragdoll skinning data
    m_hasRagdollSkin = false;
    m_ragdollRestVertices.clear();
    m_ragdollSkinInfluences.clear();

    if (version >= 2) {
        uint32_t hasRagdoll = 0;
        file.read(reinterpret_cast<char*>(&hasRagdoll), sizeof(hasRagdoll));
        if (hasRagdoll != 0) {
            m_ragdollBoneOffsets.resize(11);
            file.read(reinterpret_cast<char*>(m_ragdollBoneOffsets.data()), 11 * sizeof(Math::Vec3));

            m_ragdollRestVertices.resize(numVerts);
            file.read(reinterpret_cast<char*>(m_ragdollRestVertices.data()), numVerts * 3 * sizeof(float));

            std::vector<uint8_t> boneIndicesBuf(numVerts * 4);
            file.read(reinterpret_cast<char*>(boneIndicesBuf.data()), numVerts * 4);

            std::vector<float> boneWeightsBuf(numVerts * 4);
            file.read(reinterpret_cast<char*>(boneWeightsBuf.data()), numVerts * 4 * sizeof(float));

            m_ragdollSkinInfluences.resize(numVerts);
            for (size_t i = 0; i < numVerts; ++i) {
                for (int k = 0; k < 4; ++k) {
                    m_ragdollSkinInfluences[i].boneIndices[k] = boneIndicesBuf[i * 4 + k];
                    m_ragdollSkinInfluences[i].weights[k] = boneWeightsBuf[i * 4 + k];
                }
            }
            m_hasRagdollSkin = true;
        }
    }

    m_isLoaded = true;
    m_currentState = AnimationState::Idle;
    m_animTime = 0.0f;
    m_yaw = 0.0f;

    // Initialize with first frame of idle
    const AnimationClip* initClip = getClip("idle");
    if (!initClip && !m_clips.empty()) {
        initClip = &m_clips.begin()->second;
    }

    if (initClip && !initClip->frames.empty()) {
        m_currentVertices = initClip->frames[0];
        computeNormals();
    } else {
        m_currentVertices.assign(m_vertexCount, Math::Vec3::zero());
        m_currentNormals.assign(m_vertexCount, Math::Vec3::up());
    }

    return true;
}

const AnimationClip* AnimatedCharacter::getClip(const std::string& name) const {
    auto it = m_clips.find(name);
    if (it != m_clips.end()) {
        return &it->second;
    }
    return nullptr;
}

void AnimatedCharacter::setState(AnimationState state) {
    if (m_currentState != state) {
        m_currentState = state;
        m_animTime = 0.0f;
    }
}

void AnimatedCharacter::setFacingDirection(const Math::Vec3& dir) {
    if (dir.x * dir.x + dir.z * dir.z > 0.0001f) {
        m_yaw = std::atan2(dir.x, dir.z);
    }
}

void AnimatedCharacter::update(
    Real dt,
    Real horizontalSpeed,
    bool isGrounded,
    bool isRunning,
    const Math::Vec3& moveDirection)
{
    // 1. Determine target state
    AnimationState targetState = AnimationState::Idle;
    if (!isGrounded) {
        targetState = AnimationState::Jump;
    } else if (horizontalSpeed > 3.5f || (isRunning && horizontalSpeed > 0.15f)) {
        targetState = AnimationState::Run;
    } else if (horizontalSpeed > 0.15f) {
        targetState = AnimationState::Walk;
    } else {
        targetState = AnimationState::Idle;
    }

    if (m_currentState != targetState) {
        if (!((m_currentState == AnimationState::Walk && targetState == AnimationState::Run) ||
              (m_currentState == AnimationState::Run && targetState == AnimationState::Walk))) {
            m_animTime = 0.0f;
        }
        m_currentState = targetState;
    }

    // 2. Smooth facing direction / rotation around Y
    if (moveDirection.x * moveDirection.x + moveDirection.z * moveDirection.z > 0.001f) {
        Real targetYaw = std::atan2(moveDirection.x, moveDirection.z);
        Real diff = targetYaw - m_yaw;
        while (diff > Math::Pi) diff -= Real(2.0) * Math::Pi;
        while (diff < -Math::Pi) diff += Real(2.0) * Math::Pi;

        const Real turnSpeed = Real(14.0);
        m_yaw += diff * std::min(Real(1.0), turnSpeed * dt);
    }

    if (!m_isLoaded) return;

    // 3. Select appropriate clip
    std::string clipName = "idle";
    Real fps = 20.0f;

    switch (m_currentState) {
        case AnimationState::Idle:
            clipName = "idle";
            fps = 18.0f;
            break;
        case AnimationState::Walk:
            clipName = "walk";
            fps = std::clamp(horizontalSpeed / 2.5f * 22.0f, Real(10.0f), Real(32.0f));
            break;
        case AnimationState::Run:
            clipName = "run";
            fps = std::clamp(horizontalSpeed / 5.5f * 24.0f, Real(14.0f), Real(38.0f));
            break;
        case AnimationState::Jump:
            clipName = "jump";
            fps = 16.0f;
            break;
    }

    const AnimationClip* clip = getClip(clipName);
    if (!clip || clip->frames.empty()) {
        clip = getClip("idle");
        if (!clip && !m_clips.empty()) clip = &m_clips.begin()->second;
    }

    if (clip && !clip->frames.empty()) {
        m_animTime += dt * fps;
        updateMeshVertices(*clip, m_animTime);
    }
}

void AnimatedCharacter::updateFromRagdoll(const Ragdoll& ragdoll, const PhysicsWorld& world) {
    if (!m_isLoaded || !m_hasRagdollSkin || m_ragdollRestVertices.empty() || m_ragdollBoneOffsets.size() < 11) return;

    Math::Transform boneTfs[11];
    for (size_t b = 0; b < 11; ++b) {
        boneTfs[b] = ragdoll.getBoneTransform(world, static_cast<BoneId>(b));
    }

    if (m_currentVertices.size() != m_vertexCount) {
        m_currentVertices.resize(m_vertexCount);
    }

    for (size_t i = 0; i < m_vertexCount; ++i) {
        const auto& inf = m_ragdollSkinInfluences[i];
        const Math::Vec3& vRest = m_ragdollRestVertices[i];
        Math::Vec3 vWorld = Math::Vec3::zero();

        for (int k = 0; k < 4; ++k) {
            float w = inf.weights[k];
            if (w <= 1e-4f) break;
            uint8_t b = inf.boneIndices[k];
            if (b >= 11) b = 0;

            Math::Vec3 vLocal = vRest - m_ragdollBoneOffsets[b];
            Math::Vec3 vTransformed = boneTfs[b].transformPoint(vLocal);
            vWorld += vTransformed * w;
        }

        m_currentVertices[i] = vWorld;
    }

    computeNormals();
}

void AnimatedCharacter::updateMeshVertices(const AnimationClip& clip, Real timeInFrames) {
    const size_t numFrames = clip.frames.size();
    if (numFrames == 0) return;

    if (numFrames == 1) {
        m_currentVertices = clip.frames[0];
        computeNormals();
        return;
    }

    Real wrapTime = std::fmod(timeInFrames, static_cast<Real>(numFrames));
    if (wrapTime < 0.0f) wrapTime += static_cast<Real>(numFrames);

    m_normalizedTime = wrapTime / static_cast<Real>(numFrames);

    size_t f0 = static_cast<size_t>(wrapTime);
    size_t f1 = (f0 + 1) % numFrames;
    Real alpha = wrapTime - static_cast<Real>(f0);

    const auto& frame0 = clip.frames[f0];
    const auto& frame1 = clip.frames[f1];

    if (m_currentVertices.size() != m_vertexCount) {
        m_currentVertices.resize(m_vertexCount);
    }

    for (size_t i = 0; i < m_vertexCount; ++i) {
        m_currentVertices[i] = frame0[i] + alpha * (frame1[i] - frame0[i]);
    }

    computeNormals();
}

void AnimatedCharacter::computeNormals() {
    if (m_currentNormals.size() != m_vertexCount) {
        m_currentNormals.resize(m_vertexCount);
    }
    std::fill(m_currentNormals.begin(), m_currentNormals.end(), Math::Vec3::zero());

    const size_t numTris = m_indices.size() / 3;
    for (size_t t = 0; t < numTris; ++t) {
        uint32_t i0 = m_indices[t * 3 + 0];
        uint32_t i1 = m_indices[t * 3 + 1];
        uint32_t i2 = m_indices[t * 3 + 2];

        if (i0 < m_vertexCount && i1 < m_vertexCount && i2 < m_vertexCount) {
            const Math::Vec3& p0 = m_currentVertices[i0];
            const Math::Vec3& p1 = m_currentVertices[i1];
            const Math::Vec3& p2 = m_currentVertices[i2];

            Math::Vec3 normal = (p1 - p0).cross(p2 - p0);
            m_currentNormals[i0] += normal;
            m_currentNormals[i1] += normal;
            m_currentNormals[i2] += normal;
        }
    }

    for (size_t i = 0; i < m_vertexCount; ++i) {
        m_currentNormals[i] = m_currentNormals[i].safeNormalize(Math::Vec3::up());
    }
}

} // namespace Luma::CRXSH::Gameplay

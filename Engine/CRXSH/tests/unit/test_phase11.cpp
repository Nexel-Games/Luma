#include <gtest/gtest.h>
#include <Luma/CRXSH/Gameplay/AnimatedCharacter.hpp>
#include <Luma/CRXSH/Gameplay/Ragdoll.hpp>
#include <Luma/CRXSH/Core/PhysicsWorld.hpp>
#include <Luma/CRXSH/Math/Constants.hpp>
#include <filesystem>
#include <cmath>

using namespace Luma::CRXSH;
using namespace Luma::CRXSH::Gameplay;

TEST(AnimatedCharacterTest, DefaultInitialization) {
    AnimatedCharacter character;
    EXPECT_FALSE(character.isLoaded());
    EXPECT_FALSE(character.hasRagdollSkin());
    EXPECT_EQ(character.getVertexCount(), 0u);
    EXPECT_EQ(character.getIndexCount(), 0u);
    EXPECT_EQ(character.getTriangleCount(), 0u);
    EXPECT_EQ(character.getState(), AnimationState::Idle);
    EXPECT_FLOAT_EQ(character.getYaw(), 0.0f);
}

TEST(AnimatedCharacterTest, LoadBinaryAsset) {
    AnimatedCharacter character;
    std::vector<std::string> candidatePaths = {
        "assets/cutie_character.bin",
        "../apps/PhysicsSandbox/assets/cutie_character.bin",
        "../../apps/PhysicsSandbox/assets/cutie_character.bin",
        "d:/Luma Physics SDK/apps/PhysicsSandbox/assets/cutie_character.bin"
    };

    std::string foundPath;
    for (const auto& path : candidatePaths) {
        if (std::filesystem::exists(path)) {
            foundPath = path;
            break;
        }
    }

    if (foundPath.empty()) {
        GTEST_SKIP() << "cutie_character.bin not found in test search paths; skipping asset load test.";
        return;
    }

    ASSERT_TRUE(character.loadFromFile(foundPath));
    EXPECT_TRUE(character.isLoaded());
    EXPECT_TRUE(character.hasRagdollSkin());
    EXPECT_EQ(character.getVertexCount(), 17336u);
    EXPECT_EQ(character.getIndexCount(), 103440u);
    EXPECT_EQ(character.getTriangleCount(), 34480u);

    // Verify all 4 required animation clips exist
    const auto* idleClip = character.getClip("idle");
    const auto* walkClip = character.getClip("walk");
    const auto* runClip = character.getClip("run");
    const auto* jumpClip = character.getClip("jump");

    ASSERT_NE(idleClip, nullptr);
    ASSERT_NE(walkClip, nullptr);
    ASSERT_NE(runClip, nullptr);
    ASSERT_NE(jumpClip, nullptr);

    EXPECT_GT(idleClip->numFrames, 0u);
    EXPECT_GT(walkClip->numFrames, 0u);
    EXPECT_GT(runClip->numFrames, 0u);
    EXPECT_GT(jumpClip->numFrames, 0u);

    // Verify initial bounds
    const auto& verts = character.getCurrentVertices();
    ASSERT_EQ(verts.size(), 17336u);

    Math::Vec3 minP = verts[0];
    Math::Vec3 maxP = verts[0];
    for (const auto& v : verts) {
        minP = minP.min(v);
        maxP = maxP.max(v);
    }

    Real height = maxP.y - minP.y;
    EXPECT_GE(height, 1.5f);
    EXPECT_LE(height, 2.0f);
}

TEST(AnimatedCharacterTest, StateTransitions) {
    AnimatedCharacter character;
    // 1. Idle when stopped on ground
    character.update(0.016f, 0.0f, true, false);
    EXPECT_EQ(character.getState(), AnimationState::Idle);

    // 2. Walk when moving at moderate speed on ground
    character.update(0.016f, 2.0f, true, false);
    EXPECT_EQ(character.getState(), AnimationState::Walk);

    // 3. Run when moving fast on ground
    character.update(0.016f, 5.0f, true, false);
    EXPECT_EQ(character.getState(), AnimationState::Run);

    // 4. Run when sprint is held even at lower speed
    character.update(0.016f, 1.0f, true, true);
    EXPECT_EQ(character.getState(), AnimationState::Run);

    // 5. Jump when airborne
    character.update(0.016f, 2.0f, false, false);
    EXPECT_EQ(character.getState(), AnimationState::Jump);
}

TEST(AnimatedCharacterTest, FacingRotation) {
    AnimatedCharacter character;

    // Direct orientation set
    character.setFacingDirection(Math::Vec3{1.0f, 0.0f, 0.0f});
    EXPECT_NEAR(character.getYaw(), Math::Pi * 0.5f, 1e-3f);

    // Smooth update towards forward (0, 0, -1) -> yaw = Pi
    for (int i = 0; i < 60; ++i) {
        character.update(0.016f, 2.0f, true, false, Math::Vec3{0.0f, 0.0f, -1.0f});
    }
    EXPECT_NEAR(std::abs(character.getYaw()), Math::Pi, 0.05f);
}

TEST(AnimatedCharacterTest, NormalsComputation) {
    AnimatedCharacter character;
    std::string path = "d:/Luma Physics SDK/apps/PhysicsSandbox/assets/cutie_character.bin";
    if (!std::filesystem::exists(path)) {
        GTEST_SKIP() << "cutie_character.bin not found at path.";
        return;
    }

    ASSERT_TRUE(character.loadFromFile(path));
    const auto& normals = character.getCurrentNormals();
    ASSERT_EQ(normals.size(), character.getVertexCount());

    for (size_t i = 0; i < normals.size(); ++i) {
        Real len = normals[i].length();
        EXPECT_NEAR(len, 1.0f, 1e-2f);
        EXPECT_TRUE(normals[i].isFinite());
    }
}

TEST(AnimatedCharacterTest, RagdollMeshSkinningDeformation) {
    AnimatedCharacter character;
    std::string path = "d:/Luma Physics SDK/apps/PhysicsSandbox/assets/cutie_character.bin";
    if (!std::filesystem::exists(path)) {
        GTEST_SKIP() << "cutie_character.bin not found at path.";
        return;
    }

    ASSERT_TRUE(character.loadFromFile(path));
    ASSERT_TRUE(character.hasRagdollSkin());

    PhysicsWorldDesc wDesc;
    PhysicsWorld world(wDesc);

    RagdollDesc rDesc;
    rDesc.rootPosition = Math::Vec3{0.0f, 5.0f, 0.0f};
    Ragdoll ragdoll(world, rDesc);
    ASSERT_TRUE(ragdoll.isValid());
    EXPECT_EQ(ragdoll.getBoneCount(), 11u);

    // Initial update from ragdoll
    character.updateFromRagdoll(ragdoll, world);

    const auto& verts = character.getCurrentVertices();
    ASSERT_EQ(verts.size(), character.getVertexCount());

    // Verify all vertices are finite and centered around root position
    Math::Vec3 minP = verts[0];
    Math::Vec3 maxP = verts[0];
    for (const auto& v : verts) {
        EXPECT_TRUE(v.isFinite());
        minP = minP.min(v);
        maxP = maxP.max(v);
    }

    // Since root is at y=5.0, pelvis is at ~5.0, head at ~5.7, feet at ~4.0
    EXPECT_NEAR((minP.y + maxP.y) * 0.5f, 5.0f, 0.5f);
    EXPECT_GT(maxP.y, 5.5f);
    EXPECT_LT(minP.y, 4.5f);

    // Apply linear impulse to ragdoll and step simulation
    ragdoll.applyImpulse(world, Math::Vec3{100.0f, 50.0f, 0.0f});
    for (int step = 0; step < 10; ++step) {
        world.step(0.016f);
    }

    // Update character mesh again
    character.updateFromRagdoll(ragdoll, world);
    const auto& movedVerts = character.getCurrentVertices();

    Math::Vec3 newMinP = movedVerts[0];
    Math::Vec3 newMaxP = movedVerts[0];
    for (const auto& v : movedVerts) {
        EXPECT_TRUE(v.isFinite());
        newMinP = newMinP.min(v);
        newMaxP = newMaxP.max(v);
    }

    // Ragdoll has moved positively along X
    EXPECT_GT(newMinP.x, minP.x);
    EXPECT_GT(newMaxP.x, maxP.x);

    // Normals remain unit length and finite
    const auto& normals = character.getCurrentNormals();
    for (const auto& n : normals) {
        EXPECT_TRUE(n.isFinite());
        EXPECT_NEAR(n.length(), 1.0f, 1e-2f);
    }
}

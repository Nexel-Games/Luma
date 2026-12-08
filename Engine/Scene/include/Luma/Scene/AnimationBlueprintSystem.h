#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "Luma/Asset/AssetId.h"
#include "Luma/Core/Registration.h"
#include "Luma/Core/Types.h"
#include "Luma/Scene/AnimationGraph.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma {

// Host-supplied asset resolution for the Animation Blueprint runtime. The Scene
// module has no project root of its own, so both the editor (Play-in-Editor and
// the editing-time viewport preview) and the standalone runtime inject their own
// resolvers. The retarget-through-rig path itself is shared engine code
// (Luma/Rig/RigRetarget.h), so cross-naming retargeting is identical everywhere.
struct AnimationBlueprintSystemServices {
    // /Game or /Engine virtual path → on-disk ".lskmesh" file.
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveSkeletalMesh;
    // virtual path → ".labg" Animation Blueprint file.
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveBlueprint;
    // virtual path → ".lanim" animation clip file.
    std::function<std::optional<std::filesystem::path>(std::string_view)> resolveAnimation;
    // Skeleton AssetId (as stored in a skin binding or a clip's sourceSkeleton)
    // → its ".lskeleton" package file (its ".lrig" sidecar sits beside it).
    std::function<std::optional<std::filesystem::path>(const AssetId&)> resolveSkeletonAsset;
};

// Drives every entity that has an AnimationBlueprintComponent + a skeletal
// MeshRendererComponent: lazily compiles and initializes an AnimationInstance
// (cached per entity), feeds Speed / IsMoving from the sibling
// CharacterControllerComponent, evaluates the graph, and writes the resulting
// local pose to AnimationPoseOverrideComponent. This is the engine-side system
// that gives a standalone build the same animated character the editor shows;
// the editor reuses this exact class for its viewport preview while editing.
class AnimationBlueprintSystem final : public ISceneSystem {
public:
    explicit AnimationBlueprintSystem(AnimationBlueprintSystemServices services);
    ~AnimationBlueprintSystem() override;

    AnimationBlueprintSystem(const AnimationBlueprintSystem&) = delete;
    AnimationBlueprintSystem& operator=(const AnimationBlueprintSystem&) = delete;

    std::string_view Id() const override { return "Engine.AnimationBlueprint"; }
    void Update(Scene& scene, f64 seconds) override;
    void OnPlayEnd(Scene& scene) override;

    // Drops every cached AnimationInstance (forcing a recompile next evaluate).
    void Reset();

private:
    struct Runtime;
    AnimationBlueprintSystemServices m_services;
    std::unordered_map<u32, std::unique_ptr<Runtime>> m_runtimes;
};

// Registers an AnimationBlueprintSystem (id "Engine.AnimationBlueprint") into
// `registry`. `order` places it after CharacterControllerSystem (order 10) so
// the pose reflects the frame's movement. `services` is copied into the system.
[[nodiscard]] RegistrationToken RegisterAnimationBlueprintSystem(
    SceneSystemRegistry& registry, AnimationBlueprintSystemServices services, i32 order = 15);

}  // namespace Luma

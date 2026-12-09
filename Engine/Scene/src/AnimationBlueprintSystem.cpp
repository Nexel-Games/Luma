#include "Luma/Scene/AnimationBlueprintSystem.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <unordered_set>

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Core/Log.h"
#include "Luma/Rig/RigRetarget.h"
#include "Luma/Scene/AnimationBlueprintDocument.h"
#include "Luma/Scene/Components.h"

namespace Luma {

struct AnimationBlueprintSystem::Runtime {
    std::string blueprint;              // the compiled blueprint's virtual path
    std::string mesh;                   // the mesh virtual path it was built for
    LumaSkeletonData skeleton;          // target skeleton (outlives Evaluate)
    std::optional<AnimationInstance> instance;
    std::string lastError;
};

AnimationBlueprintSystem::AnimationBlueprintSystem(AnimationBlueprintSystemServices services)
    : m_services(std::move(services)) {}

AnimationBlueprintSystem::~AnimationBlueprintSystem() = default;

void AnimationBlueprintSystem::Reset() { m_runtimes.clear(); }

void AnimationBlueprintSystem::OnPlayEnd(Scene& /*scene*/) { m_runtimes.clear(); }

void AnimationBlueprintSystem::Update(Scene& scene, f64 seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) return;
    auto& registry = scene.Registry();
    std::unordered_set<u32> active;

    for (Entity entity : registry.view<AnimationBlueprintComponent, MeshRendererComponent>()) {
        const u32 key = static_cast<u32>(entt::to_integral(entity));
        auto& component = registry.get<AnimationBlueprintComponent>(entity);
        const auto& mesh = registry.get<MeshRendererComponent>(entity);
        if (!component.playing || component.blueprint.empty() || !mesh.skeletal || mesh.mesh.empty()) {
            registry.remove<AnimationPoseOverrideComponent>(entity);
            m_runtimes.erase(key);
            continue;
        }
        active.insert(key);

        auto& runtimePtr = m_runtimes[key];
        if (!runtimePtr) runtimePtr = std::make_unique<Runtime>();
        Runtime& runtime = *runtimePtr;

        if (!runtime.instance || runtime.blueprint != component.blueprint || runtime.mesh != mesh.mesh) {
            auto fail = [&](std::string message) {
                if (runtime.lastError != message) {
                    runtime.lastError = std::move(message);
                    LUMA_USER_WARN("Animation Blueprint", "{}", runtime.lastError);
                }
                runtime.instance.reset();
                registry.remove<AnimationPoseOverrideComponent>(entity);
            };
            runtime.blueprint = component.blueprint;
            runtime.mesh = mesh.mesh;
            runtime.instance.reset();

            const auto meshFile =
                m_services.resolveSkeletalMesh ? m_services.resolveSkeletalMesh(mesh.mesh) : std::nullopt;
            const auto blueprintFile =
                m_services.resolveBlueprint ? m_services.resolveBlueprint(component.blueprint) : std::nullopt;
            if (!meshFile || !blueprintFile) { fail("Animation Blueprint asset is missing."); continue; }

            std::string error;
            const auto skinned = LumaSkinnedMeshIO::ReadSkinnedMesh(*meshFile, &error);
            if (!skinned) { fail("Could not load skeletal mesh for Animation Blueprint: " + error); continue; }
            const auto skeletonFile =
                m_services.resolveSkeletonAsset ? m_services.resolveSkeletonAsset(skinned->skin.skeletonAsset)
                                                : std::nullopt;
            if (!skeletonFile) { fail("Skeletal mesh has no resolvable skeleton asset."); continue; }
            const auto skeleton = LumaSkeletonIO::ReadSkeleton(*skeletonFile);
            if (!skeleton) { fail("Could not load Animation Blueprint skeleton."); continue; }
            runtime.skeleton = *skeleton;

            std::ifstream input(*blueprintFile, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            AnimationBlueprintDocument document;
            if (!input || !AnimationBlueprintDocument::FromJsonText(text, document, &error)) {
                fail("Could not load Animation Blueprint: " + error);
                continue;
            }

            AnimationGraphCompileContext context;
            context.targetSkeleton = &runtime.skeleton;
            context.loadAnimation = [this](std::string_view path, AnimationClipSourceData& result,
                                           std::string* loadError) {
                const auto file = m_services.resolveAnimation ? m_services.resolveAnimation(path) : std::nullopt;
                if (!file) {
                    if (loadError) *loadError = "Animation clip asset is missing: " + std::string(path);
                    return false;
                }
                auto clip = LumaAnimationIO::ReadAnimation(*file, loadError);
                if (!clip) return false;
                result.clip = std::move(*clip);
                const auto sourceFile = m_services.resolveSkeletonAsset
                                            ? m_services.resolveSkeletonAsset(result.clip.skeletonAsset)
                                            : std::nullopt;
                if (!sourceFile) {
                    if (loadError) *loadError = "Animation source skeleton is missing.";
                    return false;
                }
                const auto sourceSkeleton = LumaSkeletonIO::ReadSkeleton(*sourceFile);
                if (!sourceSkeleton) {
                    if (loadError) *loadError = "Could not read animation source skeleton.";
                    return false;
                }
                result.sourceSkeleton = *sourceSkeleton;
                result.sourceSkeletonPath = sourceFile->string();
                return true;
            };
            // Cross-character playback: when name-based retargeting fails (a
            // differently-named source skeleton, e.g. a Mixamo rig), route the
            // clip through the Luma rig via each skeleton's ".lrig" sidecar.
            context.retargetThroughRig =
                [targetPkg = *skeletonFile, targetSkel = &runtime.skeleton](
                    const AnimationClipSourceData& src, LumaAnimationClipData& out,
                    std::string* retargetError) {
                    return Rig::RetargetClipThroughRigSidecars(targetPkg, *targetSkel,
                                                               src.sourceSkeletonPath, src.sourceSkeleton,
                                                               src.clip, out, retargetError);
                };

            CompiledAnimationGraph compiled;
            AnimationGraphDiagnostic diagnostic;
            if (!CompileAnimationBlueprintDocument(document, context, compiled, &diagnostic)) {
                fail("Animation Blueprint compile failed: " + diagnostic.message);
                continue;
            }
            AnimationInstance instance;
            if (!instance.Initialize(std::move(compiled), &error)) {
                fail("Animation Blueprint runtime initialization failed: " + error);
                continue;
            }
            runtime.instance = std::move(instance);
            runtime.lastError.clear();
        }

        if (!runtime.instance) continue;

        if (const auto* controller = registry.try_get<CharacterControllerComponent>(entity)) {
            const f32 speed =
                std::min(1.0f, std::sqrt(controller->inputForward * controller->inputForward +
                                         controller->inputRight * controller->inputRight)) *
                controller->moveSpeed;
            if (!controller->speedParameter.empty())
                runtime.instance->SetFloatParameter(controller->speedParameter, speed);
            if (!controller->movingParameter.empty())
                runtime.instance->SetBooleanParameter(controller->movingParameter, speed > 0.001f);
        }

        std::vector<Math::Mat4> pose;
        std::string error;
        const f64 step = seconds * static_cast<f64>(component.speed);
        if (!runtime.instance->Evaluate(runtime.skeleton, step, pose, &error)) {
            if (runtime.lastError != error) {
                LUMA_USER_WARN("Animation Blueprint", "Evaluation failed: {}", error);
                runtime.lastError = error;
            }
            registry.remove<AnimationPoseOverrideComponent>(entity);
            continue;
        }
        registry.emplace_or_replace<AnimationPoseOverrideComponent>(entity).localTransforms = std::move(pose);
    }

    std::erase_if(m_runtimes, [&active](const auto& entry) { return !active.contains(entry.first); });
}

RegistrationToken RegisterAnimationBlueprintSystem(SceneSystemRegistry& registry,
                                                   AnimationBlueprintSystemServices services, i32 order) {
    return registry.Register(std::make_unique<AnimationBlueprintSystem>(std::move(services)), order);
}

}  // namespace Luma

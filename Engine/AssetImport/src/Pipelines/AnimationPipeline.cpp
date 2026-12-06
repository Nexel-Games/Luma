#include "Luma/AssetImport/Pipelines/AnimationPipeline.h"

namespace Luma::Import {

void DefineAnimationPipeline(SettingsBlock& block) {
    SettingField import;
    import.key = "importAnimations";
    import.label = "Import Animation Clips";
    import.tooltip = "Create one animation clip asset for each animation in the source.";
    import.category = "Animations";
    import.type = FieldType::Bool;
    block.Define(std::move(import), true);

    SettingField skeleton;
    skeleton.key = "skeletonAsset";
    skeleton.label = "Target Skeleton Asset";
    skeleton.tooltip =
        "Choose the existing Skeleton used by your mesh to reuse it for separately imported clips. "
        "Use the source Skeleton only when you also want to create a new one.";
    skeleton.category = "Animations";
    skeleton.type = FieldType::String;
    block.Define(std::move(skeleton), "");
}

void AppendAnimationRequests(const ImportScene& scene, const SettingsBlock& common,
                             const SettingsBlock& animations, const std::filesystem::path& dest,
                             std::vector<AssetRequest>& out) {
    if (!animations.GetBool("importAnimations")) {
        return;
    }

    const bool subfolders = common.GetBool("subfolders");
    const std::string prefix = common.GetString("prefixAnimation");
    const bool targetSkeletonSelected = !animations.GetString("skeletonAsset").empty();
    const auto skeletonRequestExists = [&](NodeId skeletonId) {
        for (const AssetRequest& request : out) {
            if (request.type == AssetType::Skeleton && !request.sources.empty() &&
                request.sources.front() == skeletonId) {
                return true;
            }
        }
        return false;
    };

    if (!targetSkeletonSelected) {
        for (NodeId id = 0; id < scene.nodes.size(); ++id) {
            const ImportNode& node = scene.nodes[id];
            if (!node.enabled || node.kind != NodeKind::AnimationClip || node.skeleton == kNone ||
                node.skeleton >= scene.nodes.size() || skeletonRequestExists(node.skeleton)) {
                continue;
            }
            const ImportNode& skeleton = scene.nodes[node.skeleton];
            if (skeleton.kind != NodeKind::Skeleton) {
                continue;
            }
            AssetRequest request;
            request.type = AssetType::Skeleton;
            request.sources = {node.skeleton};
            request.destFile =
                PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::Skeleton),
                            PrefixedName("SKEL_", skeleton.name), ".lskeleton");
            out.push_back(std::move(request));
        }
    }

    for (NodeId id = 0; id < scene.nodes.size(); ++id) {
        const ImportNode& node = scene.nodes[id];
        if (!node.enabled || node.kind != NodeKind::AnimationClip) {
            continue;
        }
        AssetRequest request;
        request.type = AssetType::AnimationClip;
        request.sources = {id};
        request.destFile =
            PlannedFile(dest, subfolders, SubfolderFor(common, AssetType::AnimationClip),
                        PrefixedName(prefix, node.name), ".lanim");
        out.push_back(std::move(request));
    }
}

}  // namespace Luma::Import

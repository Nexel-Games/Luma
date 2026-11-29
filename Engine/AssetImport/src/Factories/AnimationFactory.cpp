#include "Luma/AssetImport/Factories/AnimationFactory.h"

#include "Luma/Asset/LumaAnimation.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/AssetImport/Factories/MeshFactory.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/AssetImport/Translators/ModelTranslator.h"

#include <algorithm>

namespace Luma::Import {
namespace {

FactoryResult Failed(std::string error) {
    FactoryResult result;
    result.error = std::move(error);
    return result;
}

const ImportNode* NodeAt(const ImportScene& scene, NodeId id) {
    return id < scene.nodes.size() ? &scene.nodes[id] : nullptr;
}

}  // namespace

FactoryResult CreateAnimationAsset(const AssetRequest& request, const FactoryContext& context) {
    if (request.sources.empty()) {
        return Failed("Animation request has no source node");
    }
    const ImportNode* node = NodeAt(context.scene, request.sources.front());
    if (node == nullptr || node->kind != NodeKind::AnimationClip) {
        return Failed("Animation request points at a missing source clip");
    }

    std::filesystem::path skeletonFile = request.skeletonFile;
    if (skeletonFile.empty() && !request.skeletonVirtualPath.empty()) {
        const auto resolved = context.paths.ToFile(request.skeletonVirtualPath, {"lskeleton"});
        if (!resolved) {
            return Failed("Target skeleton asset '" + request.skeletonVirtualPath + "' could not be resolved");
        }
        skeletonFile = *resolved;
    }
    if (skeletonFile.empty()) {
        return Failed("Animation clip has no target skeleton asset");
    }

    const auto skeleton = LumaSkeletonIO::ReadSkeleton(skeletonFile);
    if (!skeleton) {
        return Failed("Could not read target skeleton '" + skeletonFile.string() + "'");
    }
    AssetId skeletonAsset = request.skeletonAsset;
    if (!skeletonAsset.IsValid()) {
        if (const auto metadata = ReadMetadata(skeletonFile); metadata && metadata->guid.IsValid()) {
            skeletonAsset = metadata->guid;
        } else {
            skeletonAsset = MakeAssetIdFromKey(std::filesystem::absolute(skeletonFile).string());
        }
    }
    if (!skeletonAsset.IsValid()) {
        return Failed("Target skeleton has no valid asset ID");
    }

    ModelPayloadOptions options = ModelOptionsFrom(context.settings.Meshes());
    options.combineMeshes = false;
    std::string error;
    const std::vector<LumaAnimationClipData> animations =
        ModelTranslator{}.BuildAnimations(node->sourceFile, *skeleton, skeletonAsset, options,
                                          &error, context.modelCache);
    if (animations.empty()) {
        return Failed(error.empty() ? "No compatible animation clips were found" : error);
    }
    if (node->sourceIndex >= animations.size()) {
        return Failed("Animation clip index is out of range for the source model");
    }
    const LumaAnimationClipData& clip = animations[node->sourceIndex];
    if (clip.name != node->name) {
        return Failed("Animation clip '" + node->name + "' was not present in the source model");
    }
    if (ImportCancelled(context)) {
        return Failed("Import was cancelled");
    }

    std::error_code io;
    const std::filesystem::path temp = ImportTempPath(request.destFile);
    std::filesystem::create_directories(request.destFile.parent_path(), io);
    if (!LumaAnimationIO::WriteAnimation(temp, clip)) {
        std::filesystem::remove(temp, io);
        return Failed("Could not write '" + request.destFile.filename().string() + "'");
    }
    if (ImportCancelled(context)) {
        std::filesystem::remove(temp, io);
        return Failed("Import was cancelled");
    }
    if (!ReplaceFileAtomic(temp, request.destFile, &error)) {
        return Failed(error);
    }
    return FinishAsset(context, request, request.destFile, node, "Luma.Import.Model",
                       context.settings.ToJson());
}

}  // namespace Luma::Import

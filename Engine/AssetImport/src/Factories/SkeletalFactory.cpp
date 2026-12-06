#include "Luma/AssetImport/Factories/SkeletalFactory.h"

#include "Luma/AssetImport/Factories/MeshFactory.h"
#include "Luma/AssetImport/ImportMetadata.h"
#include "Luma/AssetImport/Translators/ModelTranslator.h"
#include "Luma/Asset/LumaSkeletalMesh.h"
#include "Luma/Core/Log.h"
#include "Luma/Rig/Migration.h"

#include <algorithm>
#include <vector>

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

std::vector<std::string> MeshNamesForSkeleton(const ImportScene& scene, NodeId skeletonId) {
    std::vector<std::string> names;
    for (const ImportNode& node : scene.nodes) {
        if (node.kind == NodeKind::SkeletalMesh && node.enabled && node.skeleton == skeletonId) {
            names.push_back(node.name);
        }
    }
    if (names.empty()) {
        for (const ImportNode& node : scene.nodes) {
            if (node.kind == NodeKind::SkeletalMesh && node.skeleton == skeletonId) {
                names.push_back(node.name);
            }
        }
    }
    return names;
}

const ImportNode* FindMaterial(const ImportScene& scene, const std::filesystem::path& source,
                              const std::string& name) {
    for (const ImportNode& node : scene.nodes) {
        if (node.kind == NodeKind::Material && node.name == name && node.sourceFile == source) {
            return &node;
        }
    }
    return nullptr;
}

FactoryResult WriteSkeleton(const AssetRequest& request, const FactoryContext& context,
                            const ImportNode& node, const Luma::LumaSkeletonData& skeleton) {
    if (ImportCancelled(context)) {
        return Failed("Import was cancelled");
    }
    std::error_code io;
    const std::filesystem::path temp = ImportTempPath(request.destFile);
    std::filesystem::create_directories(request.destFile.parent_path(), io);
    if (!Luma::LumaSkeletonIO::WriteSkeleton(temp, skeleton)) {
        std::filesystem::remove(temp, io);
        return Failed("Could not write '" + request.destFile.filename().string() + "'");
    }
    if (ImportCancelled(context)) {
        std::filesystem::remove(temp, io);
        return Failed("Import was cancelled");
    }
    std::string error;
    if (!ReplaceFileAtomic(temp, request.destFile, &error)) {
        return Failed(error);
    }
    return FinishAsset(context, request, request.destFile, &node, "Luma.Import.Model",
                       context.settings.ToJson());
}

// Migrate-on-import: auto-map the imported skeleton onto the Luma humanoid rig,
// generate the control rig, and persist it as a `.lrig` sidecar next to the
// skeleton asset. Best-effort and always-on; a non-character skeleton (few
// required slots mapped) is left un-rigged and only logged to the engine log.
void WritePersistedRig(const std::filesystem::path& skeletonFile,
                       const Luma::LumaSkeletonData& skeleton) {
    std::vector<Luma::Rig::RigJointInput> joints;
    joints.reserve(skeleton.joints.size());
    for (const Luma::LumaJoint& j : skeleton.joints) {
        Luma::Rig::RigJointInput in;
        in.name = j.name;
        in.parentIndex = j.parentIndex;
        in.localBind = j.localBindTransform;
        joints.push_back(std::move(in));
    }

    const Luma::Rig::RigMigration migration = Luma::Rig::MigrateSkeleton(joints);
    const std::string name = skeleton.name.empty() ? skeletonFile.stem().string() : skeleton.name;

    // Not a humanoid character (a prop, a partial skeleton): skip the sidecar.
    if (migration.RequiredCoverage() < 0.6f) {
        LUMA_LOG_INFO("Rig", "'{}' is not a humanoid match ({}/{} required bones); no rig built.",
                      name, migration.requiredMapped, migration.requiredSlots);
        return;
    }

    std::filesystem::path rigFile = skeletonFile;
    rigFile.replace_extension(".lrig");
    if (!Luma::Rig::WriteRigDocument(rigFile, migration)) {
        LUMA_LOG_WARN("Rig", "Could not write the rig for '{}'.", name);
        return;
    }
    if (migration.rig.success) {
        LUMA_USER_INFO("Rig", "Rigged '{}' onto the Luma humanoid rig: {}/{} required bones, {} controls.",
                       name, migration.requiredMapped, migration.requiredSlots,
                       migration.rig.controls.size());
    } else {
        LUMA_USER_WARN("Rig", "Mapped '{}' ({}/{} required bones) but the rig needs attention \xe2\x80\x94 "
                              "open it in the Rig Builder.",
                       name, migration.requiredMapped, migration.requiredSlots);
    }
}

}  // namespace

FactoryResult CreateSkeletonAsset(const AssetRequest& request, const FactoryContext& context) {
    if (request.sources.empty()) {
        return Failed("Skeleton request has no source node");
    }
    const ImportNode* node = NodeAt(context.scene, request.sources.front());
    if (node == nullptr || node->kind != NodeKind::Skeleton) {
        return Failed("Skeleton request points at a missing source node");
    }
    const std::vector<std::string> names = MeshNamesForSkeleton(context.scene, request.sources.front());
    if (names.empty()) {
        return Failed("Skeleton has no enabled skinned meshes");
    }

    ModelPayloadOptions options = ModelOptionsFrom(context.settings.Meshes());
    options.combineMeshes = false;
    Luma::LumaSkeletonData skeleton;
    std::string error;
    const std::vector<Luma::LumaSkinnedMeshData> meshes =
        ModelTranslator{}.BuildSkinnedMeshes(node->sourceFile, names, options, skeleton, &error,
                                             context.modelCache);
    if (meshes.empty()) {
        return Failed(error.empty() ? "The source skeleton could not be built" : error);
    }
    FactoryResult result = WriteSkeleton(request, context, *node, skeleton);
    if (result.ok) WritePersistedRig(request.destFile, skeleton);  // migrate-on-import
    return result;
}

FactoryResult CreateSkeletalMeshAsset(const AssetRequest& request, const FactoryContext& context) {
    if (request.sources.empty()) {
        return Failed("Skeletal mesh request has no source node");
    }
    const ImportNode* node = NodeAt(context.scene, request.sources.front());
    if (node == nullptr || node->kind != NodeKind::SkeletalMesh) {
        return Failed("Skeletal mesh request points at a missing source node");
    }
    const ImportNode* skeletonNode = NodeAt(context.scene, node->skeleton);
    if (skeletonNode == nullptr || skeletonNode->kind != NodeKind::Skeleton) {
        return Failed("Skeletal mesh has no valid skeleton source node");
    }
    if (!request.skeletonAsset.IsValid()) {
        return Failed("Skeletal mesh request has no planned skeleton asset reference");
    }

    ModelPayloadOptions options = ModelOptionsFrom(context.settings.Meshes());
    // Skeletal meshes combine on their own setting (default on), not the static
    // Combine Meshes flag.
    options.combineMeshes = context.settings.Meshes().GetBool("combineSkeletalMeshes");
    Luma::LumaSkeletonData skeleton;
    std::string error;
    const std::vector<std::string> names = MeshNamesForSkeleton(context.scene, node->skeleton);
    if (names.empty()) {
        return Failed("Skeletal mesh has no enabled meshes sharing its skeleton");
    }
    std::vector<Luma::LumaSkinnedMeshData> built =
        ModelTranslator{}.BuildSkinnedMeshes(node->sourceFile, names, options, skeleton, &error,
                                             context.modelCache);
    // Combining yields a single merged mesh (a section per part sharing the
    // skeleton); otherwise pick the part this request names.
    std::vector<Luma::LumaSkinnedMeshData>::iterator selected;
    if (options.combineMeshes) {
        selected = built.begin();
    } else {
        selected = std::find_if(built.begin(), built.end(),
                                [&](const Luma::LumaSkinnedMeshData& mesh) {
                                    return mesh.mesh.name == node->name;
                                });
    }
    if (selected == built.end()) {
        return Failed(error.empty() ? "The skeletal mesh could not be built" : error);
    }

    Luma::LumaSkinnedMeshData& mesh = *selected;
    mesh.skin.skeletonAsset = request.skeletonAsset;
    for (Luma::LumaSubmesh& section : mesh.mesh.submeshes) {
        const ImportNode* material = FindMaterial(context.scene, node->sourceFile, section.materialName);
        if (material != nullptr && material->enabled) {
            section.materialName = VirtualPathFor(context, PlannedAssetFile(context, request, *material));
        }
    }
    if (!mesh.IsValid(skeleton, &error)) {
        return Failed(error);
    }
    if (ImportCancelled(context)) {
        return Failed("Import was cancelled");
    }

    std::error_code io;
    const std::filesystem::path temp = ImportTempPath(request.destFile);
    std::filesystem::create_directories(request.destFile.parent_path(), io);
    if (!Luma::LumaSkinnedMeshIO::WriteSkinnedMesh(temp, mesh, skeleton)) {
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

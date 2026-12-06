#include "Luma/Asset/AssetTypeRegistry.h"
#include "Luma/AssetImport/Pipelines/ImportPlan.h"

#include "Luma/AssetImport/Pipelines/AudioPipeline.h"
#include "Luma/AssetImport/Pipelines/AnimationPipeline.h"
#include "Luma/AssetImport/Pipelines/CommonPipeline.h"
#include "Luma/AssetImport/Pipelines/MaterialPipeline.h"
#include "Luma/AssetImport/Pipelines/MeshPipeline.h"
#include "Luma/AssetImport/Pipelines/TexturePipeline.h"
#include "Luma/AssetImport/ImportMetadata.h"

#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace Luma::Import {

bool EnabledMeshUses(const ImportScene& scene, NodeId material) {
    for (const ImportNode& node : scene.nodes) {
        if ((node.kind != NodeKind::Mesh && node.kind != NodeKind::SkeletalMesh) || !node.enabled) {
            continue;
        }
        for (NodeId id : node.meshMaterials) {
            if (id == material) {
                return true;
            }
        }
    }
    return false;
}

bool MaterialUsesTexture(const MaterialDesc& material, NodeId texture) {
    return material.baseColorTex.texture == texture || material.normalTex.texture == texture ||
           material.metallicRoughnessTex.texture == texture || material.occlusionTex.texture == texture ||
           material.emissiveTex.texture == texture || material.opacityTex.texture == texture;
}

bool TextureIsStandalone(const ImportScene& scene, const ImportNode& texture) {
    for (const ImportNode& node : scene.nodes) {
        if ((node.kind == NodeKind::Mesh || node.kind == NodeKind::SkeletalMesh) &&
            node.parent == texture.parent) {
            return false;
        }
    }
    return true;
}

namespace {

ConflictPolicy PolicyFrom(std::string_view label) {
    if (label == "Overwrite") {
        return ConflictPolicy::Overwrite;
    }
    if (label == "Skip") {
        return ConflictPolicy::Skip;
    }
    return ConflictPolicy::KeepBoth;
}

std::filesystem::path WithSuffix(const std::filesystem::path& file, int index) {
    const std::string name = file.stem().string() + "_" + std::to_string(index) + file.extension().string();
    return file.parent_path() / name;
}

bool PathExists(const std::filesystem::path& file) {
    std::error_code error;
    return std::filesystem::exists(file, error);
}

AssetId PlannedAssetId(const std::filesystem::path& file) {
    if (const auto metadata = ReadMetadata(file); metadata && metadata->guid.IsValid()) {
        return metadata->guid;
    }
    return MakeAssetIdFromKey(std::filesystem::absolute(file).string());
}

void ApplyConflicts(ImportPlan& plan, const ImportScene& scene, const SettingsBlock& common,
                    const SettingsBlock& materials, const SettingsBlock& animations) {
    const ConflictPolicy policy = PolicyFrom(common.GetString("conflict"));
    const bool reuseExisting = materials.GetString("materialMode") == "Use Existing";
    std::unordered_set<std::string> taken;
    for (AssetRequest& request : plan.requests) {
        const bool lookup = reuseExisting && request.type == AssetType::Material && PathExists(request.destFile);
        if (lookup) {
            request.exists = true;
            request.policy = ConflictPolicy::Skip;
            taken.insert(request.destFile.generic_string());
            continue;
        }
        request.policy = policy;
        if (policy == ConflictPolicy::KeepBoth) {
            std::filesystem::path file = request.destFile;
            int index = 1;
            while (PathExists(file) || taken.contains(file.generic_string())) {
                file = WithSuffix(request.destFile, index++);
            }
            request.destFile = file;
            request.exists = false;
        } else {
            request.exists = PathExists(request.destFile);
        }
        taken.insert(request.destFile.generic_string());
    }

    std::unordered_map<NodeId, std::pair<AssetId, std::filesystem::path>> skeletonAssets;
    for (const AssetRequest& request : plan.requests) {
        if (request.type == AssetType::Skeleton && !request.sources.empty()) {
            skeletonAssets[request.sources.front()] =
                {PlannedAssetId(request.destFile), request.destFile};
        }
    }
    for (AssetRequest& request : plan.requests) {
        if ((request.type != AssetType::SkeletalMesh && request.type != AssetType::AnimationClip) ||
            request.sources.empty() ||
            request.sources.front() >= scene.nodes.size()) {
            continue;
        }
        // Animation clips may be imported separately from their mesh. In that
        // case an explicit target skeleton must win over the source file's
        // embedded skeleton request, or the clip gets a fresh skeleton ID and
        // cannot be played by the already imported mesh.
        if (request.type == AssetType::AnimationClip) {
            request.skeletonVirtualPath = animations.GetString("skeletonAsset");
            if (!request.skeletonVirtualPath.empty()) continue;
        }
        const NodeId skeletonNode = scene.nodes[request.sources.front()].skeleton;
        const auto found = skeletonAssets.find(skeletonNode);
        if (found != skeletonAssets.end()) {
            request.skeletonAsset = found->second.first;
            request.skeletonFile = found->second.second;
        } else if (request.type == AssetType::AnimationClip) {
            if (request.skeletonVirtualPath.empty()) {
                plan.warnings.push_back("Animation '" + scene.nodes[request.sources.front()].name +
                                        "' needs a target skeleton asset.");
            }
        } else {
            plan.warnings.push_back("A skeleton asset could not be planned for '" +
                                    scene.nodes[request.sources.front()].name + "'.");
        }
    }
}

}  // namespace

std::string SanitizeAssetName(std::string_view name) {
    std::string out;
    bool pending = false;
    for (unsigned char c : name) {
        if (std::isalnum(c)) {
            if (pending && !out.empty()) {
                out.push_back('_');
            }
            pending = false;
            out.push_back(static_cast<char>(c));
        } else {
            pending = true;
        }
    }
    if (out.empty()) {
        return "Asset";
    }
    return out;
}

std::string PrefixedName(std::string_view prefix, std::string_view stem) {
    const std::string clean = SanitizeAssetName(stem);
    if (!prefix.empty() && clean.starts_with(prefix)) {
        return clean;
    }
    return std::string(prefix) + clean;
}

std::string SubfolderName(std::string_view requested) {
    // One folder level: path pieces are joined with '_', and "."/".." pieces
    // (which would leave the destination) are dropped.
    auto trimmed = [](std::string s) {
        const auto first = s.find_first_not_of(" .");
        if (first == std::string::npos) return std::string{};
        const auto last = s.find_last_not_of(" .");
        return s.substr(first, last - first + 1);
    };
    std::string out;
    std::string piece;
    auto flush = [&] {
        std::string part = trimmed(piece);
        piece.clear();
        if (part.empty()) return;
        if (!out.empty()) out.push_back('_');
        out += part;
    };
    for (const char c : requested) {
        if (c == '/' || c == '\\') {
            flush();
            continue;
        }
        const bool forbidden = c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
                               c == '|' || static_cast<unsigned char>(c) < 32;
        piece.push_back(forbidden ? '_' : c);
    }
    flush();
    return out;
}

std::string SubfolderFor(const SettingsBlock& common, AssetType type) {
    const auto desc = AssetTypes().FindBuiltin(type);
    const std::string fallback = desc && !desc->importFolder.empty() ? desc->importFolder : "Meshes";
    const std::string key = "folder" + fallback;
    std::string name = SubfolderName(common.GetString(key));
    return name.empty() ? std::string(fallback) : name;
}

std::filesystem::path PlannedFile(const std::filesystem::path& destFolder, bool subfolders,
                                  std::string_view subfolder, std::string_view name, std::string_view extension) {
    std::filesystem::path dir = destFolder;
    if (subfolders) {
        dir /= std::string(subfolder);
    }
    std::string ext(extension);
    if (!ext.empty() && ext.front() != '.') {
        ext.insert(ext.begin(), '.');
    }
    return dir / (std::string(name) + ext);
}

PipelineStack::PipelineStack() {
    DefineCommonPipeline(m_common);
    DefineMeshPipeline(m_meshes);
    DefineMaterialPipeline(m_materials);
    DefineTexturePipeline(m_textures);
    DefineAudioPipeline(m_audio);
    DefineAnimationPipeline(m_animations);
}

SettingsBlock& PipelineStack::Common() { return m_common; }
SettingsBlock& PipelineStack::Meshes() { return m_meshes; }
SettingsBlock& PipelineStack::Materials() { return m_materials; }
SettingsBlock& PipelineStack::Textures() { return m_textures; }
SettingsBlock& PipelineStack::Audio() { return m_audio; }
SettingsBlock& PipelineStack::Animations() { return m_animations; }
const SettingsBlock& PipelineStack::Common() const { return m_common; }
const SettingsBlock& PipelineStack::Meshes() const { return m_meshes; }
const SettingsBlock& PipelineStack::Materials() const { return m_materials; }
const SettingsBlock& PipelineStack::Textures() const { return m_textures; }
const SettingsBlock& PipelineStack::Audio() const { return m_audio; }
const SettingsBlock& PipelineStack::Animations() const { return m_animations; }

std::vector<SettingsBlock*> PipelineStack::Blocks() {
    return {&m_common, &m_meshes, &m_materials, &m_textures, &m_audio, &m_animations};
}

ImportPlan PipelineStack::BuildPlan(const ImportScene& scene, const std::filesystem::path& destFolder) const {
    ImportPlan plan;
    AppendMeshRequests(scene, m_common, m_meshes, destFolder, plan.requests);
    AppendMaterialRequests(scene, m_common, m_materials, destFolder, plan.requests, plan.warnings);
    AppendTextureRequests(scene, m_common, m_materials, m_textures, destFolder, plan.requests, plan.warnings);
    AppendSoundRequests(scene, m_common, destFolder, plan.requests);
    AppendAnimationRequests(scene, m_common, m_animations, destFolder, plan.requests);
    if (m_meshes.GetBool("combineMeshes") &&
        std::any_of(scene.nodes.begin(), scene.nodes.end(), [](const ImportNode& node) {
            return node.kind == NodeKind::SkeletalMesh && node.enabled;
        })) {
        plan.warnings.push_back("Combine Meshes applies only to static meshes; skeletal meshes remain separate.");
    }
    ApplyConflicts(plan, scene, m_common, m_materials, m_animations);
    return plan;
}

SerialValue PipelineStack::ToJson() const {
    SerialValue json = SerialValue::MakeObject();
    json["Common"] = m_common.ToJson();
    json["Meshes"] = m_meshes.ToJson();
    json["Materials"] = m_materials.ToJson();
    json["Textures"] = m_textures.ToJson();
    json["Audio"] = m_audio.ToJson();
    json["Animations"] = m_animations.ToJson();
    return json;
}

void PipelineStack::FromJson(const SerialValue& json) {
    if (const SerialValue* common = json.Find("Common")) {
        m_common.FromJson(*common);
    }
    if (const SerialValue* meshes = json.Find("Meshes")) {
        m_meshes.FromJson(*meshes);
    }
    if (const SerialValue* materials = json.Find("Materials")) {
        m_materials.FromJson(*materials);
    }
    if (const SerialValue* textures = json.Find("Textures")) {
        m_textures.FromJson(*textures);
    }
    if (const SerialValue* audio = json.Find("Audio")) {
        m_audio.FromJson(*audio);
    }
    if (const SerialValue* animations = json.Find("Animations")) {
        m_animations.FromJson(*animations);
    }
}

}  // namespace Luma::Import

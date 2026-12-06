// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Importers/CharacterImporter.hpp"

#include <assimp/Importer.hpp>
#include <assimp/config.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace lrb::importers
{
namespace
{

std::string ToLowerExt(std::string_view ext)
{
    std::string out(ext);
    for (char& ch : out)
    {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

math::Mat4 ToMat4(const aiMatrix4x4& m) noexcept
{
    // Assimp aiMatrix4x4 is row-major; GLM mat4 is column-major.
    return math::Mat4(
        m.a1, m.b1, m.c1, m.d1,
        m.a2, m.b2, m.c2, m.d2,
        m.a3, m.b3, m.c3, m.d3,
        m.a4, m.b4, m.c4, m.d4);
}

math::Transform DecomposeAssimpMatrix(const aiMatrix4x4& m) noexcept
{
    aiVector3D scaling;
    aiQuaternion rotation;
    aiVector3D position;
    m.Decompose(scaling, rotation, position);

    math::Transform t;
    t.position = math::Vec3(position.x, position.y, position.z);
    t.rotation = glm::normalize(math::Quat(rotation.w, rotation.x, rotation.y, rotation.z));
    t.scale = math::Vec3(scaling.x, scaling.y, scaling.z);
    return t;
}

void CollectNodeAncestors(
    const aiNode* node,
    const std::unordered_map<const aiNode*, const aiNode*>& parentMap,
    std::unordered_set<std::string>& requiredBoneNames)
{
    const aiNode* cur = node;
    while (cur != nullptr)
    {
        requiredBoneNames.insert(cur->mName.C_Str());
        auto it = parentMap.find(cur);
        cur = (it != parentMap.end()) ? it->second : nullptr;
    }
}

void BuildNodeLookup(
    const aiNode* node,
    const aiNode* parent,
    const math::Mat4& parentGlobal,
    std::unordered_map<std::string, const aiNode*>& nameToNode,
    std::unordered_map<const aiNode*, const aiNode*>& parentMap,
    std::unordered_map<unsigned int, math::Mat4>& meshIndexToGlobal)
{
    if (!node) return;
    const math::Mat4 global = parentGlobal * ToMat4(node->mTransformation);
    nameToNode[node->mName.C_Str()] = node;
    parentMap[node] = parent;
    for (unsigned int i = 0; i < node->mNumMeshes; ++i)
    {
        meshIndexToGlobal.try_emplace(node->mMeshes[i], global);
    }
    for (unsigned int i = 0; i < node->mNumChildren; ++i)
    {
        BuildNodeLookup(node->mChildren[i], node, global, nameToNode, parentMap, meshIndexToGlobal);
    }
}

void ExtractSkeletonHierarchy(
    const aiNode* node,
    std::uint32_t parentBoneIndex,
    const math::Mat4& parentGlobal,
    const std::unordered_set<std::string>& requiredBoneNames,
    const std::unordered_map<std::string, math::Mat4>& inverseBindMap,
    assets::SkeletonData& outSkeleton,
    std::unordered_map<std::string, std::uint32_t>& outBoneNameToIndex)
{
    if (!node) return;

    const std::string nodeName = node->mName.C_Str();
    const math::Transform localTransform = DecomposeAssimpMatrix(node->mTransformation);
    const math::Mat4 globalMatrix = parentGlobal * ToMat4(node->mTransformation);

    std::uint32_t currentParentForChildren = parentBoneIndex;
    if (requiredBoneNames.contains(nodeName))
    {
        const auto boneIdx = static_cast<std::uint32_t>(outSkeleton.bones.size());
        assets::BoneData bone;
        bone.index = boneIdx;
        bone.parentIndex = parentBoneIndex;
        bone.name = nodeName;
        bone.localBindTransform = localTransform;
        bone.globalBindMatrix = globalMatrix;

        auto ibmIt = inverseBindMap.find(nodeName);
        bone.inverseBindMatrix = (ibmIt != inverseBindMap.end())
            ? ibmIt->second
            : glm::inverse(globalMatrix);

        outSkeleton.bones.push_back(std::move(bone));
        outBoneNameToIndex[nodeName] = boneIdx;

        if (parentBoneIndex == assets::kInvalidBoneIndex)
        {
            outSkeleton.rootIndices.push_back(boneIdx);
        }
        else
        {
            outSkeleton.bones[parentBoneIndex].children.push_back(boneIdx);
        }

        currentParentForChildren = boneIdx;
    }

    for (unsigned int i = 0; i < node->mNumChildren; ++i)
    {
        ExtractSkeletonHierarchy(
            node->mChildren[i],
            currentParentForChildren,
            globalMatrix,
            requiredBoneNames,
            inverseBindMap,
            outSkeleton,
            outBoneNameToIndex);
    }
}

} // namespace

bool AssimpCharacterImporter::SupportsExtension(std::string_view extension) const noexcept
{
    const std::string lower = ToLowerExt(extension);
    return lower == ".fbx" || lower == ".gltf" || lower == ".glb" || lower == ".obj";
}

ImportResult AssimpCharacterImporter::ImportFromFile(
    const std::filesystem::path& path,
    diagnostics::Logger& logger)
{
    ImportResult result;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
    {
        diagnostics::DiagnosticMessage msg;
        msg.severity = diagnostics::Severity::Error;
        msg.subsystem = "Importers";
        msg.errorId = "LRB_IMPORT_FILE_NOT_FOUND";
        msg.description = "Character file does not exist: " + path.string();
        msg.assetOrBoneId = path.filename().string();
        msg.suggestedResolution = "Verify the file path and try importing again.";
        logger.Log(msg);
        result.diagnostics.push_back(std::move(msg));
        return result;
    }

    const std::string ext = ToLowerExt(path.extension().string());
    if (!SupportsExtension(ext))
    {
        diagnostics::DiagnosticMessage msg;
        msg.severity = diagnostics::Severity::Error;
        msg.subsystem = "Importers";
        msg.errorId = "LRB_IMPORT_UNSUPPORTED_FORMAT";
        msg.description = "Unsupported character file extension '" + ext + "'. Supported: .fbx, .gltf, .glb, .obj.";
        msg.assetOrBoneId = path.filename().string();
        logger.Log(msg);
        result.diagnostics.push_back(std::move(msg));
        return result;
    }

    Assimp::Importer importer;
    importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
    constexpr unsigned int kImportFlags =
        aiProcess_Triangulate |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
        aiProcess_LimitBoneWeights |
        aiProcess_JoinIdenticalVertices;

    const aiScene* scene = importer.ReadFile(path.string(), kImportFlags);
    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE && scene->mNumMeshes == 0))
    {
        diagnostics::DiagnosticMessage msg;
        msg.severity = diagnostics::Severity::Error;
        msg.subsystem = "Importers";
        msg.errorId = "LRB_IMPORT_ASSIMP_FAIL";
        msg.description = std::string("Failed to import character: ") + importer.GetErrorString();
        msg.assetOrBoneId = path.filename().string();
        logger.Log(msg);
        result.diagnostics.push_back(std::move(msg));
        return result;
    }

    auto doc = std::make_shared<assets::CharacterDocument>();
    doc->sourcePath = path;
    doc->name = path.stem().string();
    doc->sourceFormat = ext.empty() ? "unknown" : ext.substr(1);

    // 1. Extract Materials
    doc->materials.reserve(scene->mNumMaterials);
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i)
    {
        const aiMaterial* aiMat = scene->mMaterials[i];
        assets::MaterialData mat;
        aiString matName;
        if (aiMat->Get(AI_MATKEY_NAME, matName) == AI_SUCCESS)
        {
            mat.name = matName.C_Str();
        }
        else
        {
            mat.name = "Material_" + std::to_string(i);
        }

        aiColor4D baseColor(0.68f, 0.70f, 0.74f, 1.0f);
        if (aiMat->Get(AI_MATKEY_BASE_COLOR, baseColor) == AI_SUCCESS ||
            aiMat->Get(AI_MATKEY_COLOR_DIFFUSE, baseColor) == AI_SUCCESS)
        {
            mat.baseColorFactor = math::Vec4(baseColor.r, baseColor.g, baseColor.b, baseColor.a);
        }

        // Prevent pitch-black clay when textures aren't bound yet
        if ((mat.baseColorFactor.r + mat.baseColorFactor.g + mat.baseColorFactor.b) < 0.08f)
        {
            mat.baseColorFactor = math::Vec4(0.68f, 0.70f, 0.74f, 1.0f);
        }

        float metallic = 0.0f;
        if (aiMat->Get(AI_MATKEY_METALLIC_FACTOR, metallic) == AI_SUCCESS)
        {
            mat.metallicFactor = metallic;
        }
        float roughness = 0.65f;
        if (aiMat->Get(AI_MATKEY_ROUGHNESS_FACTOR, roughness) == AI_SUCCESS)
        {
            mat.roughnessFactor = roughness;
        }

        aiString texPath;
        if (aiMat->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) == AI_SUCCESS ||
            aiMat->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) == AI_SUCCESS)
        {
            mat.diffuseTexturePath = texPath.C_Str();
        }
        if (aiMat->GetTexture(aiTextureType_NORMALS, 0, &texPath) == AI_SUCCESS)
        {
            mat.normalTexturePath = texPath.C_Str();
        }

        doc->materials.push_back(std::move(mat));
    }

    // 2. Collect all bone names and inverse bind matrices from meshes & animations
    std::unordered_map<std::string, const aiNode*> nameToNode;
    std::unordered_map<const aiNode*, const aiNode*> parentMap;
    std::unordered_map<unsigned int, math::Mat4> meshIndexToGlobal;
    BuildNodeLookup(scene->mRootNode, nullptr, math::Mat4(1.0f), nameToNode, parentMap, meshIndexToGlobal);

    std::unordered_set<std::string> requiredBoneNames;
    std::unordered_map<std::string, math::Mat4> inverseBindMap;

    for (unsigned int mIdx = 0; mIdx < scene->mNumMeshes; ++mIdx)
    {
        const aiMesh* mesh = scene->mMeshes[mIdx];
        for (unsigned int bIdx = 0; bIdx < mesh->mNumBones; ++bIdx)
        {
            const aiBone* bone = mesh->mBones[bIdx];
            const std::string bName = bone->mName.C_Str();
            inverseBindMap[bName] = ToMat4(bone->mOffsetMatrix);
            if (auto it = nameToNode.find(bName); it != nameToNode.end())
            {
                CollectNodeAncestors(it->second, parentMap, requiredBoneNames);
            }
            else
            {
                requiredBoneNames.insert(bName);
            }
        }
    }

    for (unsigned int aIdx = 0; aIdx < scene->mNumAnimations; ++aIdx)
    {
        const aiAnimation* anim = scene->mAnimations[aIdx];
        for (unsigned int cIdx = 0; cIdx < anim->mNumChannels; ++cIdx)
        {
            const std::string chName = anim->mChannels[cIdx]->mNodeName.C_Str();
            if (auto it = nameToNode.find(chName); it != nameToNode.end())
            {
                CollectNodeAncestors(it->second, parentMap, requiredBoneNames);
            }
        }
    }

    std::unordered_map<std::string, std::uint32_t> boneNameToIndex;
    if (scene->mRootNode && !requiredBoneNames.empty())
    {
        ExtractSkeletonHierarchy(
            scene->mRootNode,
            assets::kInvalidBoneIndex,
            math::Mat4(1.0f),
            requiredBoneNames,
            inverseBindMap,
            doc->skeleton,
            boneNameToIndex);
    }

    // 3. Extract Meshes & Skin Weights
    doc->meshes.reserve(scene->mNumMeshes);
    for (unsigned int mIdx = 0; mIdx < scene->mNumMeshes; ++mIdx)
    {
        const aiMesh* aiM = scene->mMeshes[mIdx];
        assets::MeshData mesh;
        mesh.name = aiM->mName.length > 0 ? aiM->mName.C_Str() : ("Mesh_" + std::to_string(mIdx));
        mesh.materialIndex = aiM->mMaterialIndex;
        mesh.hasNormals = aiM->HasNormals();
        mesh.hasTangents = aiM->HasTangentsAndBitangents();
        mesh.hasTexCoords = aiM->HasTextureCoords(0);
        mesh.hasSkinWeights = aiM->HasBones();

        mesh.vertices.resize(aiM->mNumVertices);
        for (unsigned int v = 0; v < aiM->mNumVertices; ++v)
        {
            auto& outV = mesh.vertices[v];
            outV.position = math::Vec3(aiM->mVertices[v].x, aiM->mVertices[v].y, aiM->mVertices[v].z);
            if (mesh.hasNormals)
            {
                outV.normal = math::Vec3(aiM->mNormals[v].x, aiM->mNormals[v].y, aiM->mNormals[v].z);
            }
            if (mesh.hasTangents)
            {
                outV.tangent = math::Vec3(aiM->mTangents[v].x, aiM->mTangents[v].y, aiM->mTangents[v].z);
            }
            if (mesh.hasTexCoords)
            {
                outV.texCoord = math::Vec2(aiM->mTextureCoords[0][v].x, aiM->mTextureCoords[0][v].y);
            }
        }

        mesh.indices.reserve(static_cast<std::size_t>(aiM->mNumFaces) * 3);
        for (unsigned int f = 0; f < aiM->mNumFaces; ++f)
        {
            const aiFace& face = aiM->mFaces[f];
            if (face.mNumIndices == 3)
            {
                mesh.indices.push_back(face.mIndices[0]);
                mesh.indices.push_back(face.mIndices[1]);
                mesh.indices.push_back(face.mIndices[2]);
            }
        }

        if (mesh.hasSkinWeights)
        {
            mesh.skinInfluences.resize(aiM->mNumVertices);
            for (unsigned int bIdx = 0; bIdx < aiM->mNumBones; ++bIdx)
            {
                const aiBone* bone = aiM->mBones[bIdx];
                const auto mapIt = boneNameToIndex.find(bone->mName.C_Str());
                if (mapIt == boneNameToIndex.end())
                {
                    continue;
                }
                const std::uint32_t skeletonBoneIndex = mapIt->second;

                for (unsigned int wIdx = 0; wIdx < bone->mNumWeights; ++wIdx)
                {
                    const aiVertexWeight& vw = bone->mWeights[wIdx];
                    if (vw.mVertexId >= mesh.skinInfluences.size() || vw.mWeight <= 0.0f)
                    {
                        continue;
                    }
                    auto& inf = mesh.skinInfluences[vw.mVertexId];
                    // Insert into first empty slot or replace smallest weight
                    std::size_t targetSlot = assets::kMaxVertexInfluences;
                    float minWeight = vw.mWeight;
                    for (std::size_t s = 0; s < assets::kMaxVertexInfluences; ++s)
                    {
                        if (inf.weights[s] == 0.0f)
                        {
                            targetSlot = s;
                            break;
                        }
                        if (inf.weights[s] < minWeight)
                        {
                            minWeight = inf.weights[s];
                            targetSlot = s;
                        }
                    }
                    if (targetSlot < assets::kMaxVertexInfluences)
                    {
                        inf.boneIndices[targetSlot] = skeletonBoneIndex;
                        inf.weights[targetSlot] = vw.mWeight;
                    }
                }
            }

            // Normalize vertex skin weights and bake bind-pose scene transform so mesh aligns with skeleton
            const math::Mat4 fallbackGlobal = meshIndexToGlobal.contains(mIdx) ? meshIndexToGlobal[mIdx] : math::Mat4(1.0f);
            for (std::size_t v = 0; v < mesh.skinInfluences.size(); ++v)
            {
                auto& inf = mesh.skinInfluences[v];
                float sum = 0.0f;
                for (float w : inf.weights) sum += w;
                math::Mat4 skinTransform(0.0f);
                if (sum > 1e-6f)
                {
                    for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
                    {
                        inf.weights[k] /= sum;
                        if (inf.weights[k] > 0.0f && inf.boneIndices[k] < doc->skeleton.bones.size())
                        {
                            const auto& b = doc->skeleton.bones[inf.boneIndices[k]];
                            skinTransform += inf.weights[k] * (b.globalBindMatrix * b.inverseBindMatrix);
                        }
                    }
                }
                else
                {
                    skinTransform = fallbackGlobal;
                }

                mesh.vertices[v].position = math::Vec3(skinTransform * math::Vec4(mesh.vertices[v].position, 1.0f));
                const math::Mat3 normalMat = math::Mat3(glm::transpose(glm::inverse(skinTransform)));
                const math::Vec3 n = normalMat * mesh.vertices[v].normal;
                const float nLen = glm::length(n);
                mesh.vertices[v].normal = nLen > 1e-5f ? (n / nLen) : math::Vec3(0.0f, 1.0f, 0.0f);
            }
        }
        else if (auto it = meshIndexToGlobal.find(mIdx); it != meshIndexToGlobal.end())
        {
            const math::Mat4& nodeGlobal = it->second;
            const math::Mat3 normalMat = math::Mat3(glm::transpose(glm::inverse(nodeGlobal)));
            for (auto& vert : mesh.vertices)
            {
                vert.position = math::Vec3(nodeGlobal * math::Vec4(vert.position, 1.0f));
                const math::Vec3 n = normalMat * vert.normal;
                const float nLen = glm::length(n);
                vert.normal = nLen > 1e-5f ? (n / nLen) : math::Vec3(0.0f, 1.0f, 0.0f);
            }
        }

        // Morph targets summary
        for (unsigned int mt = 0; mt < aiM->mNumAnimMeshes; ++mt)
        {
            const aiAnimMesh* am = aiM->mAnimMeshes[mt];
            assets::MorphTargetSummary summary;
            summary.name = am->mName.length > 0 ? am->mName.C_Str() : ("Morph_" + std::to_string(mt));
            summary.vertexCount = am->mNumVertices;
            mesh.morphTargets.push_back(std::move(summary));
        }

        doc->meshes.push_back(std::move(mesh));
    }

    // 4. Extract Animation Clips
    doc->animations.reserve(scene->mNumAnimations);
    for (unsigned int aIdx = 0; aIdx < scene->mNumAnimations; ++aIdx)
    {
        const aiAnimation* aiAnim = scene->mAnimations[aIdx];
        assets::AnimationClipData clip;
        clip.name = aiAnim->mName.length > 0 ? aiAnim->mName.C_Str() : ("Clip_" + std::to_string(aIdx));
        clip.durationTicks = aiAnim->mDuration;
        clip.ticksPerSecond = aiAnim->mTicksPerSecond > 0.0 ? aiAnim->mTicksPerSecond : 24.0;

        for (unsigned int cIdx = 0; cIdx < aiAnim->mNumChannels; ++cIdx)
        {
            const aiNodeAnim* aiCh = aiAnim->mChannels[cIdx];
            assets::BoneAnimationChannel ch;
            ch.boneName = aiCh->mNodeName.C_Str();
            if (auto it = boneNameToIndex.find(ch.boneName); it != boneNameToIndex.end())
            {
                ch.boneIndex = it->second;
            }

            ch.positionKeys.reserve(aiCh->mNumPositionKeys);
            for (unsigned int k = 0; k < aiCh->mNumPositionKeys; ++k)
            {
                ch.positionKeys.push_back({aiCh->mPositionKeys[k].mTime, math::Vec3(aiCh->mPositionKeys[k].mValue.x, aiCh->mPositionKeys[k].mValue.y, aiCh->mPositionKeys[k].mValue.z)});
            }

            ch.rotationKeys.reserve(aiCh->mNumRotationKeys);
            for (unsigned int k = 0; k < aiCh->mNumRotationKeys; ++k)
            {
                const auto& q = aiCh->mRotationKeys[k].mValue;
                ch.rotationKeys.push_back({aiCh->mRotationKeys[k].mTime, math::Quat(q.w, q.x, q.y, q.z)});
            }

            ch.scaleKeys.reserve(aiCh->mNumScalingKeys);
            for (unsigned int k = 0; k < aiCh->mNumScalingKeys; ++k)
            {
                ch.scaleKeys.push_back({aiCh->mScalingKeys[k].mTime, math::Vec3(aiCh->mScalingKeys[k].mValue.x, aiCh->mScalingKeys[k].mValue.y, aiCh->mScalingKeys[k].mValue.z)});
            }

            clip.channels.push_back(std::move(ch));
        }

        doc->animations.push_back(std::move(clip));
    }

    doc->RecomputeBounds();

    // 5. Validate before committing
    if (!CharacterImportValidator::Validate(*doc, logger, &result.diagnostics))
    {
        return result;
    }

    logger.Info(
        "Importers",
        "Imported '" + doc->name + "' (" + doc->sourceFormat + "): " +
            std::to_string(doc->meshes.size()) + " mesh(es), " +
            std::to_string(doc->GetTotalVertexCount()) + " verts, " +
            std::to_string(doc->skeleton.bones.size()) + " bone(s), " +
            std::to_string(doc->animations.size()) + " animation clip(s).");

    result.success = true;
    result.document = std::move(doc);
    return result;
}

} // namespace lrb::importers

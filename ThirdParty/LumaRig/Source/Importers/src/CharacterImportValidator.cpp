// Copyright (c) 2026 Brickstar Games. All rights reserved.

#include "LumaRig/Importers/CharacterImporter.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace lrb::importers
{
namespace
{

void EmitDiagnostic(
    diagnostics::Logger& logger,
    std::vector<diagnostics::DiagnosticMessage>* outDiagnostics,
    diagnostics::Severity severity,
    std::string_view errorId,
    std::string description,
    std::string assetOrBoneId = {},
    std::string suggestedResolution = {})
{
    diagnostics::DiagnosticMessage msg;
    msg.severity = severity;
    msg.subsystem = "Importers";
    msg.errorId = std::string(errorId);
    msg.description = std::move(description);
    msg.assetOrBoneId = std::move(assetOrBoneId);
    msg.suggestedResolution = std::move(suggestedResolution);
    logger.Log(msg);
    if (outDiagnostics)
    {
        outDiagnostics->push_back(std::move(msg));
    }
}

} // namespace

bool CharacterImportValidator::Validate(
    const assets::CharacterDocument& doc,
    diagnostics::Logger& logger,
    std::vector<diagnostics::DiagnosticMessage>* outDiagnostics)
{
    bool valid = true;

    if (doc.meshes.empty() && doc.skeleton.bones.empty())
    {
        EmitDiagnostic(
            logger, outDiagnostics, diagnostics::Severity::Error,
            "LRB_IMPORT_EMPTY_ASSET",
            "Imported asset contains neither meshes nor skeletal bones.",
            doc.name,
            "Verify the source file contains valid geometry or a skeleton.");
        return false;
    }

    // Validate meshes and skin weights
    const std::size_t boneCount = doc.skeleton.bones.size();
    const std::size_t matCount = doc.materials.size();

    for (std::size_t mIdx = 0; mIdx < doc.meshes.size(); ++mIdx)
    {
        const auto& mesh = doc.meshes[mIdx];
        if (mesh.vertices.empty())
        {
            EmitDiagnostic(
                logger, outDiagnostics, diagnostics::Severity::Warning,
                "LRB_IMPORT_EMPTY_MESH",
                "Mesh '" + mesh.name + "' has zero vertices.",
                mesh.name);
        }

        if (matCount > 0 && mesh.materialIndex >= matCount)
        {
            EmitDiagnostic(
                logger, outDiagnostics, diagnostics::Severity::Warning,
                "LRB_IMPORT_BAD_MAT_INDEX",
                "Mesh '" + mesh.name + "' references out-of-range material index.",
                mesh.name);
        }

        if (mesh.hasSkinWeights)
        {
            if (mesh.skinInfluences.size() != mesh.vertices.size())
            {
                EmitDiagnostic(
                    logger, outDiagnostics, diagnostics::Severity::Error,
                    "LRB_IMPORT_SKIN_SIZE_MISMATCH",
                    "Skin influence count does not match vertex count in mesh '" + mesh.name + "'.",
                    mesh.name);
                valid = false;
                continue;
            }

            std::size_t outOfRangeRefs = 0;
            std::size_t zeroWeightVerts = 0;
            for (const auto& inf : mesh.skinInfluences)
            {
                float sum = 0.0f;
                for (std::size_t k = 0; k < assets::kMaxVertexInfluences; ++k)
                {
                    if (inf.weights[k] > 0.0f)
                    {
                        if (inf.boneIndices[k] >= boneCount)
                        {
                            ++outOfRangeRefs;
                        }
                        sum += inf.weights[k];
                    }
                }
                if (sum <= 1e-4f)
                {
                    ++zeroWeightVerts;
                }
            }

            if (outOfRangeRefs > 0)
            {
                EmitDiagnostic(
                    logger, outDiagnostics, diagnostics::Severity::Error,
                    "LRB_IMPORT_BAD_BONE_WEIGHT_REF",
                    "Mesh '" + mesh.name + "' contains " + std::to_string(outOfRangeRefs) + " out-of-range bone weight references.",
                    mesh.name);
                valid = false;
            }
            if (zeroWeightVerts > 0)
            {
                EmitDiagnostic(
                    logger, outDiagnostics, diagnostics::Severity::Warning,
                    "LRB_IMPORT_ZERO_WEIGHT_VERTS",
                    "Mesh '" + mesh.name + "' has " + std::to_string(zeroWeightVerts) + " vertices with zero total skin weight.",
                    mesh.name,
                    "Normalize or paint skin weights in Phase 8.");
            }
        }
    }

    // Validate skeleton parent references and detect hierarchy cycles
    for (std::size_t bIdx = 0; bIdx < boneCount; ++bIdx)
    {
        const auto& bone = doc.skeleton.bones[bIdx];
        if (bone.parentIndex != assets::kInvalidBoneIndex && bone.parentIndex >= boneCount)
        {
            EmitDiagnostic(
                logger, outDiagnostics, diagnostics::Severity::Error,
                "LRB_IMPORT_INVALID_BONE_PARENT",
                "Bone '" + bone.name + "' has out-of-range parent index.",
                bone.name);
            valid = false;
        }
    }

    // Cycle check via visited-state array (0=unvisited, 1=visiting, 2=done)
    std::vector<std::uint8_t> visitState(boneCount, 0);
    for (std::size_t bIdx = 0; bIdx < boneCount; ++bIdx)
    {
        if (visitState[bIdx] != 0)
        {
            continue;
        }
        std::size_t cur = bIdx;
        std::vector<std::size_t> chain;
        bool hitCycle = false;
        while (cur < boneCount)
        {
            if (visitState[cur] == 1)
            {
                hitCycle = true;
                break;
            }
            if (visitState[cur] == 2)
            {
                break;
            }
            visitState[cur] = 1;
            chain.push_back(cur);
            const std::uint32_t parent = doc.skeleton.bones[cur].parentIndex;
            if (parent == assets::kInvalidBoneIndex)
            {
                break;
            }
            cur = parent;
        }
        if (hitCycle)
        {
            EmitDiagnostic(
                logger, outDiagnostics, diagnostics::Severity::Error,
                "LRB_IMPORT_SKELETON_CYCLE",
                "Hierarchy cycle detected involving bone '" + doc.skeleton.bones[cur].name + "'.",
                doc.skeleton.bones[cur].name);
            valid = false;
        }
        for (const std::size_t node : chain)
        {
            visitState[node] = 2;
        }
    }

    return valid;
}

} // namespace lrb::importers

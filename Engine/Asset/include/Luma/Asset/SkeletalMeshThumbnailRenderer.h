#pragma once

#include <filesystem>
#include <string>

#include "Luma/Asset/ThumbnailRenderer.h"

namespace Luma {

/** Renders a skinned mesh with its bind-pose bone hierarchy overlaid. */
class SkeletalMeshThumbnailRenderer final : public ThumbnailRenderer {
public:
    AssetType GetAssetType() const override { return AssetType::SkeletalMesh; }

    bool CanRender(const AssetId& assetId, const std::filesystem::path& nativePath) const override;
    bool RenderThumbnail(const AssetId& assetId,
                         const std::filesystem::path& nativePath,
                         const std::filesystem::path& outputPath,
                         u32 width,
                         u32 height) override;

    std::string GetRendererName() const override { return "SkeletalMeshThumbnailRenderer"; }
};

} // namespace Luma

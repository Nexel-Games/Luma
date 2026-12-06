#pragma once

#include "Luma/Asset/ThumbnailRenderer.h"

namespace Luma {

// Skeleton asset thumbnails are rendered from a compatible preview skeletal
// mesh, with its bind-pose joint hierarchy overlaid by the editor renderer.
class SkeletonThumbnailRenderer final : public ThumbnailRenderer {
public:
    AssetType GetAssetType() const override { return AssetType::Skeleton; }
    bool CanRender(const AssetId&, const std::filesystem::path& nativePath) const override;
    bool RenderThumbnail(const AssetId& assetId, const std::filesystem::path& nativePath,
                         const std::filesystem::path& outputPath, u32 width, u32 height) override;
    std::string GetRendererName() const override { return "SkeletonThumbnailRenderer"; }
};

} // namespace Luma

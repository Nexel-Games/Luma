#pragma once

#include "Luma/Asset/ThumbnailRenderer.h"

namespace Luma {

// Renders a 128x128 procedural particle-burst thumbnail from a .lumex/.lmuex
// system asset's emitter colors and shape.
class LumeXThumbnailRenderer final : public ThumbnailRenderer {
public:
    AssetType GetAssetType() const override { return AssetType::LumeX; }
    bool CanRender(const AssetId& assetId, const std::filesystem::path& nativePath) const override;
    bool RenderThumbnail(const AssetId& assetId, const std::filesystem::path& nativePath,
                         const std::filesystem::path& outputPath, u32 width, u32 height) override;
    std::string GetRendererName() const override { return "LumeXThumbnailRenderer"; }
};

}  // namespace Luma

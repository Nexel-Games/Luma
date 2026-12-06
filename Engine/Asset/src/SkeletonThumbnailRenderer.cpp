#include "Luma/Asset/SkeletonThumbnailRenderer.h"

#include <algorithm>
#include <cctype>

namespace Luma {

bool SkeletonThumbnailRenderer::CanRender(const AssetId&, const std::filesystem::path& path) const {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".lskeleton";
}

bool SkeletonThumbnailRenderer::RenderThumbnail(const AssetId& id,
                                                  const std::filesystem::path& path,
                                                  const std::filesystem::path& output,
                                                  u32 width, u32 height) {
    if (!CanRender(id, path) || width != height) return false;
    return ThumbnailManager::Get().RenderViaCallback(AssetType::Skeleton, path, output, width, height);
}

} // namespace Luma

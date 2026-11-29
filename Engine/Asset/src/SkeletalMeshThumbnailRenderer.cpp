#include "Luma/Asset/SkeletalMeshThumbnailRenderer.h"

#include <algorithm>
#include <cctype>

namespace Luma {

bool SkeletalMeshThumbnailRenderer::CanRender(const AssetId&, const std::filesystem::path& path) const {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".lskmesh";
}

bool SkeletalMeshThumbnailRenderer::RenderThumbnail(const AssetId& id,
                                                     const std::filesystem::path& path,
                                                     const std::filesystem::path& output,
                                                     u32 width, u32 height) {
    if (!CanRender(id, path) || width != height) return false;
    return ThumbnailManager::Get().RenderViaCallback(AssetType::SkeletalMesh, path, output, width, height);
}

} // namespace Luma

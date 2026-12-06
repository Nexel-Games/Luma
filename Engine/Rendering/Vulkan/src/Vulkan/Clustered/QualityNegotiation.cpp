#include "Vulkan/Clustered/QualityNegotiation.h"

#include <algorithm>

namespace Luma::Clustered {

Renderer2::RenderQuality NegotiateQuality(Renderer2::RenderQuality q,
                                          const DeviceLimits& limits,
                                          std::string* outNotice) {
    std::string notice;

    // 1. Light SSBO must fit maxStorageBufferRange.
    if (limits.maxStorageBufferRange > 0) {
        u64 lightBytes = static_cast<u64>(q.maxSceneLights) * kGpuLightSize;
        if (lightBytes > limits.maxStorageBufferRange) {
            u64 fit = limits.maxStorageBufferRange / kGpuLightSize;
            q.maxSceneLights = static_cast<u32>(std::max<u64>(fit, 1));
            notice += "reduced max scene lights; ";
        }
    }

    // 2. Compute grid must fit the per-workgroup invocation limit: shrink the Z
    // slices first (cheapest to lose), keeping the grid dispatchable.
    if (limits.maxComputeInvocations > 0) {
        u64 cells = static_cast<u64>(q.clusterX) * q.clusterY * q.clusterZ;
        if (cells > limits.maxComputeInvocations) {
            u64 xy = static_cast<u64>(q.clusterX) * q.clusterY;
            u64 maxZ = xy > 0 ? limits.maxComputeInvocations / xy : 1;
            q.clusterZ = static_cast<u32>(std::clamp<u64>(maxZ, 1, q.clusterZ));
            notice += "reduced froxel depth slices; ";
        }
    }

    // 3. Per-cluster light-index list must fit maxStorageBufferRange.
    if (limits.maxStorageBufferRange > 0) {
        u64 clusters = static_cast<u64>(q.clusterX) * q.clusterY * q.clusterZ;
        u64 indexBytes = clusters * q.maxLightsPerCluster * 4ull;
        if (indexBytes > limits.maxStorageBufferRange) {
            u64 fit = (clusters > 0) ? limits.maxStorageBufferRange / (clusters * 4ull) : 1;
            q.maxLightsPerCluster = static_cast<u32>(std::max<u64>(fit, 1));
            notice += "reduced lights-per-cluster; ";
        }
    }

    if (outNotice) *outNotice = notice;
    return q;
}

}  // namespace Luma::Clustered

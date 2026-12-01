#pragma once

#include <string>

#include "Luma/Core/Types.h"
#include "Luma/Renderer/RenderQuality.h"

namespace Luma::Clustered {

// Relevant device limits for sizing the clustered-lighting buffers. Probed from
// VkPhysicalDeviceLimits at device init and passed in (keeps this pure/testable).
struct DeviceLimits {
    u32 maxComputeInvocations = 0;     // maxComputeWorkGroupInvocations
    u64 maxStorageBufferRange = 0;     // maxStorageBufferRange (bytes)
};

// Bytes of one GpuLight in the light SSBO (6 * vec4).
inline constexpr u64 kGpuLightSize = 96;

// Clamp a desired RenderQuality's clustered-lighting parameters to what the GPU
// can actually back (light SSBO + per-cluster index list fit maxStorageBufferRange;
// grid fits the compute limits). When anything is reduced, `outNotice` is filled
// with a short user-visible reason; otherwise it is cleared.
Renderer2::RenderQuality NegotiateQuality(Renderer2::RenderQuality desired,
                                          const DeviceLimits& limits,
                                          std::string* outNotice);

}  // namespace Luma::Clustered

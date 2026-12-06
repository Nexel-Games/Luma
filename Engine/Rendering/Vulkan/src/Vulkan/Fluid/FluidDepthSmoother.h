#pragma once

#include <string>

#include "Vulkan/VulkanCommon.h"

namespace Luma::Rendering {

// Screen-space fluid surface smoothing: 2-D narrow-range filter
// (shaders/fluid/FluidDepthSmooth.comp) applied in place to the R32F
// particle-sphere depth target, ping-ponging through an owned temp image.
// Smoothing once per pixel here (instead of per composite fragment) lets the
// water composite rebuild normals from a continuous surface: no per-particle
// bumps ("bubbles") and no sampling noise.
class FluidDepthSmoother {
public:
    FluidDepthSmoother(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir);
    ~FluidDepthSmoother();
    FluidDepthSmoother(const FluidDepthSmoother&) = delete;
    FluidDepthSmoother& operator=(const FluidDepthSmoother&) = delete;

    bool IsValid() const { return m_pipeline != VK_NULL_HANDLE; }

    // Points the filter at the depth target (R32F, STORAGE usage) and sizes the
    // temp image. Caller guarantees no in-flight use (resize after idle).
    bool Resize(u32 width, u32 height, VkImageView depthView);
    void Release();

    // `depth` must be written (COLOR_ATTACHMENT_OPTIMAL, color-attachment
    // writes). radiusScale = filter radius in pixels at eye depth 1; range =
    // depth tolerance in metres. On return `depth` is SHADER_READ_ONLY_OPTIMAL
    // and visible to fragment shaders.
    void Record(VkCommandBuffer cmd, VkImage depth, f32 radiusScale, f32 range, u32 iterations);

private:
    void WriteSets(VkImageView depthView);

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    u32 m_width = 0;
    u32 m_height = 0;
    VkImage m_temp = VK_NULL_HANDLE;
    VkDeviceMemory m_tempMemory = VK_NULL_HANDLE;
    VkImageView m_tempView = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[2]{};  // [0] depth -> temp, [1] temp -> depth
    VkPipeline m_pipeline = VK_NULL_HANDLE;
};

}  // namespace Luma::Rendering

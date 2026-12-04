#pragma once

#include <string>

#include "Luma/RHI/Renderer.h"
#include "Vulkan/VulkanCommon.h"
#include "Vulkan/VulkanMemory.h"

namespace Luma {

class VulkanOverlaySurfacePass {
public:
    VulkanOverlaySurfacePass(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                             VkFormat colorFormat, VkFormat depthFormat);
    ~VulkanOverlaySurfacePass();
    VulkanOverlaySurfacePass(const VulkanOverlaySurfacePass&) = delete;
    VulkanOverlaySurfacePass& operator=(const VulkanOverlaySurfacePass&) = delete;
    bool Valid() const { return m_pipeline != VK_NULL_HANDLE; }
    void Record(VkCommandBuffer cmd, const OverlaySurfaceVertex* vertices, u32 vertexCount,
                const Math::Mat4& viewProjection, u32 width, u32 height, u32 slot);
private:
    struct Vertex { f32 position[3]; f32 color[4]; };
    static constexpr u32 kMaxVertices = 1u << 17;
    VkDevice m_device = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    GpuBuffer m_vertices;
};

}  // namespace Luma

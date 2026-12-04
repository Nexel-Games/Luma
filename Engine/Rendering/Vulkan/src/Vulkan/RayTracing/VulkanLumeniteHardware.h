#pragma once

#include <memory>
#include <array>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "Luma/RHI/Renderer.h"
#include "Vulkan/VulkanMemory.h"

namespace rtxgi::vulkan { class DDGIVolume; }

namespace Luma {
struct GpuMesh;
namespace Rendering {

class VulkanAccelerationStructures;

// Hardware Lumenite backend: scene BLAS/TLAS, probe ray pipeline/SBT, RTXGI
// DDGI volume update, and extraction into Luma's renderer-neutral probe buffer.
class VulkanLumeniteHardware {
public:
    using InstanceMaterials = std::array<Math::Vec3, kMaxSectionMaterials>;
    VulkanLumeniteHardware(VkPhysicalDevice physical, VkDevice device, VkQueue queue,
                           u32 queueFamily, std::string shaderDir);
    ~VulkanLumeniteHardware();

    VulkanLumeniteHardware(const VulkanLumeniteHardware&) = delete;
    VulkanLumeniteHardware& operator=(const VulkanLumeniteHardware&) = delete;

    std::array<VkDescriptorImageInfo, 3> ProbeTextures() const;
    VkPipeline reflectionPipeline = VK_NULL_HANDLE;
    VkPipelineLayout reflectionLayout = VK_NULL_HANDLE;
    VkDescriptorSet RaySet() const { return m_raySet; }
    VkDescriptorSetLayout RayLayout() const { return m_raySetLayout; }
    bool IsAvailable() const { return m_available; }
    bool IsActive() const { return m_active; }
    const std::string& Status() const { return m_status; }

    bool Prepare(const SceneView& scene,
                 const std::vector<std::pair<MeshHandle, const GpuMesh*>>& meshes,
                 const std::vector<Math::Mat4>& transforms,
                 const std::vector<InstanceMaterials>& materials);
    bool Record(VkCommandBuffer cmd, u32 frameSlot, GpuBuffer& probeOutput,
                const SceneView& scene);

private:
    bool LoadFunctions();
    bool CreateCommandPool();
    bool CreateDescriptorPool();
    bool CreateRayPipeline();
    bool CreateExtractPipeline();
    bool RecreateVolume(const LumeniteParams& settings);
    bool UpdateRayDescriptors();
    void DestroyVolume();
    void DestroyPipelines();

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    u32 m_queueFamily = 0;
    std::string m_shaderDir;
    bool m_available = false;
    bool m_active = false;
    std::string m_status = "Not initialized";

    PFN_vkCreateRayTracingPipelinesKHR m_createRayPipelines = nullptr;
    PFN_vkGetRayTracingShaderGroupHandlesKHR m_getGroupHandles = nullptr;
    PFN_vkCmdTraceRaysKHR m_traceRays = nullptr;

    VkCommandPool m_commandPool = VK_NULL_HANDLE;
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
    VkDescriptorPool m_volumeDescriptorPool = VK_NULL_HANDLE;
    std::unique_ptr<VulkanAccelerationStructures> m_acceleration;
    std::unique_ptr<rtxgi::vulkan::DDGIVolume> m_volume;

    GpuBuffer m_constantsDevice;
    GpuBuffer m_constantsUpload;
    GpuBuffer m_rayConstants;
    GpuBuffer m_rayGeometry;
    GpuBuffer m_sbt;
    VkDescriptorSetLayout m_raySetLayout = VK_NULL_HANDLE;
    VkDescriptorSet m_raySet = VK_NULL_HANDLE;
    VkPipelineLayout m_rayLayout = VK_NULL_HANDLE;
    VkPipeline m_rayPipeline = VK_NULL_HANDLE;
    VkStridedDeviceAddressRegionKHR m_raygenRegion{};
    VkStridedDeviceAddressRegionKHR m_missRegion{};
    VkStridedDeviceAddressRegionKHR m_hitRegion{};

    VkSampler m_probeSampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_extractSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet m_extractSet = VK_NULL_HANDLE;
    VkPipelineLayout m_extractLayout = VK_NULL_HANDLE;
    VkPipeline m_extractPipeline = VK_NULL_HANDLE;

    u32 m_dimX = 0, m_dimY = 0, m_dimZ = 0;
    f32 m_spacing = 0.0f;
    Math::Vec3 m_origin{};
    f32 m_maxDistance = 0.0f;
    static constexpr u32 kFramesInFlight = 2;
};

} // namespace Rendering
} // namespace Luma

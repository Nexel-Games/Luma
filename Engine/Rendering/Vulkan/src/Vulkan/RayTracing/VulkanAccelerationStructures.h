#pragma once

#include <unordered_map>
#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Vulkan/Meshes/VulkanMeshCache.h"

namespace Luma::Rendering {

// Owns the Vulkan acceleration structures used by Lumenite's hardware path.
// BLAS objects are cached per resident mesh; the TLAS is rebuilt from the
// current scene instances because transforms may change every frame.
class VulkanAccelerationStructures {
public:
    VulkanAccelerationStructures(VkPhysicalDevice physical, VkDevice device, VkQueue queue,
                                 u32 queueFamily);
    ~VulkanAccelerationStructures();

    VulkanAccelerationStructures(const VulkanAccelerationStructures&) = delete;
    VulkanAccelerationStructures& operator=(const VulkanAccelerationStructures&) = delete;

    bool IsValid() const { return m_valid; }
    void Update(const std::vector<std::pair<MeshHandle, const GpuMesh*>>& meshes,
                const std::vector<Math::Mat4>& transforms);
    VkAccelerationStructureKHR TopLevel() const { return m_tlas.handle; }

private:
    struct Structure {
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        GpuBuffer storage;
        u64 address = 0;
        VkBuffer vertices = VK_NULL_HANDLE;
        VkBuffer indices = VK_NULL_HANDLE;
        bool referenced = false;
    };

    bool BuildBottomLevel(MeshHandle key, const GpuMesh& mesh);
    void BuildTopLevel(const std::vector<Structure*>& blas, const std::vector<Math::Mat4>& transforms,
                       const std::vector<u32>& sceneIndices);
    void Destroy(Structure& structure);

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    VkQueue m_queue = VK_NULL_HANDLE;
    VkCommandPool m_pool = VK_NULL_HANDLE;
    PFN_vkCreateAccelerationStructureKHR m_create = nullptr;
    PFN_vkDestroyAccelerationStructureKHR m_destroy = nullptr;
    PFN_vkCmdBuildAccelerationStructuresKHR m_build = nullptr;
    PFN_vkGetAccelerationStructureDeviceAddressKHR m_address = nullptr;
    PFN_vkGetAccelerationStructureBuildSizesKHR m_sizes = nullptr;
    bool m_valid = false;
    std::unordered_map<MeshHandle, Structure> m_blas;
    Structure m_tlas;
    usize m_instanceCount = 0;
    bool m_geometryChanged = false;
    GpuBuffer m_instanceBuffer;
};

} // namespace Luma::Rendering

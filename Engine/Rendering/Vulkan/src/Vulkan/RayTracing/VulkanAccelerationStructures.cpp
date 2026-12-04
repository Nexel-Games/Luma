#include "Vulkan/RayTracing/VulkanAccelerationStructures.h"

#include <cstring>

namespace Luma::Rendering {
namespace {
VkDeviceAddress Address(VkDevice device, VkBuffer buffer) {
    VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    info.buffer = buffer;
    return vkGetBufferDeviceAddress(device, &info);
}

VkTransformMatrixKHR ToVkTransform(const Math::Mat4& m) {
    VkTransformMatrixKHR out{};
    for (u32 row = 0; row < 3; ++row)
        for (u32 col = 0; col < 4; ++col)
            out.matrix[row][col] = m.m[col * 4 + row];
    return out;
}
} // namespace

VulkanAccelerationStructures::VulkanAccelerationStructures(VkPhysicalDevice physical, VkDevice device,
                                                             VkQueue queue, u32 queueFamily)
    : m_physical(physical), m_device(device), m_queue(queue) {
    m_create = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(vkGetDeviceProcAddr(device, "vkCreateAccelerationStructureKHR"));
    m_destroy = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(vkGetDeviceProcAddr(device, "vkDestroyAccelerationStructureKHR"));
    m_build = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(vkGetDeviceProcAddr(device, "vkCmdBuildAccelerationStructuresKHR"));
    m_address = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(vkGetDeviceProcAddr(device, "vkGetAccelerationStructureDeviceAddressKHR"));
    m_sizes = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(vkGetDeviceProcAddr(device, "vkGetAccelerationStructureBuildSizesKHR"));
    if (!m_create || !m_destroy || !m_build || !m_address || !m_sizes) return;
    VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    info.queueFamilyIndex = queueFamily;
    m_valid = vkCreateCommandPool(device, &info, nullptr, &m_pool) == VK_SUCCESS;
}

VulkanAccelerationStructures::~VulkanAccelerationStructures() {
    if (!m_device) return;
    if (m_queue) vkQueueWaitIdle(m_queue);
    for (auto& [_, structure] : m_blas) Destroy(structure);
    Destroy(m_tlas);
    DestroyBuffer(m_device, m_instanceBuffer);
    if (m_pool) vkDestroyCommandPool(m_device, m_pool, nullptr);
}

void VulkanAccelerationStructures::Destroy(Structure& structure) {
    if (structure.handle && m_destroy) m_destroy(m_device, structure.handle, nullptr);
    DestroyBuffer(m_device, structure.storage);
    structure = {};
}

bool VulkanAccelerationStructures::BuildBottomLevel(MeshHandle key, const GpuMesh& mesh) {
    if (!mesh.vertices.buffer || !mesh.indices.buffer || mesh.indexCount < 3 || !mesh.vertexCount) return false;
    if (auto it = m_blas.find(key); it != m_blas.end()) {
        if (it->second.vertices == mesh.vertices.buffer && it->second.indices == mesh.indices.buffer) return true;
        Destroy(it->second);
        m_blas.erase(it);
    }
    m_geometryChanged = true;
    VkAccelerationStructureGeometryTrianglesDataKHR triangles{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR};
    triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    triangles.vertexData.deviceAddress = Address(m_device, mesh.vertices.buffer);
    triangles.vertexStride = sizeof(MeshVertex);
    triangles.maxVertex = mesh.vertexCount - 1;
    triangles.indexType = VK_INDEX_TYPE_UINT32;
    triangles.indexData.deviceAddress = Address(m_device, mesh.indices.buffer);
    VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geometry.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    geometry.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    geometry.geometry.triangles = triangles;
    VkAccelerationStructureBuildGeometryInfoKHR build{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    build.geometryCount = 1; build.pGeometries = &geometry;
    const u32 primitiveCount = mesh.indexCount / 3;
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    m_sizes(m_device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                             &build, &primitiveCount, &sizes);
    Structure structure;
    structure.storage = CreateBuffer(m_physical, m_device, sizes.accelerationStructureSize,
                                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                                         VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    if (!structure.storage.buffer) return false;
    VkAccelerationStructureCreateInfoKHR create{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    create.buffer = structure.storage.buffer; create.size = sizes.accelerationStructureSize;
    create.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    if (m_create(m_device, &create, nullptr, &structure.handle) != VK_SUCCESS) {
        Destroy(structure); return false;
    }
    GpuBuffer scratch = CreateBuffer(m_physical, m_device, sizes.buildScratchSize,
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    if (!scratch.buffer) { Destroy(structure); return false; }
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.dstAccelerationStructure = structure.handle;
    build.scratchData.deviceAddress = Address(m_device, scratch.buffer);
    VkAccelerationStructureBuildRangeInfoKHR range{}; range.primitiveCount = primitiveCount;
    const VkAccelerationStructureBuildRangeInfoKHR* ranges[] = {&range};
    VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_pool);
    m_build(cmd, 1, &build, ranges);
    EndOneTimeCommands(m_device, m_pool, m_queue, cmd);
    DestroyBuffer(m_device, scratch);
    VkAccelerationStructureDeviceAddressInfoKHR address{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    address.accelerationStructure = structure.handle;
    structure.address = m_address(m_device, &address);
    if (!structure.address) { Destroy(structure); return false; }
    structure.vertices = mesh.vertices.buffer;
    structure.indices = mesh.indices.buffer;
    m_blas.emplace(key, std::move(structure));
    return true;
}

void VulkanAccelerationStructures::Update(const std::vector<std::pair<MeshHandle, const GpuMesh*>>& meshes,
                                          const std::vector<Math::Mat4>& transforms) {
    if (!m_valid || meshes.size() != transforms.size()) return;
    m_geometryChanged = false;
    for (auto& entry : m_blas) entry.second.referenced = false;
    std::vector<Structure*> blas;
    std::vector<Math::Mat4> usedTransforms;
    std::vector<u32> sceneIndices;
    for (usize i = 0; i < meshes.size(); ++i) {
        if (!meshes[i].second || !BuildBottomLevel(meshes[i].first, *meshes[i].second)) continue;
        blas.push_back(&m_blas.at(meshes[i].first));
        blas.back()->referenced = true;
        usedTransforms.push_back(transforms[i]);
        sceneIndices.push_back(static_cast<u32>(i));
    }
    BuildTopLevel(blas, usedTransforms, sceneIndices);
    for (auto it = m_blas.begin(); it != m_blas.end();) {
        if (it->second.referenced) { ++it; continue; }
        Destroy(it->second);
        it = m_blas.erase(it);
    }
}

void VulkanAccelerationStructures::BuildTopLevel(const std::vector<Structure*>& blas,
                                                  const std::vector<Math::Mat4>& transforms,
                                                  const std::vector<u32>& sceneIndices) {
    if (blas.empty()) { Destroy(m_tlas); return; }
    const VkDeviceSize bytes = sizeof(VkAccelerationStructureInstanceKHR) * blas.size();
    if (!m_instanceBuffer.buffer || m_instanceBuffer.size < bytes) {
        DestroyBuffer(m_device, m_instanceBuffer);
        m_instanceBuffer = CreateBuffer(m_physical, m_device, bytes,
            VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    }
    if (!m_instanceBuffer.mapped) { Destroy(m_tlas); return; }
    bool changed = m_geometryChanged || !m_tlas.handle || m_instanceCount != blas.size();
    auto* instances = static_cast<VkAccelerationStructureInstanceKHR*>(m_instanceBuffer.mapped);
    for (usize i = 0; i < blas.size(); ++i) {
        VkAccelerationStructureInstanceKHR next{};
        next.transform = ToVkTransform(transforms[i]);
        next.instanceCustomIndex = sceneIndices[i];
        next.mask = 0xff;
        next.instanceShaderBindingTableRecordOffset = 0;
        next.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
        next.accelerationStructureReference = blas[i]->address;
        changed = changed || std::memcmp(&next, &instances[i], sizeof(next)) != 0;
        instances[i] = next;
    }
    if (!changed) return;
    m_instanceCount = blas.size();
    Destroy(m_tlas);
    VkAccelerationStructureGeometryInstancesDataKHR instanceData{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
    instanceData.arrayOfPointers = VK_FALSE;
    instanceData.data.deviceAddress = Address(m_device, m_instanceBuffer.buffer);
    VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
    geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR; geometry.geometry.instances = instanceData;
    VkAccelerationStructureBuildGeometryInfoKHR build{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR};
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    build.geometryCount = 1; build.pGeometries = &geometry;
    const u32 count = static_cast<u32>(blas.size());
    VkAccelerationStructureBuildSizesInfoKHR sizes{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    m_sizes(m_device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &count, &sizes);
    m_tlas.storage = CreateBuffer(m_physical, m_device, sizes.accelerationStructureSize,
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    if (!m_tlas.storage.buffer) return;
    VkAccelerationStructureCreateInfoKHR create{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR};
    create.buffer = m_tlas.storage.buffer; create.size = sizes.accelerationStructureSize;
    create.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    if (m_create(m_device, &create, nullptr, &m_tlas.handle) != VK_SUCCESS) { Destroy(m_tlas); return; }
    GpuBuffer scratch = CreateBuffer(m_physical, m_device, sizes.buildScratchSize,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    if (!scratch.buffer) { Destroy(m_tlas); return; }
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.dstAccelerationStructure = m_tlas.handle;
    build.scratchData.deviceAddress = Address(m_device, scratch.buffer);
    VkAccelerationStructureBuildRangeInfoKHR range{}; range.primitiveCount = count;
    const VkAccelerationStructureBuildRangeInfoKHR* ranges[] = {&range};
    VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_pool);
    m_build(cmd, 1, &build, ranges);
    EndOneTimeCommands(m_device, m_pool, m_queue, cmd);
    DestroyBuffer(m_device, scratch);
    VkAccelerationStructureDeviceAddressInfoKHR address{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR};
    address.accelerationStructure = m_tlas.handle;
    m_tlas.address = m_address(m_device, &address);
}

} // namespace Luma::Rendering

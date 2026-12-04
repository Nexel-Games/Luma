#include "Vulkan/RayTracing/VulkanLumeniteHardware.h"

#include <algorithm>
#include <cstring>
#include <fstream>

#include "Luma/Core/Log.h"
#include "Vulkan/Meshes/VulkanMeshCache.h"
#include "Vulkan/RayTracing/VulkanAccelerationStructures.h"
#include "Vulkan/VulkanCommon.h"
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4515)
#endif
#include <rtxgi/ddgi/gfx/DDGIVolume_VK.h>
#include <rtxgi/VulkanExtensions.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Luma::Rendering {
namespace {
constexpr u32 kHardwareBackendBit = 0x40000000u;

int RaysPerProbe(const LumeniteParams& settings) {
    constexpr int qualityRays[] = {64, 96, 128, 192, 256};
    const float scale = std::clamp(settings.resolutionScale, 0.25f, 1.f);
    const int rays = static_cast<int>(qualityRays[std::min(settings.quality, 4u)] * (2.f * scale));
    return std::clamp((rays + 15) / 32 * 32, 64, 256);
}

u32 AlignUp(u32 value, u32 alignment) {
    return (value + alignment - 1u) & ~(alignment - 1u);
}

VkDeviceAddress BufferAddress(VkDevice device, VkBuffer buffer) {
    VkBufferDeviceAddressInfo info{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    info.buffer = buffer;
    return vkGetBufferDeviceAddress(device, &info);
}

std::vector<u8> ReadBytes(const std::string& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) return {};
    const auto size = stream.tellg();
    if (size <= 0) return {};
    std::vector<u8> bytes(static_cast<usize>(size));
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(bytes.data()), size);
    return stream ? bytes : std::vector<u8>{};
}

VkShaderModule Module(VkDevice device, const std::vector<u8>& code) {
    if (code.empty() || (code.size() & 3u)) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size();
    info.pCode = reinterpret_cast<const u32*>(code.data());
    VkShaderModule module = VK_NULL_HANDLE;
    return vkCreateShaderModule(device, &info, nullptr, &module) == VK_SUCCESS ? module : VK_NULL_HANDLE;
}
} // namespace

VulkanLumeniteHardware::VulkanLumeniteHardware(VkPhysicalDevice physical, VkDevice device,
                                               VkQueue queue, u32 queueFamily,
                                               std::string shaderDir)
    : m_physical(physical), m_device(device), m_queue(queue), m_queueFamily(queueFamily),
      m_shaderDir(std::move(shaderDir)) {
    rtxgi::vulkan::LoadExtensions(device);
    rtxgi::SetInsertPerfMarkers(
        vkGetDeviceProcAddr(device, "vkCmdBeginDebugUtilsLabelEXT") != nullptr &&
        vkGetDeviceProcAddr(device, "vkCmdEndDebugUtilsLabelEXT") != nullptr);
    LUMA_LOG_INFO("Lumenite", "Initializing Vulkan hardware GI backend");
    if (!LoadFunctions() || !CreateCommandPool() || !CreateDescriptorPool()) {
        m_status = "Required Vulkan ray tracing entry points or resources are unavailable";
        return;
    }
    LUMA_LOG_INFO("Lumenite", "Ray tracing entry points and descriptor resources ready");
    m_acceleration = std::make_unique<VulkanAccelerationStructures>(physical, device, queue, queueFamily);
    LUMA_LOG_INFO("Lumenite", "Acceleration-structure backend ready");
    if (!m_acceleration->IsValid() || !CreateRayPipeline() || !CreateExtractPipeline()) {
        m_status = "Hardware GI pipeline creation failed";
        return;
    }
    LUMA_LOG_INFO("Lumenite", "Ray pipeline, shader binding table, and DDGI extraction pipeline ready");
    m_available = true;
    m_status = "Hardware ray tracing ready; waiting for a probe volume";
}

VulkanLumeniteHardware::~VulkanLumeniteHardware() {
    if (!m_device) return;
    vkDeviceWaitIdle(m_device);
    if (reflectionPipeline) vkDestroyPipeline(m_device, reflectionPipeline, nullptr);
    if (reflectionLayout) vkDestroyPipelineLayout(m_device, reflectionLayout, nullptr);
    DestroyVolume();
    DestroyPipelines();
    m_acceleration.reset();
    DestroyBuffer(m_device, m_constantsDevice);
    DestroyBuffer(m_device, m_constantsUpload);
    DestroyBuffer(m_device, m_rayConstants);
    DestroyBuffer(m_device, m_rayGeometry);
    if (m_descriptorPool) vkDestroyDescriptorPool(m_device, m_descriptorPool, nullptr);
    if (m_commandPool) vkDestroyCommandPool(m_device, m_commandPool, nullptr);
}

bool VulkanLumeniteHardware::LoadFunctions() {
    m_createRayPipelines = reinterpret_cast<PFN_vkCreateRayTracingPipelinesKHR>(
        vkGetDeviceProcAddr(m_device, "vkCreateRayTracingPipelinesKHR"));
    m_getGroupHandles = reinterpret_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(
        vkGetDeviceProcAddr(m_device, "vkGetRayTracingShaderGroupHandlesKHR"));
    m_traceRays = reinterpret_cast<PFN_vkCmdTraceRaysKHR>(
        vkGetDeviceProcAddr(m_device, "vkCmdTraceRaysKHR"));
    return m_createRayPipelines && m_getGroupHandles && m_traceRays;
}

bool VulkanLumeniteHardware::CreateCommandPool() {
    VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    info.queueFamilyIndex = m_queueFamily;
    return vkCreateCommandPool(m_device, &info, nullptr, &m_commandPool) == VK_SUCCESS;
}

bool VulkanLumeniteHardware::CreateDescriptorPool() {
    const VkDescriptorPoolSize sizes[] = {
        {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 24},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 17},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4},
    };
    VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    info.maxSets = 16;
    info.poolSizeCount = static_cast<u32>(std::size(sizes));
    info.pPoolSizes = sizes;
    return vkCreateDescriptorPool(m_device, &info, nullptr, &m_descriptorPool) == VK_SUCCESS;
}

bool VulkanLumeniteHardware::CreateRayPipeline() {
    const std::vector<u8> rgen = ReadBytes(m_shaderDir + "/lumenite_gi.rgen.spv");
    const std::vector<u8> miss = ReadBytes(m_shaderDir + "/lumenite_gi.rmiss.spv");
    const std::vector<u8> hit = ReadBytes(m_shaderDir + "/lumenite_gi.rchit.spv");
    VkShaderModule modules[] = {Module(m_device, rgen), Module(m_device, miss), Module(m_device, hit)};
    if (!modules[0] || !modules[1] || !modules[2]) {
        for (VkShaderModule module : modules) if (module) vkDestroyShaderModule(m_device, module, nullptr);
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[7]{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1,
                   VK_SHADER_STAGE_RAYGEN_BIT_KHR | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
                   VK_SHADER_STAGE_RAYGEN_BIT_KHR, nullptr};
    bindings[2] = {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                   VK_SHADER_STAGE_RAYGEN_BIT_KHR | VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR, nullptr};
    bindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                   VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    for (u32 i = 4; i < 7; ++i)
        bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_RAYGEN_BIT_KHR, nullptr};
    setInfo.bindingCount = 7;
    setInfo.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(m_device, &setInfo, nullptr, &m_raySetLayout) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = m_descriptorPool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &m_raySetLayout;
    if (vkAllocateDescriptorSets(m_device, &alloc, &m_raySet) != VK_SUCCESS) return false;
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &m_raySetLayout;
    if (vkCreatePipelineLayout(m_device, &layout, nullptr, &m_rayLayout) != VK_SUCCESS) return false;

    VkPipelineShaderStageCreateInfo stages[3]{};
    const VkShaderStageFlagBits stageBits[] = {VK_SHADER_STAGE_RAYGEN_BIT_KHR,
                                               VK_SHADER_STAGE_MISS_BIT_KHR,
                                               VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR};
    for (u32 i = 0; i < 3; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = stageBits[i];
        stages[i].module = modules[i];
        stages[i].pName = "main";
    }
    VkRayTracingShaderGroupCreateInfoKHR groups[3]{};
    for (auto& group : groups) {
        group.sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        group.generalShader = VK_SHADER_UNUSED_KHR;
        group.closestHitShader = VK_SHADER_UNUSED_KHR;
        group.anyHitShader = VK_SHADER_UNUSED_KHR;
        group.intersectionShader = VK_SHADER_UNUSED_KHR;
    }
    groups[0].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
    groups[0].generalShader = 0;
    groups[1].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
    groups[1].generalShader = 1;
    groups[2].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR;
    groups[2].closestHitShader = 2;
    VkRayTracingPipelineCreateInfoKHR pipeline{VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR};
    pipeline.stageCount = 3;
    pipeline.pStages = stages;
    pipeline.groupCount = 3;
    pipeline.pGroups = groups;
    pipeline.maxPipelineRayRecursionDepth = 1;
    pipeline.layout = m_rayLayout;
    const VkResult result = m_createRayPipelines(m_device, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                                 1, &pipeline, nullptr, &m_rayPipeline);
    for (VkShaderModule module : modules) vkDestroyShaderModule(m_device, module, nullptr);
    if (result != VK_SUCCESS) return false;

    VkPhysicalDeviceRayTracingPipelinePropertiesKHR rt{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    properties.pNext = &rt;
    vkGetPhysicalDeviceProperties2(m_physical, &properties);
    const u32 record = AlignUp(rt.shaderGroupHandleSize, rt.shaderGroupBaseAlignment);
    std::vector<u8> handles(rt.shaderGroupHandleSize * 3u);
    if (m_getGroupHandles(m_device, m_rayPipeline, 0, 3, handles.size(), handles.data()) != VK_SUCCESS) return false;
    m_sbt = CreateBuffer(m_physical, m_device, static_cast<VkDeviceSize>(record) * 3u,
                         VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (!m_sbt.mapped) return false;
    auto* dst = static_cast<u8*>(m_sbt.mapped);
    for (u32 i = 0; i < 3; ++i)
        std::memcpy(dst + record * i, handles.data() + rt.shaderGroupHandleSize * i, rt.shaderGroupHandleSize);
    const VkDeviceAddress base = BufferAddress(m_device, m_sbt.buffer);
    m_raygenRegion = {base, record, record};
    m_missRegion = {base + record, record, record};
    m_hitRegion = {base + record * 2u, record, record};

    m_rayConstants = CreateBuffer(m_physical, m_device, 96, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    return m_rayConstants.mapped != nullptr;
}

bool VulkanLumeniteHardware::CreateExtractPipeline() {
    const std::vector<u8> code = ReadBytes(m_shaderDir + "/lumenite_ddgi_extract.comp.spv");
    VkShaderModule module = Module(m_device, code);
    if (!module) return false;
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount = 2; setInfo.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(m_device, &setInfo, nullptr, &m_extractSetLayout) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = m_descriptorPool; alloc.descriptorSetCount = 1; alloc.pSetLayouts = &m_extractSetLayout;
    if (vkAllocateDescriptorSets(m_device, &alloc, &m_extractSet) != VK_SUCCESS) return false;
    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(u32) * 4};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1; layout.pSetLayouts = &m_extractSetLayout;
    layout.pushConstantRangeCount = 1; layout.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_device, &layout, nullptr, &m_extractLayout) != VK_SUCCESS) return false;
    VkComputePipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipeline.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipeline.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; pipeline.stage.module = module; pipeline.stage.pName = "main";
    pipeline.layout = m_extractLayout;
    const bool ok = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &pipeline, nullptr,
                                             &m_extractPipeline) == VK_SUCCESS;
    vkDestroyShaderModule(m_device, module, nullptr);
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    return ok && vkCreateSampler(m_device, &sampler, nullptr, &m_probeSampler) == VK_SUCCESS;
}

void VulkanLumeniteHardware::DestroyVolume() {
    if (m_volume) { m_volume->Destroy(); m_volume.reset(); }
    // RTXGI does not free its managed descriptor set in Destroy(). Keep its
    // pool separate from the persistent ray/extraction sets and release it
    // whenever the volume is rebuilt.
    if (m_volumeDescriptorPool) {
        vkDestroyDescriptorPool(m_device, m_volumeDescriptorPool, nullptr);
        m_volumeDescriptorPool = VK_NULL_HANDLE;
    }
    DestroyBuffer(m_device, m_constantsDevice);
    DestroyBuffer(m_device, m_constantsUpload);
    m_dimX = m_dimY = m_dimZ = 0;
    m_active = false;
}

void VulkanLumeniteHardware::DestroyPipelines() {
    if (m_probeSampler) vkDestroySampler(m_device, m_probeSampler, nullptr);
    if (m_extractPipeline) vkDestroyPipeline(m_device, m_extractPipeline, nullptr);
    if (m_extractLayout) vkDestroyPipelineLayout(m_device, m_extractLayout, nullptr);
    if (m_extractSetLayout) vkDestroyDescriptorSetLayout(m_device, m_extractSetLayout, nullptr);
    if (m_rayPipeline) vkDestroyPipeline(m_device, m_rayPipeline, nullptr);
    if (m_rayLayout) vkDestroyPipelineLayout(m_device, m_rayLayout, nullptr);
    if (m_raySetLayout) vkDestroyDescriptorSetLayout(m_device, m_raySetLayout, nullptr);
    DestroyBuffer(m_device, m_sbt);
}

bool VulkanLumeniteHardware::RecreateVolume(const LumeniteParams& settings) {
    vkDeviceWaitIdle(m_device);
    DestroyVolume();
    if (!settings.probeDimX || !settings.probeDimY || !settings.probeDimZ) {
        m_status = "Hardware RT selected, but no valid Lumenite probe volume exists";
        return false;
    }

    rtxgi::DDGIVolumeDesc desc{};
    char name[] = "Luma Hardware DDGI";
    desc.name = name;
    desc.index = 0;
    desc.origin = {settings.probeOrigin.x + 0.5f * (settings.probeDimX-1) * settings.probeSpacing,
                   settings.probeOrigin.y + 0.5f * (settings.probeDimY-1) * settings.probeSpacing,
                   settings.probeOrigin.z + 0.5f * (settings.probeDimZ-1) * settings.probeSpacing};
    desc.probeSpacing = {settings.probeSpacing, settings.probeSpacing, settings.probeSpacing};
    desc.probeCounts = {static_cast<int>(settings.probeDimX), static_cast<int>(settings.probeDimY),
                        static_cast<int>(settings.probeDimZ)};
    desc.probeNumRays = RaysPerProbe(settings);
    desc.probeNumIrradianceTexels = 8;
    desc.probeNumIrradianceInteriorTexels = 6;
    desc.probeNumDistanceTexels = 16;
    desc.probeNumDistanceInteriorTexels = 14;
    desc.probeMaxRayDistance = settings.maxTraceDistance;
    desc.probeRayDataFormat = rtxgi::EDDGIVolumeTextureFormat::F32x4;
    desc.probeIrradianceFormat = rtxgi::EDDGIVolumeTextureFormat::F16x4;
    desc.probeDistanceFormat = rtxgi::EDDGIVolumeTextureFormat::F32x2;
    desc.probeDataFormat = rtxgi::EDDGIVolumeTextureFormat::F16x4;
    desc.probeVariabilityFormat = rtxgi::EDDGIVolumeTextureFormat::F16;
    desc.probeRelocationEnabled = true;
    desc.probeClassificationEnabled = true;
    desc.probeVariabilityEnabled = true;

    const VkDeviceSize stride = sizeof(rtxgi::DDGIVolumeDescGPUPacked);
    m_constantsDevice = CreateBuffer(m_physical, m_device, stride,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    m_constantsUpload = CreateBuffer(m_physical, m_device, stride * kFramesInFlight,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, false);
    if (!m_constantsDevice.buffer || !m_constantsUpload.buffer) return false;

    const VkDescriptorPoolSize volumeSizes[] = {
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8},
    };
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = 2;
    poolInfo.poolSizeCount = static_cast<u32>(std::size(volumeSizes));
    poolInfo.pPoolSizes = volumeSizes;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_volumeDescriptorPool) != VK_SUCCESS) {
        m_status = "Could not allocate RTXGI volume descriptors";
        return false;
    }

    const auto blendI = ReadBytes(m_shaderDir + "/rtxgi/ProbeBlendingIrradiance.comp.spv");
    const auto blendD = ReadBytes(m_shaderDir + "/rtxgi/ProbeBlendingDistance.comp.spv");
    const auto reloc = ReadBytes(m_shaderDir + "/rtxgi/ProbeRelocationUpdate.comp.spv");
    const auto relocReset = ReadBytes(m_shaderDir + "/rtxgi/ProbeRelocationReset.comp.spv");
    const auto classify = ReadBytes(m_shaderDir + "/rtxgi/ProbeClassificationUpdate.comp.spv");
    const auto classifyReset = ReadBytes(m_shaderDir + "/rtxgi/ProbeClassificationReset.comp.spv");
    const auto reduce = ReadBytes(m_shaderDir + "/rtxgi/Reduction.comp.spv");
    const auto reduceExtra = ReadBytes(m_shaderDir + "/rtxgi/ExtraReduction.comp.spv");
    const auto bytecode = [](const std::vector<u8>& data) { return rtxgi::ShaderBytecode{data.data(), data.size()}; };
    rtxgi::vulkan::DDGIVolumeResources resources{};
    resources.constantsBuffer = m_constantsDevice.buffer;
    resources.constantsBufferUpload = m_constantsUpload.buffer;
    resources.constantsBufferUploadMemory = m_constantsUpload.memory;
    resources.constantsBufferSizeInBytes = stride;
    resources.managed.enabled = true;
    resources.managed.device = m_device;
    resources.managed.physicalDevice = m_physical;
    resources.managed.descriptorPool = m_volumeDescriptorPool;
    resources.managed.probeBlendingIrradianceCS = bytecode(blendI);
    resources.managed.probeBlendingDistanceCS = bytecode(blendD);
    resources.managed.probeRelocation.updateCS = bytecode(reloc);
    resources.managed.probeRelocation.resetCS = bytecode(relocReset);
    resources.managed.probeClassification.updateCS = bytecode(classify);
    resources.managed.probeClassification.resetCS = bytecode(classifyReset);
    resources.managed.probeVariability.reductionCS = bytecode(reduce);
    resources.managed.probeVariability.extraReductionCS = bytecode(reduceExtra);

    VkCommandBuffer command = BeginOneTimeCommands(m_device, m_commandPool);
    m_volume = std::make_unique<rtxgi::vulkan::DDGIVolume>();
    const auto create = m_volume->Create(command, desc, resources);
    if (create == rtxgi::ERTXGIStatus::OK) {
        m_volume->ClearProbes(command);
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        const VkClearColorValue zero{};
        vkCmdClearColorImage(command, m_volume->GetProbeData(), VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
    }
    EndOneTimeCommands(m_device, m_commandPool, m_queue, command);
    if (create != rtxgi::ERTXGIStatus::OK) {
        m_status = "RTXGI DDGI volume creation failed (status " + std::to_string(static_cast<int>(create)) + ")";
        DestroyVolume();
        return false;
    }
    m_dimX = settings.probeDimX; m_dimY = settings.probeDimY; m_dimZ = settings.probeDimZ;
    m_spacing = settings.probeSpacing; m_origin = settings.probeOrigin; m_maxDistance = settings.maxTraceDistance;
    // Prepare builds the scene TLAS after volume creation and then writes the
    // ray descriptors. Requiring a TLAS here prevents the first build and
    // repeatedly allocates SDK descriptor sets until the pool is exhausted.
    m_status = "Hardware RTXGI DDGI active";
    return true;
}

std::array<VkDescriptorImageInfo, 3> VulkanLumeniteHardware::ProbeTextures() const {
    return {{{m_probeSampler, m_volume->GetProbeIrradianceView(), VK_IMAGE_LAYOUT_GENERAL},
             {m_probeSampler, m_volume->GetProbeDistanceView(), VK_IMAGE_LAYOUT_GENERAL},
             {m_probeSampler, m_volume->GetProbeDataView(), VK_IMAGE_LAYOUT_GENERAL}}};
}

bool VulkanLumeniteHardware::UpdateRayDescriptors() {
    if (!m_volume || !m_acceleration || !m_acceleration->TopLevel()) return false;
    VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
    const VkAccelerationStructureKHR tlas = m_acceleration->TopLevel();
    as.accelerationStructureCount = 1; as.pAccelerationStructures = &tlas;
    VkDescriptorImageInfo rayImage{VK_NULL_HANDLE, m_volume->GetProbeRayDataView(), VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorBufferInfo constants{m_rayConstants.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo geometry{m_rayGeometry.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet writes[7]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[0].pNext = &as;
    writes[0].dstSet = m_raySet; writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR; writes[0].descriptorCount = 1;
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[1].dstSet = m_raySet; writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; writes[1].descriptorCount = 1; writes[1].pImageInfo = &rayImage;
    writes[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[2].dstSet = m_raySet; writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; writes[2].descriptorCount = 1; writes[2].pBufferInfo = &constants;
    writes[3] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[3].dstSet = m_raySet; writes[3].dstBinding = 3;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[3].descriptorCount = 1; writes[3].pBufferInfo = &geometry;
    const auto textures = ProbeTextures();
    for (u32 i = 0; i < textures.size(); ++i) {
        writes[4+i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[4+i].dstSet = m_raySet;
        writes[4+i].dstBinding = 4+i;
        writes[4+i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[4+i].descriptorCount = 1;
        writes[4+i].pImageInfo = &textures[i];
    }
    vkUpdateDescriptorSets(m_device, 7, writes, 0, nullptr);
    return true;
}

bool VulkanLumeniteHardware::Prepare(const SceneView& scene,
    const std::vector<std::pair<MeshHandle, const GpuMesh*>>& meshes,
    const std::vector<Math::Mat4>& transforms,
    const std::vector<InstanceMaterials>& materials) {
    m_active = false;
    if (!m_available || !scene.lumenite.enabled || !(scene.lumenite.debugMode & kHardwareBackendBit)) return true;
    const bool changed = !m_volume || m_dimX != scene.lumenite.probeDimX || m_dimY != scene.lumenite.probeDimY ||
        m_dimZ != scene.lumenite.probeDimZ || m_spacing != scene.lumenite.probeSpacing ||
        m_origin.x != scene.lumenite.probeOrigin.x || m_origin.y != scene.lumenite.probeOrigin.y ||
        m_origin.z != scene.lumenite.probeOrigin.z || m_volume->GetNumRaysPerProbe() != RaysPerProbe(scene.lumenite);
    if (changed && !RecreateVolume(scene.lumenite)) return false;
    if (meshes.size() != materials.size()) return false;
    struct RayGeometry {
        u64 vertices;
        u64 indices;
        u32 sectionEnds[kMaxSectionMaterials];
        f32 colors[kMaxSectionMaterials][4];
    };
    static_assert(sizeof(RayGeometry) == 336);
    const VkDeviceSize geometryBytes = sizeof(RayGeometry) * std::max<usize>(1, meshes.size());
    if (!m_rayGeometry.buffer || m_rayGeometry.size < geometryBytes) {
        DestroyBuffer(m_device, m_rayGeometry);
        m_rayGeometry = CreateBuffer(m_physical, m_device, geometryBytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    }
    if (!m_rayGeometry.mapped) {
        m_status = "Could not allocate ray hit geometry metadata";
        return false;
    }
    auto* geometry = static_cast<RayGeometry*>(m_rayGeometry.mapped);
    for (usize i = 0; i < meshes.size(); ++i) {
        RayGeometry& entry = geometry[i];
        entry = {};
        const GpuMesh* mesh = meshes[i].second;
        if (!mesh || !mesh->vertices.buffer || !mesh->indices.buffer) continue;
        entry.vertices = BufferAddress(m_device, mesh->vertices.buffer);
        entry.indices = BufferAddress(m_device, mesh->indices.buffer);
        for (u32 section = 0; section < kMaxSectionMaterials; ++section) {
            entry.sectionEnds[section] = section < mesh->sections.size()
                ? mesh->sections[section].indexOffset + mesh->sections[section].indexCount
                : mesh->indexCount;
            const Math::Vec3 color = materials[i][section];
            entry.colors[section][0] = color.x;
            entry.colors[section][1] = color.y;
            entry.colors[section][2] = color.z;
            entry.colors[section][3] = 1.0f;
        }
    }
    m_acceleration->Update(meshes, transforms);
    if (!m_acceleration->TopLevel() || !UpdateRayDescriptors()) {
        m_status = "Hardware RT selected, but no traceable scene geometry is resident";
        return false;
    }
    m_active = true;
    return true;
}

bool VulkanLumeniteHardware::Record(VkCommandBuffer cmd, u32 frameSlot, GpuBuffer& probeOutput,
                                    const SceneView& scene) {
    if (!m_active || !m_volume || !probeOutput.buffer) return false;
    struct RayConstants { f32 originDistance[4]; u32 countsFrame[4]; f32 spacingSky[4]; f32 sunDirIntensity[4]; f32 sunColor[4]; f32 rotation[4]; } data{};
    data.originDistance[0] = scene.lumenite.probeOrigin.x; data.originDistance[1] = scene.lumenite.probeOrigin.y;
    data.originDistance[2] = scene.lumenite.probeOrigin.z; data.originDistance[3] = scene.lumenite.maxTraceDistance;
    data.countsFrame[0] = m_dimX; data.countsFrame[1] = m_dimY; data.countsFrame[2] = m_dimZ; data.countsFrame[3] = frameSlot;
    data.spacingSky[0] = data.spacingSky[1] = data.spacingSky[2] = scene.lumenite.probeSpacing;
    data.spacingSky[3] = scene.lighting.iblIntensity;
    data.sunDirIntensity[0] = scene.lighting.sunDirection.x; data.sunDirIntensity[1] = scene.lighting.sunDirection.y;
    data.sunDirIntensity[2] = scene.lighting.sunDirection.z; data.sunDirIntensity[3] = scene.lighting.sunIntensity;
    data.sunColor[0] = scene.lighting.sunColor.x; data.sunColor[1] = scene.lighting.sunColor.y; data.sunColor[2] = scene.lighting.sunColor.z;
    const float bounceDistance = std::max(1.f, std::min(scene.lumenite.maxTraceDistance, scene.lumenite.indirectDistance));
    data.originDistance[3] = bounceDistance;
    m_volume->SetProbeMaxRayDistance(bounceDistance);
    m_volume->SetProbeHysteresis(scene.lumenite.temporalAccumulation
        ? 1.f - std::clamp(scene.lumenite.historyRejection, 0.01f, 1.f) : 0.f);
    m_volume->Update();
    const auto rotation = m_volume->GetDescGPU().probeRayRotation;
    std::memcpy(data.rotation, &rotation, sizeof(data.rotation));
    std::memcpy(m_rayConstants.mapped, &data, sizeof(data));
    VkMemoryBarrier readHistory{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    readHistory.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    readHistory.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR, 0, 1, &readHistory, 0, nullptr, 0, nullptr);
    rtxgi::vulkan::DDGIVolume* volumes[] = {m_volume.get()};
    if (rtxgi::vulkan::UploadDDGIVolumeConstants(m_device, cmd, frameSlot, 1, volumes) != rtxgi::ERTXGIStatus::OK) return false;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, m_rayPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, m_rayLayout, 0, 1, &m_raySet, 0, nullptr);
    u32 width = 0, height = 0, depth = 0;
    m_volume->GetRayDispatchDimensions(width, height, depth);
    const VkStridedDeviceAddressRegionKHR callable{};
    m_traceRays(cmd, &m_raygenRegion, &m_missRegion, &m_hitRegion, &callable, width, height, depth);
    VkMemoryBarrier rayBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    rayBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; rayBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &rayBarrier, 0, nullptr, 0, nullptr);
    if (rtxgi::vulkan::UpdateDDGIVolumeProbes(cmd, 1, volumes) != rtxgi::ERTXGIStatus::OK) return false;
    if (rtxgi::vulkan::RelocateDDGIVolumeProbes(cmd, 1, volumes) != rtxgi::ERTXGIStatus::OK) return false;
    if (rtxgi::vulkan::ClassifyDDGIVolumeProbes(cmd, 1, volumes) != rtxgi::ERTXGIStatus::OK) return false;
    rtxgi::vulkan::CalculateDDGIVolumeVariability(cmd, 1, volumes);

    VkMemoryBarrier blendBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    blendBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; blendBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &blendBarrier, 0, nullptr, 0, nullptr);
    VkDescriptorImageInfo irradiance{m_probeSampler, m_volume->GetProbeIrradianceView(), VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorBufferInfo output{probeOutput.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet writes[2]{};
    writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[0].dstSet = m_extractSet; writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; writes[0].descriptorCount = 1; writes[0].pImageInfo = &irradiance;
    writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[1].dstSet = m_extractSet; writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; writes[1].descriptorCount = 1; writes[1].pBufferInfo = &output;
    vkUpdateDescriptorSets(m_device, 2, writes, 0, nullptr);
    const u32 dims[4] = {m_dimX, m_dimY, m_dimZ, 0};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_extractPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_extractLayout, 0, 1, &m_extractSet, 0, nullptr);
    vkCmdPushConstants(cmd, m_extractLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(dims), dims);
    const u32 count = m_dimX * m_dimY * m_dimZ;
    vkCmdDispatch(cmd, (count + 63u) / 64u, 1, 1);
    VkMemoryBarrier outputBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    outputBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; outputBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 1, &outputBarrier, 0, nullptr, 0, nullptr);
    return true;
}

} // namespace Luma::Rendering

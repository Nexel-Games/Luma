#include "Vulkan/RayTracing/LuminiteRayPasses.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanShader.h"

namespace Luma::Rendering {
namespace {

struct Push {
    f32 invViewProjection[16];
    f32 cameraPosition[3];
    u32 frameIndex;
};
static_assert(sizeof(Push) == 80);

constexpr u32 kSetBindings = 3;

u32 AlignUp(u32 value, u32 alignment) { return (value + alignment - 1u) & ~(alignment - 1u); }

f32 Sanitize(f32 v) {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 65504.0f) : 0.0f;
}

}  // namespace

Math::Vec4 PackRelaxRadianceHitDist(const Math::Vec3& radiance, f32 hitDist) {
    const bool bad = !std::isfinite(radiance.x) || !std::isfinite(radiance.y) || !std::isfinite(radiance.z);
    return {bad ? 0.0f : Sanitize(radiance.x), bad ? 0.0f : Sanitize(radiance.y),
            bad ? 0.0f : Sanitize(radiance.z), Sanitize(hitDist)};
}

Math::Mat4 NrdViewToClip(const Math::Mat4& vulkanProjection) {
    Math::Mat4 r = vulkanProjection;
    for (int column = 0; column < 4; ++column) r.m[column * 4 + 1] = -r.m[column * 4 + 1];
    return r;
}

LuminiteRayPasses::LuminiteRayPasses(VkPhysicalDevice physical, VkDevice device,
                                     const std::string& shaderDir, VkDescriptorSetLayout raySetLayout)
    : m_physical(physical), m_device(device) {
    m_traceRays = reinterpret_cast<PFN_vkCmdTraceRaysKHR>(vkGetDeviceProcAddr(device, "vkCmdTraceRaysKHR"));
    if (!m_traceRays || !raySetLayout) {
        LUMA_LOG_ERROR("Luminite", "Final gather needs Vulkan ray tracing pipelines");
        return;
    }
    if (!CreatePipeline(shaderDir, raySetLayout)) {
        LUMA_LOG_ERROR("Luminite", "Failed to create the final-gather ray pipeline");
        if (m_pipeline) vkDestroyPipeline(m_device, m_pipeline, nullptr);
        m_pipeline = VK_NULL_HANDLE;
    }
}

LuminiteRayPasses::~LuminiteRayPasses() {
    Release();
    if (m_pipeline) vkDestroyPipeline(m_device, m_pipeline, nullptr);
    if (m_layout) vkDestroyPipelineLayout(m_device, m_layout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(m_device, m_setLayout, nullptr);
    DestroyBuffer(m_device, m_sbt);
}

bool LuminiteRayPasses::CreatePipeline(const std::string& shaderDir, VkDescriptorSetLayout raySetLayout) {
    VkDescriptorSetLayoutBinding b[kSetBindings]{};
    for (u32 i = 0; i < kSetBindings; ++i) {
        b[i].binding = i;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_RAYGEN_BIT_KHR;
        b[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = kSetBindings;
    li.pBindings = b;
    if (vkCreateDescriptorSetLayout(m_device, &li, nullptr, &m_setLayout) != VK_SUCCESS) return false;

    const VkDescriptorSetLayout layouts[2] = {raySetLayout, m_setLayout};
    VkPushConstantRange push{VK_SHADER_STAGE_RAYGEN_BIT_KHR, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 2;
    pl.pSetLayouts = layouts;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_layout) != VK_SUCCESS) return false;

    VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &m_setLayout;
    if (vkAllocateDescriptorSets(m_device, &ai, &m_set) != VK_SUCCESS) return false;

    const char* files[3] = {"/luminite_finalgather.rgen.spv", "/lumenite_gi.rmiss.spv", "/lumenite_gi.rchit.spv"};
    VkShaderModule modules[3]{};
    for (u32 i = 0; i < 3; ++i) {
        modules[i] = LoadShaderModule(m_device, shaderDir + files[i]);
        if (!modules[i]) LUMA_LOG_ERROR("Luminite", "Failed to load {}{}", shaderDir, files[i]);
    }
    if (!modules[0] || !modules[1] || !modules[2]) {
        for (VkShaderModule module : modules) if (module) vkDestroyShaderModule(m_device, module, nullptr);
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[3]{};
    const VkShaderStageFlagBits stageBits[3] = {VK_SHADER_STAGE_RAYGEN_BIT_KHR, VK_SHADER_STAGE_MISS_BIT_KHR,
                                                VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR};
    for (u32 i = 0; i < 3; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = stageBits[i];
        stages[i].module = modules[i];
        stages[i].pName = "main";
    }
    VkRayTracingShaderGroupCreateInfoKHR groups[3]{};
    for (u32 i = 0; i < 3; ++i) {
        groups[i].sType = VK_STRUCTURE_TYPE_RAY_TRACING_SHADER_GROUP_CREATE_INFO_KHR;
        groups[i].generalShader = VK_SHADER_UNUSED_KHR;
        groups[i].closestHitShader = VK_SHADER_UNUSED_KHR;
        groups[i].anyHitShader = VK_SHADER_UNUSED_KHR;
        groups[i].intersectionShader = VK_SHADER_UNUSED_KHR;
    }
    groups[0].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
    groups[0].generalShader = 0;
    groups[1].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR;
    groups[1].generalShader = 1;
    groups[2].type = VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR;
    groups[2].closestHitShader = 2;
    VkRayTracingPipelineCreateInfoKHR rp{VK_STRUCTURE_TYPE_RAY_TRACING_PIPELINE_CREATE_INFO_KHR};
    rp.stageCount = 3;
    rp.pStages = stages;
    rp.groupCount = 3;
    rp.pGroups = groups;
    rp.maxPipelineRayRecursionDepth = 1;
    rp.layout = m_layout;
    const auto createPipelines = reinterpret_cast<PFN_vkCreateRayTracingPipelinesKHR>(
        vkGetDeviceProcAddr(m_device, "vkCreateRayTracingPipelinesKHR"));
    const auto getHandles = reinterpret_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(
        vkGetDeviceProcAddr(m_device, "vkGetRayTracingShaderGroupHandlesKHR"));
    const VkResult result = createPipelines && getHandles
        ? createPipelines(m_device, VK_NULL_HANDLE, VK_NULL_HANDLE, 1, &rp, nullptr, &m_pipeline)
        : VK_ERROR_EXTENSION_NOT_PRESENT;
    for (VkShaderModule module : modules) vkDestroyShaderModule(m_device, module, nullptr);
    if (result != VK_SUCCESS) {
        m_pipeline = VK_NULL_HANDLE;
        return false;
    }

    VkPhysicalDeviceRayTracingPipelinePropertiesKHR rt{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    properties.pNext = &rt;
    vkGetPhysicalDeviceProperties2(m_physical, &properties);
    const u32 record = AlignUp(rt.shaderGroupHandleSize, rt.shaderGroupBaseAlignment);
    std::vector<u8> handles(static_cast<usize>(rt.shaderGroupHandleSize) * 3u);
    if (getHandles(m_device, m_pipeline, 0, 3, handles.size(), handles.data()) != VK_SUCCESS) return false;
    m_sbt = CreateBuffer(m_physical, m_device, static_cast<VkDeviceSize>(record) * 3u,
                         VK_BUFFER_USAGE_SHADER_BINDING_TABLE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (!m_sbt.mapped) return false;
    auto* dst = static_cast<u8*>(m_sbt.mapped);
    for (u32 i = 0; i < 3; ++i)
        std::memcpy(dst + record * i, handles.data() + rt.shaderGroupHandleSize * i, rt.shaderGroupHandleSize);
    VkBufferDeviceAddressInfo address{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    address.buffer = m_sbt.buffer;
    const VkDeviceAddress base = vkGetBufferDeviceAddress(m_device, &address);
    m_raygenRegion = {base, record, record};
    m_missRegion = {base + record, record, record};
    m_hitRegion = {base + record * 2u, record, record};
    return true;
}

bool LuminiteRayPasses::CreateTarget(VkFormat format, Target& target) {
    target.format = format;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {m_width, m_height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    // Storage (written here, read by NRD), sampled (debug views),
    // transfer src (captures/readback).
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_device, &ii, nullptr, &target.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(m_device, target.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = FindMemoryType(m_physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &ai, nullptr, &target.memory) != VK_SUCCESS) return false;
    if (vkBindImageMemory(m_device, target.image, target.memory, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = target.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return vkCreateImageView(m_device, &vi, nullptr, &target.view) == VK_SUCCESS;
}

void LuminiteRayPasses::DestroyTarget(Target& target) {
    if (target.view) vkDestroyImageView(m_device, target.view, nullptr);
    if (target.image) vkDestroyImage(m_device, target.image, nullptr);
    if (target.memory) vkFreeMemory(m_device, target.memory, nullptr);
    target = {};
}

void LuminiteRayPasses::Release() {
    DestroyTarget(m_finalGather);
    m_width = m_height = 0;
    m_sources = {};
}

bool LuminiteRayPasses::Resize(u32 width, u32 height, const Sources& sources) {
    if (!IsValid() || width == 0 || height == 0) return false;
    if (width == m_width && height == m_height && m_finalGather.image) {
        if (!(sources == m_sources)) {
            m_sources = sources;
            WriteDescriptors();
        }
        return true;
    }
    Release();
    m_width = width;
    m_height = height;
    if (!CreateTarget(kFinalGatherFormat, m_finalGather)) {
        LUMA_LOG_ERROR("Luminite", "Could not allocate the final-gather target ({}x{})", width, height);
        Release();
        return false;
    }
    m_sources = sources;
    WriteDescriptors();
    return true;
}

void LuminiteRayPasses::WriteDescriptors() {
    const VkDescriptorImageInfo images[kSetBindings] = {
        {m_sources.sampler, m_sources.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
        {m_sources.sampler, m_sources.normal, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {VK_NULL_HANDLE, m_finalGather.view, VK_IMAGE_LAYOUT_GENERAL},
    };
    VkWriteDescriptorSet w[kSetBindings]{};
    for (u32 i = 0; i < kSetBindings; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = m_set;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(m_device, kSetBindings, w, 0, nullptr);
}

void LuminiteRayPasses::RecordFinalGather(VkCommandBuffer cmd, VkDescriptorSet raySet,
                                          const FinalGatherView& view) {
    if (!IsValid() || !m_finalGather.image || !raySet || !m_sources.depth || !m_sources.normal) return;

    // Discard the previous frame's samples once NRD (compute) has read them.
    VkImageMemoryBarrier toGeneral{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    toGeneral.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toGeneral.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    toGeneral.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    toGeneral.srcQueueFamilyIndex = toGeneral.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toGeneral.image = m_finalGather.image;
    toGeneral.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR,
                         0, 0, nullptr, 0, nullptr, 1, &toGeneral);

    Push push{};
    std::copy(std::begin(view.inverseViewProjection.m), std::end(view.inverseViewProjection.m),
              push.invViewProjection);
    push.cameraPosition[0] = view.cameraPosition.x;
    push.cameraPosition[1] = view.cameraPosition.y;
    push.cameraPosition[2] = view.cameraPosition.z;
    push.frameIndex = view.frameIndex;
    const VkDescriptorSet sets[2] = {raySet, m_set};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, m_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, m_layout, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_RAYGEN_BIT_KHR, 0, sizeof(Push), &push);
    const VkStridedDeviceAddressRegionKHR callable{};
    m_traceRays(cmd, &m_raygenRegion, &m_missRegion, &m_hitRegion, &callable, m_width, m_height, 1);
}

}  // namespace Luma::Rendering

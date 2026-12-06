#include "Vulkan/Fluid/FluidDepthSmoother.h"

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanMemory.h"
#include "Vulkan/VulkanShader.h"

namespace Luma::Rendering {
namespace {

struct Push {
    i32 dir[2];
    i32 size[2];
    f32 radiusScale;
    f32 range;
    f32 pad[2];
};
static_assert(sizeof(Push) == 32);

constexpr u32 kGroup = 8;  // FluidDepthSmooth.comp local size
constexpr VkFormat kFormat = VK_FORMAT_R32_SFLOAT;

}  // namespace

FluidDepthSmoother::FluidDepthSmoother(VkPhysicalDevice physical, VkDevice device,
                                       const std::string& shaderDir)
    : m_physical(physical), m_device(device) {
    VkDescriptorSetLayoutBinding b[2]{};
    for (u32 i = 0; i < 2; ++i) {
        b[i].binding = i;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 2;
    li.pBindings = b;
    if (vkCreateDescriptorSetLayout(m_device, &li, nullptr, &m_setLayout) != VK_SUCCESS) return;

    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_layout) != VK_SUCCESS) return;

    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 2;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &size;
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_pool) != VK_SUCCESS) return;
    const VkDescriptorSetLayout layouts[2] = {m_setLayout, m_setLayout};
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = 2;
    ai.pSetLayouts = layouts;
    if (vkAllocateDescriptorSets(m_device, &ai, m_sets) != VK_SUCCESS) return;

    const std::string path = shaderDir + "/fluid/FluidDepthSmooth.comp.spv";
    VkShaderModule module = LoadShaderModule(m_device, path);
    if (!module) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to load {}", path);
        return;
    }
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = module;
    ci.stage.pName = "main";
    ci.layout = m_layout;
    if (vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &m_pipeline) != VK_SUCCESS)
        m_pipeline = VK_NULL_HANDLE;
    vkDestroyShaderModule(m_device, module, nullptr);
}

FluidDepthSmoother::~FluidDepthSmoother() {
    Release();
    if (m_pipeline) vkDestroyPipeline(m_device, m_pipeline, nullptr);
    if (m_layout) vkDestroyPipelineLayout(m_device, m_layout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(m_device, m_setLayout, nullptr);
}

void FluidDepthSmoother::Release() {
    if (m_tempView) vkDestroyImageView(m_device, m_tempView, nullptr);
    if (m_temp) vkDestroyImage(m_device, m_temp, nullptr);
    if (m_tempMemory) vkFreeMemory(m_device, m_tempMemory, nullptr);
    m_tempView = VK_NULL_HANDLE;
    m_temp = VK_NULL_HANDLE;
    m_tempMemory = VK_NULL_HANDLE;
    m_width = m_height = 0;
}

bool FluidDepthSmoother::Resize(u32 width, u32 height, VkImageView depthView) {
    if (!IsValid() || width == 0 || height == 0 || !depthView) return false;
    Release();
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = kFormat;
    ii.extent = {width, height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_device, &ii, nullptr, &m_temp) != VK_SUCCESS) {
        Release();
        return false;
    }
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(m_device, m_temp, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = FindMemoryType(m_physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &ai, nullptr, &m_tempMemory) != VK_SUCCESS ||
        vkBindImageMemory(m_device, m_temp, m_tempMemory, 0) != VK_SUCCESS) {
        Release();
        return false;
    }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = m_temp;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = kFormat;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(m_device, &vi, nullptr, &m_tempView) != VK_SUCCESS) {
        Release();
        return false;
    }
    m_width = width;
    m_height = height;
    WriteSets(depthView);
    return true;
}

void FluidDepthSmoother::WriteSets(VkImageView depthView) {
    const VkDescriptorImageInfo depth{VK_NULL_HANDLE, depthView, VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo temp{VK_NULL_HANDLE, m_tempView, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w[4]{};
    const VkDescriptorImageInfo* order[4] = {&depth, &temp, &temp, &depth};
    for (u32 i = 0; i < 4; ++i) {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = m_sets[i / 2];
        w[i].dstBinding = i % 2;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[i].pImageInfo = order[i];
    }
    vkUpdateDescriptorSets(m_device, 4, w, 0, nullptr);
}

void FluidDepthSmoother::Record(VkCommandBuffer cmd, VkImage depth, f32 radiusScale, f32 range,
                                u32 iterations) {
    if (!IsValid() || !m_temp || !depth) return;
    auto barrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags src,
                       VkAccessFlags dst, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcAccessMask = src;
        b.dstAccessMask = dst;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    barrier(depth, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    barrier(m_temp, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
            VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    const u32 gx = (m_width + kGroup - 1) / kGroup, gy = (m_height + kGroup - 1) / kGroup;
    for (u32 it = 0; it < iterations * 2; ++it) {
        const u32 pass = it % 2;  // 0: depth -> temp, 1: temp -> depth
        Push push{};
        // Each dispatch is a full 2-D pass; dir.x selects the spiral rotation
        // so successive passes sample different offsets.
        push.dir[0] = static_cast<i32>(it);
        push.dir[1] = 0;
        push.size[0] = static_cast<i32>(m_width);
        push.size[1] = static_cast<i32>(m_height);
        push.radiusScale = radiusScale;
        push.range = range;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 1, &m_sets[pass], 0,
                                nullptr);
        vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
        vkCmdDispatch(cmd, gx, gy, 1);
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &mb, 0, nullptr, 0, nullptr);
    }
    barrier(depth, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

}  // namespace Luma::Rendering

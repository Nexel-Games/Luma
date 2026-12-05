#include "Vulkan/Denoise/LuminiteDenoiseInputs.h"

#include <algorithm>
#include <cmath>

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanMemory.h"
#include "Vulkan/VulkanShader.h"

namespace Luma::Rendering {
namespace {

struct Push {
    f32 invProjection[16];
    i32 size[2];
    f32 skyViewZ;
    f32 pad;
};
static_assert(sizeof(Push) == 80);

constexpr u32 kGroup = 8;  // luminite_denoise_inputs.comp local size
constexpr u32 kBindings = 5;

f32 Step(f32 edge, f32 x) { return x < edge ? 0.0f : 1.0f; }

f32 ProjectViewZ(f32 depth, const Math::Vec2& uv, const Math::Mat4& inv) {
    const f32 c[4] = {uv.x * 2.0f - 1.0f, uv.y * 2.0f - 1.0f, depth, 1.0f};
    f32 z = 0.0f, w = 0.0f;
    for (int k = 0; k < 4; ++k) {
        z += inv.m[k * 4 + 2] * c[k];
        w += inv.m[k * 4 + 3] * c[k];
    }
    return z / w;
}

}  // namespace

Math::Vec4 PackNrdNormalRoughness(const Math::Vec3& n, f32 roughness) {
    const f32 sum = std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
    f32 x = n.x / sum, y = n.y / sum;
    const f32 z = n.z / sum;
    if (z < 0.0f) {
        const f32 wx = (1.0f - std::abs(y)) * (Step(0.0f, x) * 2.0f - 1.0f);
        const f32 wy = (1.0f - std::abs(x)) * (Step(0.0f, y) * 2.0f - 1.0f);
        x = wx;
        y = wy;
    }
    return {x * 0.5f + 0.5f, y * 0.5f + 0.5f, std::clamp(roughness, 0.0f, 1.0f), 0.0f};
}

f32 LinearViewZ(f32 depth, const Math::Vec2& uv, const Math::Mat4& inverseProjection) {
    if (depth >= 1.0f) {
        const f32 forward = ProjectViewZ(0.5f, uv, inverseProjection);
        return (forward < 0.0f ? -1.0f : 1.0f) * LuminiteDenoiseInputs::kSkyViewZ;
    }
    return ProjectViewZ(depth, uv, inverseProjection);
}

LuminiteDenoiseInputs::LuminiteDenoiseInputs(VkPhysicalDevice physical, VkDevice device,
                                             const std::string& shaderDir)
    : m_physical(physical), m_device(device) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(m_physical, kNormalRoughnessFormat, &props);
    if (!(props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) {
        LUMA_LOG_ERROR("Luminite", "GPU cannot write A2B10G10R10 storage images; NRD inputs unavailable");
        return;
    }

    VkDescriptorSetLayoutBinding b[kBindings]{};
    for (u32 i = 0; i < kBindings; ++i) {
        b[i].binding = i;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        b[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                    : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = kBindings;
    li.pBindings = b;
    if (vkCreateDescriptorSetLayout(m_device, &li, nullptr, &m_setLayout) != VK_SUCCESS) return;

    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_layout) != VK_SUCCESS) return;

    VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 3}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_pool) != VK_SUCCESS) return;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &m_setLayout;
    if (vkAllocateDescriptorSets(m_device, &ai, &m_set) != VK_SUCCESS) return;

    const std::string path = shaderDir + "/luminite_denoise_inputs.comp.spv";
    VkShaderModule module = LoadShaderModule(m_device, path);
    if (!module) {
        LUMA_LOG_ERROR("Luminite", "Failed to load {}", path);
        return;
    }
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = module;
    ci.stage.pName = "main";
    ci.layout = m_layout;
    if (vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &m_pipeline) != VK_SUCCESS) {
        m_pipeline = VK_NULL_HANDLE;
        LUMA_LOG_ERROR("Luminite", "Failed to create the NRD input pipeline");
    }
    vkDestroyShaderModule(m_device, module, nullptr);
}

LuminiteDenoiseInputs::~LuminiteDenoiseInputs() {
    Release();
    if (m_pipeline) vkDestroyPipeline(m_device, m_pipeline, nullptr);
    if (m_layout) vkDestroyPipelineLayout(m_device, m_layout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(m_device, m_setLayout, nullptr);
}

bool LuminiteDenoiseInputs::CreateTarget(VkFormat format, Target& target) {
    target.format = format;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {m_width, m_height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    // Storage (written here, read by NRD), sampled (debug views, RT passes),
    // transfer src (captures/readback).
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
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

void LuminiteDenoiseInputs::DestroyTarget(Target& target) {
    if (target.view) vkDestroyImageView(m_device, target.view, nullptr);
    if (target.image) vkDestroyImage(m_device, target.image, nullptr);
    if (target.memory) vkFreeMemory(m_device, target.memory, nullptr);
    target = {};
}

void LuminiteDenoiseInputs::Release() {
    DestroyTarget(m_viewZ);
    DestroyTarget(m_normalRoughness);
    DestroyTarget(m_motion);
    m_width = m_height = 0;
    m_sources = {};
}

bool LuminiteDenoiseInputs::Resize(u32 width, u32 height, const Sources& sources) {
    if (!IsValid() || width == 0 || height == 0) return false;
    if (width == m_width && height == m_height && m_viewZ.image) {
        if (!(sources == m_sources)) {
            m_sources = sources;
            WriteDescriptors();
        }
        return true;
    }
    Release();
    m_width = width;
    m_height = height;
    if (!CreateTarget(kViewZFormat, m_viewZ) ||
        !CreateTarget(kNormalRoughnessFormat, m_normalRoughness) ||
        !CreateTarget(kMotionFormat, m_motion)) {
        LUMA_LOG_ERROR("Luminite", "Could not allocate NRD input targets ({}x{})", width, height);
        Release();
        return false;
    }
    m_sources = sources;
    WriteDescriptors();
    return true;
}

void LuminiteDenoiseInputs::WriteDescriptors() {
    const VkDescriptorImageInfo images[kBindings] = {
        {m_sources.sampler, m_sources.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
        {m_sources.sampler, m_sources.normal, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {VK_NULL_HANDLE, m_viewZ.view, VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE, m_normalRoughness.view, VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE, m_motion.view, VK_IMAGE_LAYOUT_GENERAL},
    };
    VkWriteDescriptorSet w[kBindings]{};
    for (u32 i = 0; i < kBindings; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = m_set;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                    : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(m_device, kBindings, w, 0, nullptr);
}

void LuminiteDenoiseInputs::Record(VkCommandBuffer cmd, const Math::Mat4& inverseProjection) {
    if (!IsValid() || !m_viewZ.image || !m_sources.depth || !m_sources.normal) return;

    // Discard last frame's contents; wait for any earlier reader (NRD, RT
    // passes, debug views) before overwriting.
    VkImageMemoryBarrier toGeneral[3]{};
    const VkImage images[3] = {m_viewZ.image, m_normalRoughness.image, m_motion.image};
    for (u32 i = 0; i < 3; ++i) {
        toGeneral[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toGeneral[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toGeneral[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        toGeneral[i].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        toGeneral[i].srcQueueFamilyIndex = toGeneral[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toGeneral[i].image = images[i];
        toGeneral[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 3, toGeneral);

    Push push{};
    std::copy(std::begin(inverseProjection.m), std::end(inverseProjection.m), push.invProjection);
    push.size[0] = static_cast<i32>(m_width);
    push.size[1] = static_cast<i32>(m_height);
    push.skyViewZ = kSkyViewZ;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 1, &m_set, 0, nullptr);
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
    vkCmdDispatch(cmd, (m_width + kGroup - 1) / kGroup, (m_height + kGroup - 1) / kGroup, 1);
}

}  // namespace Luma::Rendering

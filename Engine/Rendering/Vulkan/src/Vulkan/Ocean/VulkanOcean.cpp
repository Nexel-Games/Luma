#include "Vulkan/Ocean/VulkanOcean.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanShader.h"

namespace Luma::Rendering {
namespace {

constexpr f32 kPi = 3.14159265358979f;
constexpr f32 kG = 9.81f;
constexpr VkFormat kSpectrumFormat = VK_FORMAT_R32G32B32A32_SFLOAT;
constexpr VkFormat kTextureFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr f32 kInnerCell = 0.15f;      // metres: grid cell size near the camera
constexpr u32 kAngularSegments = 384;  // around the camera
constexpr f32 kGridRadius = 40000.0f;  // metres: reaches the visible horizon

// Shared by the three compute stages (OceanSpectrum/FFT/Assemble.comp).
struct ComputePush {
    f32 lengths[4];
    f32 time;
    f32 dt;
    f32 choppiness;
    f32 foamAmount;
    i32 vertical;
    f32 depth;          // m, 0 = deep water
    f32 foamThreshold;  // Jacobian below which crests break
    f32 foamLifetime;   // s
};
static_assert(sizeof(ComputePush) == 48);

// OceanCommon.glsl OceanFrame (std140).
struct OceanFrameGpu {
    Math::Mat4 viewProj;
    Math::Mat4 invViewProj;
    f32 camPos[4];
    f32 lengths[4];
    f32 params[4];
    f32 gridCentre[4];
    f32 foam[4];     // rgb colour, w breakup noise scale
    f32 shading[4];  // x sun glitter, y subsurface, z normal strength, w horizon haze distance
    // Water material (FluidWaterOptics).
    f32 shallowColor[4];
    f32 deepColor[4];
    f32 absorptionIOR[4];
    f32 scatteringRoughness[4];
    f32 misc[4];
    f32 contact[4];  // x contact foam width, y strength, z interactor count
    f32 interactors[OceanView::kMaxInteractors * 3][4];
};
static_assert(sizeof(OceanFrameGpu) == 128 + 12 * 16 + OceanView::kMaxInteractors * 48);

struct InitialSpectrumEntry {
    f32 h0[2];        // h0(k)
    f32 h0MinusK[2];  // conj(h0(-k))
};

VkShaderModule Load(VkDevice device, const std::string& path) {
    VkShaderModule module = LoadShaderModule(device, path);
    if (!module) LUMA_LOG_ERROR("VulkanOcean", "Failed to load {}", path);
    return module;
}

void ImageBarrier(VkCommandBuffer cmd, VkImage image, u32 baseMip, u32 mipCount, VkImageLayout oldLayout,
                  VkImageLayout newLayout, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                  VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, baseMip, mipCount, 0, VK_REMAINING_ARRAY_LAYERS};
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

}  // namespace

VulkanOcean::VulkanOcean(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                         VkDescriptorSetLayout lightingSetLayout, VkFormat colorFormat, VkFormat depthFormat,
                         u32 frameSlots)
    : m_physical(physical), m_device(device), m_slots(std::clamp(frameSlots, 1u, kMaxSlots)) {
    const u32 mips = 1u + static_cast<u32>(std::log2(static_cast<f32>(kN)));
    if (!CreateImage(m_spectrum, kSpectrumFormat, kCascades * 2, 1) ||
        !CreateImage(m_displacement, kTextureFormat, kCascades, mips) ||
        !CreateImage(m_derivatives, kTextureFormat, kCascades, mips))
        return;

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.anisotropyEnable = VK_TRUE;  // grazing views of the far ocean
    si.maxAnisotropy = 8.0f;
    si.maxLod = static_cast<f32>(mips);
    if (vkCreateSampler(m_device, &si, nullptr, &m_sampler) != VK_SUCCESS) return;

    const VkDeviceSize spectrumBytes = sizeof(InitialSpectrumEntry) * kN * kN * kCascades;
    constexpr VkMemoryPropertyFlags kHost = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (u32 s = 0; s < m_slots; ++s) {
        m_initialSpectrum[s] = CreateBuffer(m_physical, m_device, spectrumBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, kHost, true);
        m_frameUbo[s] = CreateBuffer(m_physical, m_device, sizeof(OceanFrameGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kHost, true);
        if (!m_initialSpectrum[s].mapped || !m_frameUbo[s].mapped) return;
    }
    if (!BuildGrid()) return;
    if (!CreatePipelines(shaderDir, lightingSetLayout, colorFormat, depthFormat)) return;

    // Descriptor sets: compute (h0 buffer per slot + images), draw (textures + frame UBO per slot).
    std::array<VkDescriptorPoolSize, 4> sizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kMaxSlots},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kMaxSlots * 3},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxSlots * 4},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kMaxSlots},
    }};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = kMaxSlots * 2;
    pi.poolSizeCount = static_cast<u32>(sizes.size());
    pi.pPoolSizes = sizes.data();
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_pool) != VK_SUCCESS) return;
    for (u32 s = 0; s < m_slots; ++s) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &m_computeSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &m_computeSets[s]) != VK_SUCCESS) return;
        ai.pSetLayouts = &m_drawSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &m_drawSets[s]) != VK_SUCCESS) return;

        const VkDescriptorBufferInfo h0{m_initialSpectrum[s].buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorImageInfo spectrum{VK_NULL_HANDLE, m_spectrum.storage, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo dispStorage{VK_NULL_HANDLE, m_displacement.storage, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo derivStorage{VK_NULL_HANDLE, m_derivatives.storage, VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo dispSampled{m_sampler, m_displacement.sampled, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo derivSampled{m_sampler, m_derivatives.sampled, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorBufferInfo ubo{m_frameUbo[s].buffer, 0, sizeof(OceanFrameGpu)};
        std::array<VkWriteDescriptorSet, 7> w{};
        for (auto& x : w) { x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; x.descriptorCount = 1; }
        w[0].dstSet = m_computeSets[s]; w[0].dstBinding = 0; w[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[0].pBufferInfo = &h0;
        w[1].dstSet = m_computeSets[s]; w[1].dstBinding = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w[1].pImageInfo = &spectrum;
        w[2].dstSet = m_computeSets[s]; w[2].dstBinding = 2; w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w[2].pImageInfo = &dispStorage;
        w[3].dstSet = m_computeSets[s]; w[3].dstBinding = 3; w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; w[3].pImageInfo = &derivStorage;
        w[4].dstSet = m_drawSets[s]; w[4].dstBinding = 0; w[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[4].pImageInfo = &dispSampled;
        w[5].dstSet = m_drawSets[s]; w[5].dstBinding = 1; w[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[5].pImageInfo = &derivSampled;
        w[6].dstSet = m_drawSets[s]; w[6].dstBinding = 2; w[6].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[6].pBufferInfo = &ubo;
        vkUpdateDescriptorSets(m_device, static_cast<u32>(w.size()), w.data(), 0, nullptr);
    }
    m_valid = true;
    LUMA_LOG_INFO("VulkanOcean", "GPU spectral ocean ready ({} cascades of {}^2, {} grid indices)", kCascades, kN,
                  m_indexCount);
}

VulkanOcean::~VulkanOcean() {
    for (VkPipeline p : {m_spectrumPipeline, m_fftPipeline, m_assemblePipeline, m_drawPipeline})
        if (p) vkDestroyPipeline(m_device, p, nullptr);
    if (m_computeLayout) vkDestroyPipelineLayout(m_device, m_computeLayout, nullptr);
    if (m_drawLayout) vkDestroyPipelineLayout(m_device, m_drawLayout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    if (m_computeSetLayout) vkDestroyDescriptorSetLayout(m_device, m_computeSetLayout, nullptr);
    if (m_drawSetLayout) vkDestroyDescriptorSetLayout(m_device, m_drawSetLayout, nullptr);
    if (m_sampler) vkDestroySampler(m_device, m_sampler, nullptr);
    for (auto& b : m_initialSpectrum) if (b.buffer) DestroyBuffer(m_device, b);
    for (auto& b : m_frameUbo) if (b.buffer) DestroyBuffer(m_device, b);
    if (m_vertices.buffer) DestroyBuffer(m_device, m_vertices);
    if (m_indices.buffer) DestroyBuffer(m_device, m_indices);
    DestroyImage(m_spectrum);
    DestroyImage(m_displacement);
    DestroyImage(m_derivatives);
}

bool VulkanOcean::CreateImage(Image& out, VkFormat format, u32 layers, u32 mips) {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {kN, kN, 1};
    ii.mipLevels = mips;
    ii.arrayLayers = layers;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_device, &ii, nullptr, &out.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(m_device, out.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = FindMemoryType(m_physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &ai, nullptr, &out.memory) != VK_SUCCESS ||
        vkBindImageMemory(m_device, out.image, out.memory, 0) != VK_SUCCESS)
        return false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
    if (vkCreateImageView(m_device, &vi, nullptr, &out.sampled) != VK_SUCCESS) return false;
    vi.subresourceRange.levelCount = 1;
    if (vkCreateImageView(m_device, &vi, nullptr, &out.storage) != VK_SUCCESS) return false;
    out.mips = mips;
    return true;
}

void VulkanOcean::DestroyImage(Image& img) {
    if (img.sampled) vkDestroyImageView(m_device, img.sampled, nullptr);
    if (img.storage) vkDestroyImageView(m_device, img.storage, nullptr);
    if (img.image) vkDestroyImage(m_device, img.image, nullptr);
    if (img.memory) vkFreeMemory(m_device, img.memory, nullptr);
    img = Image{};
}

bool VulkanOcean::CreatePipelines(const std::string& shaderDir, VkDescriptorSetLayout lightingSetLayout,
                                  VkFormat colorFormat, VkFormat depthFormat) {
    std::array<VkDescriptorSetLayoutBinding, 4> cb{{
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    }};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = static_cast<u32>(cb.size());
    dl.pBindings = cb.data();
    if (vkCreateDescriptorSetLayout(m_device, &dl, nullptr, &m_computeSetLayout) != VK_SUCCESS) return false;
    constexpr VkShaderStageFlags kDrawStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    std::array<VkDescriptorSetLayoutBinding, 5> db{{
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kDrawStages, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kDrawStages, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},  // scene colour
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},  // scene depth
    }};
    dl.bindingCount = static_cast<u32>(db.size());
    dl.pBindings = db.data();
    if (vkCreateDescriptorSetLayout(m_device, &dl, nullptr, &m_drawSetLayout) != VK_SUCCESS) return false;

    VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ComputePush)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_computeSetLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_computeLayout) != VK_SUCCESS) return false;
    const VkDescriptorSetLayout drawLayouts[2] = {m_drawSetLayout, lightingSetLayout};
    pl.setLayoutCount = 2;
    pl.pSetLayouts = drawLayouts;
    pl.pushConstantRangeCount = 0;
    pl.pPushConstantRanges = nullptr;
    if (vkCreatePipelineLayout(m_device, &pl, nullptr, &m_drawLayout) != VK_SUCCESS) return false;

    auto compute = [&](const char* name, VkPipeline& out) {
        VkShaderModule module = Load(m_device, shaderDir + "/ocean/" + name + ".spv");
        if (!module) return false;
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT,
                    module, "main", nullptr};
        ci.layout = m_computeLayout;
        const VkResult r = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &out);
        vkDestroyShaderModule(m_device, module, nullptr);
        return r == VK_SUCCESS;
    };
    if (!compute("OceanSpectrum.comp", m_spectrumPipeline) || !compute("OceanFFT.comp", m_fftPipeline) ||
        !compute("OceanAssemble.comp", m_assemblePipeline))
        return false;

    VkShaderModule vert = Load(m_device, shaderDir + "/ocean/Ocean.vert.spv");
    VkShaderModule frag = Load(m_device, shaderDir + "/ocean/Ocean.frag.spv");
    if (!vert || !frag) {
        if (vert) vkDestroyShaderModule(m_device, vert, nullptr);
        if (frag) vkDestroyShaderModule(m_device, frag, nullptr);
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};
    VkVertexInputBindingDescription binding{0, sizeof(f32) * 2, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attribute{0, 0, VK_FORMAT_R32G32_SFLOAT, 0};
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = 1;
    vertexInput.pVertexAttributeDescriptions = &attribute;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;  // steep waves show back faces near the camera
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blend;
    VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &colorFormat;
    rendering.depthAttachmentFormat = depthFormat;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &rendering;
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &vertexInput;
    gi.pInputAssemblyState = &assembly;
    gi.pViewportState = &viewport;
    gi.pRasterizationState = &raster;
    gi.pMultisampleState = &multisample;
    gi.pDepthStencilState = &depth;
    gi.pColorBlendState = &colorBlend;
    gi.pDynamicState = &dynamic;
    gi.layout = m_drawLayout;
    const VkResult r = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gi, nullptr, &m_drawPipeline);
    vkDestroyShaderModule(m_device, vert, nullptr);
    vkDestroyShaderModule(m_device, frag, nullptr);
    return r == VK_SUCCESS;
}

bool VulkanOcean::BuildGrid() {
    // Rings around the camera: fixed spacing near it, then each ring wider by
    // the angular cell size so cells stay roughly square out to the horizon.
    std::vector<f32> radii{0.0f};
    while (radii.back() < kGridRadius) {
        const f32 r = radii.back();
        radii.push_back(r + std::max(kInnerCell, r * 2.0f * kPi / static_cast<f32>(kAngularSegments)));
    }
    m_gridRadius = radii.back();
    const u32 rings = static_cast<u32>(radii.size());
    std::vector<f32> vertices;
    vertices.reserve(static_cast<usize>(rings) * kAngularSegments * 2);
    for (f32 r : radii) {
        for (u32 a = 0; a < kAngularSegments; ++a) {
            const f32 angle = 2.0f * kPi * static_cast<f32>(a) / static_cast<f32>(kAngularSegments);
            vertices.push_back(r * std::cos(angle));
            vertices.push_back(r * std::sin(angle));
        }
    }
    std::vector<u32> indices;
    indices.reserve(static_cast<usize>(rings - 1) * kAngularSegments * 6);
    for (u32 ring = 0; ring + 1 < rings; ++ring) {
        for (u32 a = 0; a < kAngularSegments; ++a) {
            const u32 a1 = (a + 1) % kAngularSegments;
            const u32 i00 = ring * kAngularSegments + a, i01 = ring * kAngularSegments + a1;
            const u32 i10 = i00 + kAngularSegments, i11 = i01 + kAngularSegments;
            indices.insert(indices.end(), {i00, i10, i11, i00, i11, i01});
        }
    }
    constexpr VkMemoryPropertyFlags kHost = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    m_vertices = CreateBuffer(m_physical, m_device, vertices.size() * sizeof(f32), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, kHost, true);
    m_indices = CreateBuffer(m_physical, m_device, indices.size() * sizeof(u32), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, kHost, true);
    if (!m_vertices.mapped || !m_indices.mapped) return false;
    std::memcpy(m_vertices.mapped, vertices.data(), vertices.size() * sizeof(f32));
    std::memcpy(m_indices.mapped, indices.data(), indices.size() * sizeof(u32));
    m_indexCount = static_cast<u32>(indices.size());
    return true;
}

void VulkanOcean::Simulate(VkCommandBuffer cmd, u32 frameSlot, const OceanView& view) {
    if (!m_valid) return;
    const u32 slot = frameSlot % m_slots;
    if (!view.initialSpectrum || view.spectrumResolution != kN) return;
    for (u32 c = 0; c < kCascades; ++c) m_lengths[c] = view.cascadeLengths[c];
    if (m_slotSpectrumKey[slot] != view.spectrumKey) {
        std::memcpy(m_initialSpectrum[slot].mapped, view.initialSpectrum,
                    sizeof(InitialSpectrumEntry) * kN * kN * kCascades);
        m_slotSpectrumKey[slot] = view.spectrumKey;
    }
    m_dt = m_lastTime < 0.0f ? 0.0f : std::clamp(view.time - m_lastTime, 0.0f, 0.1f);
    m_lastTime = view.time;

    constexpr VkPipelineStageFlags kCompute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr VkPipelineStageFlags kReaders = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    if (!m_texturesInitialised) {
        ImageBarrier(cmd, m_spectrum.image, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                     VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, kCompute);
        ImageBarrier(cmd, m_displacement.image, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        const VkClearColorValue zero{};
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
        vkCmdClearColorImage(cmd, m_displacement.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
        ImageBarrier(cmd, m_displacement.image, 0, 1, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, kCompute);
        m_texturesInitialised = true;
    } else {
        // The previous frame's draw read these (same queue: the barrier waits for it).
        ImageBarrier(cmd, m_displacement.image, 0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     0, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, kReaders, kCompute);
    }
    ImageBarrier(cmd, m_derivatives.image, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0,
                 VK_ACCESS_SHADER_WRITE_BIT, kReaders, kCompute);

    ComputePush push{};
    for (u32 c = 0; c < kCascades; ++c) push.lengths[c] = m_lengths[c];
    push.time = view.time;
    push.dt = m_dt;
    push.choppiness = view.choppiness;
    push.foamAmount = view.foamAmount;
    push.depth = std::max(view.depth, 0.0f);
    push.foamThreshold = view.foamThreshold;
    push.foamLifetime = std::max(view.foamLifetime, 0.1f);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_computeLayout, 0, 1, &m_computeSets[slot], 0, nullptr);
    auto spectrumBarrier = [&]() {
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, kCompute, kCompute, 0, 1, &mb, 0, nullptr, 0, nullptr);
    };
    spectrumBarrier();  // the previous frame's FFT / assembly finished with the spectrum
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_spectrumPipeline);
    vkCmdPushConstants(cmd, m_computeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    vkCmdDispatch(cmd, kN / 8, kN / 8, kCascades);
    spectrumBarrier();
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_fftPipeline);
    for (i32 vertical = 0; vertical < 2; ++vertical) {
        push.vertical = vertical;
        vkCmdPushConstants(cmd, m_computeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
        vkCmdDispatch(cmd, kN, 1, kCascades * 2);
        spectrumBarrier();
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_assemblePipeline);
    vkCmdDispatch(cmd, kN / 8, kN / 8, kCascades);

    // Mip chains (far ocean samples coarser levels instead of aliasing).
    for (Image* img : {&m_displacement, &m_derivatives}) {
        ImageBarrier(cmd, img->image, 0, 1, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, kCompute, VK_PIPELINE_STAGE_TRANSFER_BIT);
        ImageBarrier(cmd, img->image, 1, img->mips - 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     0, VK_ACCESS_TRANSFER_WRITE_BIT, kReaders, VK_PIPELINE_STAGE_TRANSFER_BIT);
        for (u32 m = 1; m < img->mips; ++m) {
            const i32 src = static_cast<i32>(kN >> (m - 1)), dst = static_cast<i32>(kN >> m);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, kCascades};
            blit.srcOffsets[1] = {src, src, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, kCascades};
            blit.dstOffsets[1] = {std::max(dst, 1), std::max(dst, 1), 1};
            vkCmdBlitImage(cmd, img->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, img->image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            ImageBarrier(cmd, img->image, m, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT);
        }
        ImageBarrier(cmd, img->image, 0, img->mips, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                     VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, kReaders);
    }
}

void VulkanOcean::Draw(VkCommandBuffer cmd, u32 frameSlot, const OceanView& view, const Math::Mat4& viewProj,
                       const Math::Vec3& cameraPos, VkDescriptorSet lightingSet, VkImageView sceneColor,
                       VkImageView sceneDepth, VkSampler sceneSampler) {
    if (!m_valid || !m_texturesInitialised || !sceneColor || !sceneDepth) return;  // no spectrum simulated yet
    const u32 slot = frameSlot % m_slots;
    {
        // The scene copies are recreated with the viewport: rebind each frame
        // (this slot's set is not in flight: the frame slot's fence was waited).
        const VkDescriptorImageInfo color{sceneSampler, sceneColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo depth{sceneSampler, sceneDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[2]{};
        for (u32 i = 0; i < 2; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = m_drawSets[slot];
            w[i].dstBinding = 3 + i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[i].pImageInfo = i == 0 ? &color : &depth;
        }
        vkUpdateDescriptorSets(m_device, 2, w, 0, nullptr);
    }
    OceanFrameGpu frame{};
    frame.viewProj = viewProj;
    frame.invViewProj = Math::Inverse(viewProj);
    frame.camPos[0] = cameraPos.x; frame.camPos[1] = cameraPos.y; frame.camPos[2] = cameraPos.z;
    frame.camPos[3] = view.time;
    for (u32 c = 0; c < kCascades; ++c) frame.lengths[c] = m_lengths[c];

    frame.params[0] = view.choppiness;
    frame.params[1] = view.foamAmount;
    frame.params[3] = view.reflectionIntensity;
    // Snap the grid centre to the inner cell size (stable sampling near the camera).
    frame.gridCentre[0] = std::floor(cameraPos.x / kInnerCell) * kInnerCell;
    frame.gridCentre[1] = std::floor(cameraPos.z / kInnerCell) * kInnerCell;
    frame.gridCentre[2] = view.waterLevel;
    frame.gridCentre[3] = m_gridRadius;
    frame.foam[0] = view.foamColor.x; frame.foam[1] = view.foamColor.y; frame.foam[2] = view.foamColor.z;
    frame.foam[3] = view.foamDetailScale;
    frame.shading[0] = view.sunGlitter;
    frame.shading[1] = view.subsurface;
    frame.shading[2] = view.normalStrength;
    frame.shading[3] = std::max(view.horizonFogDistance, 1.0f);
    auto put = [](f32* dst, const Math::Vec4& v) { dst[0] = v.x; dst[1] = v.y; dst[2] = v.z; dst[3] = v.w; };
    put(frame.shallowColor, view.optics.shallowColor);
    put(frame.deepColor, view.optics.deepColor);
    put(frame.absorptionIOR, view.optics.absorptionIOR);
    put(frame.scatteringRoughness, view.optics.scatteringRoughness);
    put(frame.misc, view.optics.misc);
    const u32 interactors = std::min(view.interactorCount, OceanView::kMaxInteractors);
    frame.contact[0] = std::max(view.contactFoamWidth, 0.0f);
    frame.contact[1] = std::max(view.contactFoamStrength, 0.0f);
    frame.contact[2] = static_cast<f32>(interactors);
    for (u32 i = 0; i < interactors; ++i) {
        put(frame.interactors[i * 3], view.interactors[i].positionRadius);
        put(frame.interactors[i * 3 + 1], view.interactors[i].velocityImmersion);
        put(frame.interactors[i * 3 + 2], view.interactors[i].params);
    }
    std::memcpy(m_frameUbo[slot].mapped, &frame, sizeof(frame));

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_drawPipeline);
    const VkDescriptorSet sets[2] = {m_drawSets[slot], lightingSet};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_drawLayout, 0, 2, sets, 0, nullptr);
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &m_vertices.buffer, &offset);
    vkCmdBindIndexBuffer(cmd, m_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, m_indexCount, 1, 0, 0, 0);
}

}  // namespace Luma::Rendering

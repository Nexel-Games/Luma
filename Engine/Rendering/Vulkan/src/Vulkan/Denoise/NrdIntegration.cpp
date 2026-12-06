#include "Vulkan/Denoise/NrdIntegration.h"

#include <algorithm>
#include <cstring>

#if LUMA_WITH_NRD
#include <NRD.h>
#endif

#include "Luma/Core/Log.h"
#include "Vulkan/RayTracing/LuminiteRayPasses.h"
#include "Vulkan/VulkanMemory.h"

namespace Luma::Rendering {

#if LUMA_WITH_NRD
namespace {

// Upper bound on dispatches one Denoise call records (ReLAX diffuse uses ~10;
// later denoisers share the budget). Exceeding it is reported, never truncated.
constexpr u32 kMaxDispatchesPerFrame = 128;

u32 AlignUp(u32 value, u32 alignment) { return (value + alignment - 1u) / alignment * alignment; }

VkFormat ToVkFormat(nrd::Format format) {
    switch (format) {
        case nrd::Format::R8_UNORM: return VK_FORMAT_R8_UNORM;
        case nrd::Format::R8_SNORM: return VK_FORMAT_R8_SNORM;
        case nrd::Format::R8_UINT: return VK_FORMAT_R8_UINT;
        case nrd::Format::R8_SINT: return VK_FORMAT_R8_SINT;
        case nrd::Format::RG8_UNORM: return VK_FORMAT_R8G8_UNORM;
        case nrd::Format::RG8_SNORM: return VK_FORMAT_R8G8_SNORM;
        case nrd::Format::RG8_UINT: return VK_FORMAT_R8G8_UINT;
        case nrd::Format::RG8_SINT: return VK_FORMAT_R8G8_SINT;
        case nrd::Format::RGBA8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
        case nrd::Format::RGBA8_SNORM: return VK_FORMAT_R8G8B8A8_SNORM;
        case nrd::Format::RGBA8_UINT: return VK_FORMAT_R8G8B8A8_UINT;
        case nrd::Format::RGBA8_SINT: return VK_FORMAT_R8G8B8A8_SINT;
        case nrd::Format::RGBA8_SRGB: return VK_FORMAT_R8G8B8A8_SRGB;
        case nrd::Format::R16_UNORM: return VK_FORMAT_R16_UNORM;
        case nrd::Format::R16_SNORM: return VK_FORMAT_R16_SNORM;
        case nrd::Format::R16_UINT: return VK_FORMAT_R16_UINT;
        case nrd::Format::R16_SINT: return VK_FORMAT_R16_SINT;
        case nrd::Format::R16_SFLOAT: return VK_FORMAT_R16_SFLOAT;
        case nrd::Format::RG16_UNORM: return VK_FORMAT_R16G16_UNORM;
        case nrd::Format::RG16_SNORM: return VK_FORMAT_R16G16_SNORM;
        case nrd::Format::RG16_UINT: return VK_FORMAT_R16G16_UINT;
        case nrd::Format::RG16_SINT: return VK_FORMAT_R16G16_SINT;
        case nrd::Format::RG16_SFLOAT: return VK_FORMAT_R16G16_SFLOAT;
        case nrd::Format::RGBA16_UNORM: return VK_FORMAT_R16G16B16A16_UNORM;
        case nrd::Format::RGBA16_SNORM: return VK_FORMAT_R16G16B16A16_SNORM;
        case nrd::Format::RGBA16_UINT: return VK_FORMAT_R16G16B16A16_UINT;
        case nrd::Format::RGBA16_SINT: return VK_FORMAT_R16G16B16A16_SINT;
        case nrd::Format::RGBA16_SFLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
        case nrd::Format::R32_UINT: return VK_FORMAT_R32_UINT;
        case nrd::Format::R32_SINT: return VK_FORMAT_R32_SINT;
        case nrd::Format::R32_SFLOAT: return VK_FORMAT_R32_SFLOAT;
        case nrd::Format::RG32_UINT: return VK_FORMAT_R32G32_UINT;
        case nrd::Format::RG32_SINT: return VK_FORMAT_R32G32_SINT;
        case nrd::Format::RG32_SFLOAT: return VK_FORMAT_R32G32_SFLOAT;
        case nrd::Format::RGB32_UINT: return VK_FORMAT_R32G32B32_UINT;
        case nrd::Format::RGB32_SINT: return VK_FORMAT_R32G32B32_SINT;
        case nrd::Format::RGB32_SFLOAT: return VK_FORMAT_R32G32B32_SFLOAT;
        case nrd::Format::RGBA32_UINT: return VK_FORMAT_R32G32B32A32_UINT;
        case nrd::Format::RGBA32_SINT: return VK_FORMAT_R32G32B32A32_SINT;
        case nrd::Format::RGBA32_SFLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case nrd::Format::R10_G10_B10_A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        case nrd::Format::R10_G10_B10_A2_UINT: return VK_FORMAT_A2B10G10R10_UINT_PACK32;
        case nrd::Format::R11_G11_B10_UFLOAT: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
        case nrd::Format::R9_G9_B9_E5_UFLOAT: return VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
        default: return VK_FORMAT_UNDEFINED;
    }
}

nrd::Denoiser ToNrd(NrdIntegration::Denoiser denoiser) {
    switch (denoiser) {
        case NrdIntegration::Denoiser::RelaxDiffuse: return nrd::Denoiser::RELAX_DIFFUSE;
    }
    return nrd::Denoiser::MAX_NUM;
}

void CopyMatrix(const Math::Mat4& m, float (&out)[16]) { std::memcpy(out, m.m, sizeof(out)); }

}  // namespace

struct NrdIntegration::Impl {
    nrd::Instance* instance = nullptr;
    std::vector<nrd::Identifier> identifiers;
    std::vector<VkSampler> samplers;
    std::vector<VkDescriptorSetLayout> setLayouts;     // per NRD pipeline
    std::vector<VkPipelineLayout> pipelineLayouts;     // per NRD pipeline
    std::vector<VkPipeline> pipelines;                 // per NRD pipeline
    std::array<VkDescriptorPool, kFrameSlots> descriptorPools{};
    GpuBuffer constants;
    u32 constantStride = 0;  // aligned per-dispatch slice
    u32 constantRange = 0;   // NRD constantBufferMaxDataSize
    nrd::SPIRVBindingOffsets offsets{};
    Math::Mat4 prevView = Math::Mat4::Identity();
    Math::Mat4 prevViewToClip = Math::Mat4::Identity();
    bool havePrev = false;
    bool restartPending = true;
    bool valid = false;
};

NrdIntegration::NrdIntegration(VkPhysicalDevice physical, VkDevice device,
                               std::initializer_list<Denoiser> denoisers)
    : m_physical(physical), m_device(device), m_impl(std::make_unique<Impl>()) {
    Impl& im = *m_impl;
    std::vector<nrd::DenoiserDesc> descs;
    for (Denoiser d : denoisers) {
        const nrd::Identifier id = static_cast<nrd::Identifier>(descs.size());
        descs.push_back({id, ToNrd(d)});
        im.identifiers.push_back(id);
    }
    nrd::InstanceCreationDesc create{};
    create.denoisers = descs.data();
    create.denoisersNum = static_cast<u32>(descs.size());
    if (descs.empty() || nrd::CreateInstance(create, im.instance) != nrd::Result::SUCCESS) {
        LUMA_LOG_ERROR("Luminite", "NRD instance creation failed");
        im.instance = nullptr;
        return;
    }
    for (const nrd::DenoiserDesc& d : descs) {
        if (d.denoiser == nrd::Denoiser::RELAX_DIFFUSE) {
            const nrd::RelaxSettings settings{};
            nrd::SetDenoiserSettings(*im.instance, d.identifier, &settings);
        }
    }

    const nrd::InstanceDesc& desc = nrd::GetInstanceDesc(*im.instance);
    im.offsets = nrd::GetLibraryDesc().spirvBindingOffsets;

    for (u32 i = 0; i < desc.samplersNum; ++i) {
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        const bool linear = desc.samplers[i] == nrd::Sampler::LINEAR_CLAMP;
        si.magFilter = si.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 0.0f;
        VkSampler sampler = VK_NULL_HANDLE;
        if (vkCreateSampler(m_device, &si, nullptr, &sampler) != VK_SUCCESS) return;
        im.samplers.push_back(sampler);
    }

    for (u32 p = 0; p < desc.pipelinesNum; ++p) {
        const nrd::PipelineDesc& pd = desc.pipelines[p];
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        if (pd.hasConstantData) {
            bindings.push_back({im.offsets.constantBufferOffset + desc.constantBufferRegisterIndex,
                                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }
        for (u32 s = 0; s < desc.samplersNum; ++s) {
            bindings.push_back({im.offsets.samplerOffset + desc.samplersBaseRegisterIndex + s,
                                VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }
        for (u32 r = 0; r < pd.resourceRangesNum; ++r) {
            const nrd::ResourceRangeDesc& range = pd.resourceRanges[r];
            const bool storage = range.descriptorType == nrd::DescriptorType::STORAGE_TEXTURE;
            const u32 base = (storage ? im.offsets.storageTextureAndBufferOffset : im.offsets.textureOffset) +
                             range.baseRegisterIndex;
            for (u32 j = 0; j < range.descriptorsNum; ++j) {
                bindings.push_back({base + j,
                                    storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                    1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
            }
        }
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = static_cast<u32>(bindings.size());
        li.pBindings = bindings.data();
        VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
        if (vkCreateDescriptorSetLayout(m_device, &li, nullptr, &setLayout) != VK_SUCCESS) return;
        im.setLayouts.push_back(setLayout);

        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout(m_device, &pl, nullptr, &pipelineLayout) != VK_SUCCESS) return;
        im.pipelineLayouts.push_back(pipelineLayout);

        const nrd::ComputeShaderDesc& spirv = pd.computeShaderSPIRV;
        if (!spirv.bytecode || spirv.size == 0 || (spirv.size & 3u)) {
            LUMA_LOG_ERROR("Luminite", "NRD pipeline '{}' has no embedded SPIR-V", pd.shaderFileName);
            return;
        }
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = static_cast<usize>(spirv.size);
        mi.pCode = static_cast<const u32*>(spirv.bytecode);
        VkShaderModule module = VK_NULL_HANDLE;
        if (vkCreateShaderModule(m_device, &mi, nullptr, &module) != VK_SUCCESS) return;
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        ci.stage.module = module;
        ci.stage.pName = pd.shaderEntryPointName ? pd.shaderEntryPointName : "main";
        ci.layout = pipelineLayout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        const VkResult result = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline);
        vkDestroyShaderModule(m_device, module, nullptr);
        if (result != VK_SUCCESS) {
            LUMA_LOG_ERROR("Luminite", "NRD pipeline '{}' creation failed", pd.shaderFileName);
            return;
        }
        im.pipelines.push_back(pipeline);
    }

    // Descriptor pools: NRD's per-call maxima, one pool per frame slot.
    const nrd::DescriptorPoolDesc& dp = desc.descriptorPoolDesc;
    std::vector<VkDescriptorPoolSize> sizes;
    if (dp.constantBuffersMaxNum) sizes.push_back({VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, dp.constantBuffersMaxNum});
    if (dp.samplersMaxNum) sizes.push_back({VK_DESCRIPTOR_TYPE_SAMPLER, dp.samplersMaxNum});
    if (dp.texturesMaxNum) sizes.push_back({VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, dp.texturesMaxNum});
    if (dp.storageTexturesMaxNum) sizes.push_back({VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, dp.storageTexturesMaxNum});
    for (VkDescriptorPool& pool : im.descriptorPools) {
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets = std::max(dp.setsMaxNum, 1u);
        pi.poolSizeCount = static_cast<u32>(sizes.size());
        pi.pPoolSizes = sizes.data();
        if (vkCreateDescriptorPool(m_device, &pi, nullptr, &pool) != VK_SUCCESS) return;
    }

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_physical, &props);
    im.constantRange = std::max(desc.constantBufferMaxDataSize, 16u);
    im.constantStride = AlignUp(im.constantRange, static_cast<u32>(props.limits.minUniformBufferOffsetAlignment));
    im.constants = CreateBuffer(m_physical, m_device,
                                static_cast<VkDeviceSize>(im.constantStride) * kMaxDispatchesPerFrame * kFrameSlots,
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (!im.constants.mapped) return;
    im.valid = true;
}

NrdIntegration::~NrdIntegration() {
    Release();
    Impl& im = *m_impl;
    for (VkPipeline p : im.pipelines) vkDestroyPipeline(m_device, p, nullptr);
    for (VkPipelineLayout l : im.pipelineLayouts) vkDestroyPipelineLayout(m_device, l, nullptr);
    for (VkDescriptorSetLayout l : im.setLayouts) vkDestroyDescriptorSetLayout(m_device, l, nullptr);
    for (VkDescriptorPool p : im.descriptorPools) if (p) vkDestroyDescriptorPool(m_device, p, nullptr);
    for (VkSampler s : im.samplers) vkDestroySampler(m_device, s, nullptr);
    DestroyBuffer(m_device, im.constants);
    if (im.instance) nrd::DestroyInstance(*im.instance);
}

bool NrdIntegration::IsValid() const { return m_impl && m_impl->valid; }

bool NrdIntegration::CreateTexture(VkFormat format, u32 width, u32 height, OwnedTexture& out) {
    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(m_physical, format, &fp);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((fp.optimalTilingFeatures & need) != need) {
        LUMA_LOG_ERROR("Luminite", "NRD texture format {} lacks storage/sampled support", static_cast<int>(format));
        return false;
    }
    out.texture.format = format;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {width, height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (vkCreateImage(m_device, &ii, nullptr, &out.texture.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(m_device, out.texture.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = FindMemoryType(m_physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &ai, nullptr, &out.memory) != VK_SUCCESS) return false;
    if (vkBindImageMemory(m_device, out.texture.image, out.memory, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out.texture.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return vkCreateImageView(m_device, &vi, nullptr, &out.texture.view) == VK_SUCCESS;
}

void NrdIntegration::DestroyTexture(OwnedTexture& texture) {
    if (texture.texture.view) vkDestroyImageView(m_device, texture.texture.view, nullptr);
    if (texture.texture.image) vkDestroyImage(m_device, texture.texture.image, nullptr);
    if (texture.memory) vkFreeMemory(m_device, texture.memory, nullptr);
    texture = {};
}

void NrdIntegration::Release() {
    for (OwnedTexture& t : m_pool) DestroyTexture(t);
    m_pool.clear();
    DestroyTexture(m_diffuseOut);
    m_width = m_height = 0;
    m_needsLayoutInit = false;
}

bool NrdIntegration::Resize(u32 width, u32 height) {
    if (!IsValid() || width == 0 || height == 0 || width > 0xffffu || height > 0xffffu) return false;
    if (width == m_width && height == m_height && m_diffuseOut.texture.image) return true;
    Release();
    const nrd::InstanceDesc& desc = nrd::GetInstanceDesc(*m_impl->instance);
    const u32 poolSize = desc.permanentPoolSize + desc.transientPoolSize;
    m_pool.resize(poolSize);
    bool ok = CreateTexture(VK_FORMAT_R16G16B16A16_SFLOAT, width, height, m_diffuseOut);
    for (u32 i = 0; ok && i < poolSize; ++i) {
        const nrd::TextureDesc& td = i < desc.permanentPoolSize ? desc.permanentPool[i]
                                                                : desc.transientPool[i - desc.permanentPoolSize];
        const u32 factor = std::max<u32>(td.downsampleFactor, 1u);
        const VkFormat format = ToVkFormat(td.format);
        ok = format != VK_FORMAT_UNDEFINED &&
             CreateTexture(format, (width + factor - 1) / factor, (height + factor - 1) / factor, m_pool[i]);
    }
    if (!ok) {
        LUMA_LOG_ERROR("Luminite", "Could not allocate NRD resources ({}x{})", width, height);
        Release();
        return false;
    }
    m_width = width;
    m_height = height;
    m_needsLayoutInit = true;
    m_impl->restartPending = true;
    m_impl->havePrev = false;
    return true;
}

bool NrdIntegration::Denoise(VkCommandBuffer cmd, u32 frameSlot, const Frame& frame, const Inputs& inputs) {
    if (!IsValid() || !m_diffuseOut.texture.image || frameSlot >= kFrameSlots) return false;
    Impl& im = *m_impl;
    const nrd::InstanceDesc& desc = nrd::GetInstanceDesc(*im.instance);

    const Math::Mat4 viewToClip = NrdViewToClip(frame.projection);
    nrd::CommonSettings common{};
    CopyMatrix(viewToClip, common.viewToClipMatrix);
    CopyMatrix(im.havePrev ? im.prevViewToClip : viewToClip, common.viewToClipMatrixPrev);
    CopyMatrix(frame.view, common.worldToViewMatrix);
    CopyMatrix(im.havePrev ? im.prevView : frame.view, common.worldToViewMatrixPrev);
    common.motionVectorScale[0] = common.motionVectorScale[1] = common.motionVectorScale[2] = 1.0f;
    common.isMotionVectorInWorldSpace = true;
    common.resourceSize[0] = common.resourceSizePrev[0] = common.rectSize[0] = common.rectSizePrev[0] =
        static_cast<u16>(m_width);
    common.resourceSize[1] = common.resourceSizePrev[1] = common.rectSize[1] = common.rectSizePrev[1] =
        static_cast<u16>(m_height);
    common.frameIndex = frame.frameIndex;
    common.denoisingRange = frame.denoisingRange;
    common.accumulationMode = im.restartPending ? nrd::AccumulationMode::CLEAR_AND_RESTART
                              : frame.resetHistory ? nrd::AccumulationMode::RESTART
                                                   : nrd::AccumulationMode::CONTINUE;
    if (nrd::SetCommonSettings(*im.instance, common) != nrd::Result::SUCCESS) {
        LUMA_LOG_ERROR("Luminite", "NRD rejected the frame settings");
        return false;
    }
    const nrd::DispatchDesc* dispatches = nullptr;
    u32 dispatchCount = 0;
    if (nrd::GetComputeDispatches(*im.instance, im.identifiers.data(), static_cast<u32>(im.identifiers.size()),
                                  dispatches, dispatchCount) != nrd::Result::SUCCESS) {
        LUMA_LOG_ERROR("Luminite", "NRD could not produce dispatches");
        return false;
    }
    if (dispatchCount > kMaxDispatchesPerFrame) {
        LUMA_LOG_ERROR("Luminite", "NRD needs {} dispatches, more than the {} budgeted", dispatchCount,
                       kMaxDispatchesPerFrame);
        return false;
    }

    // Resolve every resource first so an unsupported binding fails before any
    // command is recorded.
    const auto resolve = [&](const nrd::ResourceDesc& r) -> const Texture* {
        switch (r.type) {
            case nrd::ResourceType::PERMANENT_POOL:
                return r.indexInPool < desc.permanentPoolSize ? &m_pool[r.indexInPool].texture : nullptr;
            case nrd::ResourceType::TRANSIENT_POOL:
                return r.indexInPool < desc.transientPoolSize
                           ? &m_pool[desc.permanentPoolSize + r.indexInPool].texture : nullptr;
            case nrd::ResourceType::IN_MV: return &inputs.motion;
            case nrd::ResourceType::IN_NORMAL_ROUGHNESS: return &inputs.normalRoughness;
            case nrd::ResourceType::IN_VIEWZ: return &inputs.viewZ;
            case nrd::ResourceType::IN_DIFF_RADIANCE_HITDIST: return &inputs.diffuseRadianceHitDist;
            case nrd::ResourceType::OUT_DIFF_RADIANCE_HITDIST: return &m_diffuseOut.texture;
            default: return nullptr;
        }
    };
    for (u32 d = 0; d < dispatchCount; ++d) {
        for (u32 r = 0; r < dispatches[d].resourcesNum; ++r) {
            const Texture* t = resolve(dispatches[d].resources[r]);
            if (!t || !t->view) {
                LUMA_LOG_ERROR("Luminite", "NRD dispatch '{}' needs {} which is not provided", dispatches[d].name,
                               nrd::GetResourceTypeString(dispatches[d].resources[r].type));
                return false;
            }
        }
    }

    if (vkResetDescriptorPool(m_device, im.descriptorPools[frameSlot], 0) != VK_SUCCESS) return false;

    if (m_needsLayoutInit) {
        std::vector<VkImageMemoryBarrier> init;
        const auto add = [&](VkImage image) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = image;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            init.push_back(b);
        };
        for (const OwnedTexture& t : m_pool) add(t.texture.image);
        add(m_diffuseOut.texture.image);
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, static_cast<u32>(init.size()), init.data());
        m_needsLayoutInit = false;
    }

    auto* constantBase = static_cast<u8*>(im.constants.mapped);
    const u32 slotBase = frameSlot * kMaxDispatchesPerFrame * im.constantStride;
    u32 lastConstantOffset = slotBase;
    std::vector<VkDescriptorImageInfo> images;
    std::vector<VkWriteDescriptorSet> writes;
    for (u32 d = 0; d < dispatchCount; ++d) {
        const nrd::DispatchDesc& dispatch = dispatches[d];
        const nrd::PipelineDesc& pd = desc.pipelines[dispatch.pipelineIndex];

        // Each dispatch reads what earlier ones (and the caller) wrote.
        VkMemoryBarrier hazard{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        hazard.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        hazard.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1,
                             &hazard, 0, nullptr, 0, nullptr);

        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = im.descriptorPools[frameSlot];
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &im.setLayouts[dispatch.pipelineIndex];
        VkDescriptorSet set = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets(m_device, &ai, &set) != VK_SUCCESS) {
            LUMA_LOG_ERROR("Luminite", "NRD descriptor pool exhausted at dispatch '{}'", dispatch.name);
            return false;
        }

        u32 constantOffset = lastConstantOffset;
        if (dispatch.constantBufferDataSize > 0) {
            constantOffset = slotBase + d * im.constantStride;
            std::memcpy(constantBase + constantOffset, dispatch.constantBufferData,
                        std::min(dispatch.constantBufferDataSize, im.constantRange));
            lastConstantOffset = constantOffset;
        }

        images.clear();
        writes.clear();
        images.reserve(desc.samplersNum + dispatch.resourcesNum);
        VkDescriptorBufferInfo cb{im.constants.buffer, 0, im.constantRange};
        if (pd.hasConstantData) {
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = set;
            w.dstBinding = im.offsets.constantBufferOffset + desc.constantBufferRegisterIndex;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            w.pBufferInfo = &cb;
            writes.push_back(w);
        }
        for (u32 s = 0; s < desc.samplersNum; ++s) {
            images.push_back({im.samplers[s], VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED});
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = set;
            w.dstBinding = im.offsets.samplerOffset + desc.samplersBaseRegisterIndex + s;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
            w.pImageInfo = &images.back();
            writes.push_back(w);
        }
        u32 n = 0;
        for (u32 r = 0; r < pd.resourceRangesNum; ++r) {
            const nrd::ResourceRangeDesc& range = pd.resourceRanges[r];
            const bool storage = range.descriptorType == nrd::DescriptorType::STORAGE_TEXTURE;
            const u32 base = (storage ? im.offsets.storageTextureAndBufferOffset : im.offsets.textureOffset) +
                             range.baseRegisterIndex;
            for (u32 j = 0; j < range.descriptorsNum; ++j, ++n) {
                const Texture* t = resolve(dispatch.resources[n]);
                images.push_back({VK_NULL_HANDLE, t->view, VK_IMAGE_LAYOUT_GENERAL});
                VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w.dstSet = set;
                w.dstBinding = base + j;
                w.descriptorCount = 1;
                w.descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                w.pImageInfo = &images.back();
                writes.push_back(w);
            }
        }
        vkUpdateDescriptorSets(m_device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, im.pipelines[dispatch.pipelineIndex]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, im.pipelineLayouts[dispatch.pipelineIndex], 0,
                                1, &set, pd.hasConstantData ? 1u : 0u, &constantOffset);
        vkCmdDispatch(cmd, dispatch.gridWidth, dispatch.gridHeight, 1);
    }

    im.prevView = frame.view;
    im.prevViewToClip = viewToClip;
    im.havePrev = true;
    im.restartPending = false;
    return true;
}

#else  // !LUMA_WITH_NRD

// Built without the NRD SDK (LUMA_ENABLE_RT_SDKS=OFF): the executor reports
// itself invalid, so the renderer keeps hardware GI on the DDGI cache alone.
struct NrdIntegration::Impl {};

NrdIntegration::NrdIntegration(VkPhysicalDevice physical, VkDevice device, std::initializer_list<Denoiser>)
    : m_physical(physical), m_device(device) {
    LUMA_LOG_WARN("Luminite", "Built without NVIDIA NRD; per-pixel RT denoising is unavailable");
}
NrdIntegration::~NrdIntegration() = default;
bool NrdIntegration::IsValid() const { return false; }
bool NrdIntegration::Resize(u32, u32) { return false; }
void NrdIntegration::Release() {}
bool NrdIntegration::Denoise(VkCommandBuffer, u32, const Frame&, const Inputs&) { return false; }

#endif  // LUMA_WITH_NRD

}  // namespace Luma::Rendering

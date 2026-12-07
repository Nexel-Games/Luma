#include "Vulkan/Waterscape/VulkanShallowWater.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Luma/Core/Log.h"
#include "Vulkan/VulkanShader.h"

namespace Luma::Rendering {
namespace {

constexpr f32 kGravity = 9.81f;
constexpr f32 kCourant = 0.3f;     // as ShallowWaterSolver::kCourant
constexpr f32 kMaxSpeed = 25.0f;   // m/s safety clamp
constexpr f32 kFoamDecay = 0.9f;   // 1/s: white water clears within a few seconds

struct StepPush {
    f32 grid[4];    // nx, nz, cell size, dt
    f32 origin[4];  // origin xz, gravity, Manning n
    f32 misc[4];    // max speed, foam amount, foam decay, RK stage
    u32 flags[4];   // base buffer, open edges, source count, mover count
    f32 guide[4];   // match-spline rate (1/s), remove-outside rate (1/s), guide present, -
};
static_assert(sizeof(StepPush) == 80);

struct SourcesGpu {
    f32 sources[48][4];  // 3 vec4 per source
    f32 movers[32][4];
};

// ShallowWaterDraw.glsl SwFrame (std140).
struct FrameGpu {
    Math::Mat4 viewProj;
    Math::Mat4 invViewProj;
    f32 camPos[4];
    f32 grid[4];
    f32 origin[4];
    f32 foam[4];
    f32 shallowColor[4];
    f32 deepColor[4];
    f32 absorptionIOR[4];
    f32 scatteringRoughness[4];
    f32 misc[4];
    f32 contact[4];
};
static_assert(sizeof(FrameGpu) == 128 + 10 * 16);

void Put(f32* dst, const Math::Vec4& v) {
    dst[0] = v.x; dst[1] = v.y; dst[2] = v.z; dst[3] = v.w;
}

VkShaderModule Load(VkDevice device, const std::string& path) {
    VkShaderModule module = LoadShaderModule(device, path);
    if (!module) LUMA_LOG_ERROR("VulkanShallowWater", "Failed to load {}", path);
    return module;
}

void MemoryBarrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkPipelineStageFlags dst, VkAccessFlags srcAccess,
                   VkAccessFlags dstAccess) {
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = srcAccess;
    mb.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &mb, 0, nullptr, 0, nullptr);
}

}  // namespace

VulkanShallowWater::VulkanShallowWater(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                                       VkDescriptorSetLayout lightingSetLayout, VkFormat colorFormat,
                                       VkFormat depthFormat, u32 frameSlots)
    : m_physical(physical), m_device(device), m_slots(std::clamp(frameSlots, 1u, kMaxSlots)) {
    if (!CreatePipelines(shaderDir, lightingSetLayout, colorFormat, depthFormat)) return;
    constexpr u32 kSets = kMaxRegions * kMaxSlots;
    std::array<VkDescriptorPoolSize, 3> sizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kSets * 7},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kSets * 2},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSets * 2},
    }};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = kSets * 2;
    pi.poolSizeCount = static_cast<u32>(sizes.size());
    pi.pPoolSizes = sizes.data();
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_pool) != VK_SUCCESS) return;
    for (Region& r : m_regions)
        for (u32 s = 0; s < m_slots; ++s) {
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = m_pool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &m_computeSetLayout;
            if (vkAllocateDescriptorSets(m_device, &ai, &r.computeSets[s]) != VK_SUCCESS) return;
            ai.pSetLayouts = &m_drawSetLayout;
            if (vkAllocateDescriptorSets(m_device, &ai, &r.drawSets[s]) != VK_SUCCESS) return;
        }
    m_valid = true;
    LUMA_LOG_INFO("VulkanShallowWater", "GPU shallow-water solver ready ({} regions)", kMaxRegions);
}

VulkanShallowWater::~VulkanShallowWater() {
    for (Region& r : m_regions) Release(r);
    for (VkPipeline p : {m_stepPipeline, m_drawPipeline})
        if (p) vkDestroyPipeline(m_device, p, nullptr);
    if (m_computeLayout) vkDestroyPipelineLayout(m_device, m_computeLayout, nullptr);
    if (m_drawLayout) vkDestroyPipelineLayout(m_device, m_drawLayout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(m_device, m_pool, nullptr);
    if (m_computeSetLayout) vkDestroyDescriptorSetLayout(m_device, m_computeSetLayout, nullptr);
    if (m_drawSetLayout) vkDestroyDescriptorSetLayout(m_device, m_drawSetLayout, nullptr);
}

bool VulkanShallowWater::CreatePipelines(const std::string& shaderDir, VkDescriptorSetLayout lightingSetLayout,
                                         VkFormat colorFormat, VkFormat depthFormat) {
    constexpr VkShaderStageFlags kC = VK_SHADER_STAGE_COMPUTE_BIT;
    std::array<VkDescriptorSetLayoutBinding, 5> cb{{
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kC, nullptr},  // state A
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kC, nullptr},  // bed
        {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kC, nullptr},  // sources + movers
        {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kC, nullptr},  // state B
        {4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kC, nullptr},  // spline guide
    }};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = static_cast<u32>(cb.size());
    dl.pBindings = cb.data();
    if (vkCreateDescriptorSetLayout(m_device, &dl, nullptr, &m_computeSetLayout) != VK_SUCCESS) return false;
    constexpr VkShaderStageFlags kVF = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    std::array<VkDescriptorSetLayoutBinding, 6> db{{
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kVF, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kVF, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kVF, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, kVF, nullptr},
    }};
    dl.bindingCount = static_cast<u32>(db.size());
    dl.pBindings = db.data();
    if (vkCreateDescriptorSetLayout(m_device, &dl, nullptr, &m_drawSetLayout) != VK_SUCCESS) return false;

    VkPushConstantRange push{kC, 0, sizeof(StepPush)};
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

    {
        VkShaderModule module = Load(m_device, shaderDir + "/waterscape/ShallowWaterStep.comp.spv");
        if (!module) return false;
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT,
                    module, "main", nullptr};
        ci.layout = m_computeLayout;
        const VkResult r = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &m_stepPipeline);
        vkDestroyShaderModule(m_device, module, nullptr);
        if (r != VK_SUCCESS) return false;
    }

    VkShaderModule vert = Load(m_device, shaderDir + "/waterscape/ShallowWater.vert.spv");
    VkShaderModule frag = Load(m_device, shaderDir + "/waterscape/ShallowWater.frag.spv");
    if (!vert || !frag) {
        if (vert) vkDestroyShaderModule(m_device, vert, nullptr);
        if (frag) vkDestroyShaderModule(m_device, frag, nullptr);
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr}};
    VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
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

void VulkanShallowWater::Release(Region& r) {
    for (GpuBuffer* b : {&r.stateA, &r.stateB, &r.bed, &r.guide})
        if (b->buffer) DestroyBuffer(m_device, *b);
    for (u32 s = 0; s < kMaxSlots; ++s)
        for (GpuBuffer* b : {&r.staging[s], &r.readback[s], &r.sourcesUbo[s], &r.frameUbo[s]})
            if (b->buffer) DestroyBuffer(m_device, *b);
    r.allocated = false;
    r.nx = r.nz = 0;
}

bool VulkanShallowWater::Allocate(Region& r, u32 nx, u32 nz) {
    // Rare (a region appears or is resized): make sure no frame still uses
    // the old buffers or this region's descriptor sets.
    vkDeviceWaitIdle(m_device);
    Release(r);
    const VkDeviceSize cells = static_cast<VkDeviceSize>(nx) * nz;
    constexpr VkMemoryPropertyFlags kHost = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    constexpr VkBufferUsageFlags kState =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    r.stateA = CreateBuffer(m_physical, m_device, cells * 16, kState, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    r.stateB = CreateBuffer(m_physical, m_device, cells * 16, kState, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    r.bed = CreateBuffer(m_physical, m_device, cells * 4, kState, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    r.guide = CreateBuffer(m_physical, m_device, cells * 8, kState, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    if (!r.stateA.buffer || !r.stateB.buffer || !r.bed.buffer || !r.guide.buffer) return false;
    for (u32 s = 0; s < m_slots; ++s) {
        // state (16) + bed (4) + guide (8) bytes per cell
        r.staging[s] = CreateBuffer(m_physical, m_device, cells * 28, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, kHost, true);
        r.readback[s] = CreateBuffer(m_physical, m_device, cells * 16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHost, true);
        r.sourcesUbo[s] = CreateBuffer(m_physical, m_device, sizeof(SourcesGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kHost, true);
        r.frameUbo[s] = CreateBuffer(m_physical, m_device, sizeof(FrameGpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kHost, true);
        if (!r.staging[s].mapped || !r.readback[s].mapped || !r.sourcesUbo[s].mapped || !r.frameUbo[s].mapped)
            return false;
        r.readbackPending[s] = false;

        const VkDescriptorBufferInfo a{r.stateA.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo b{r.stateB.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo z{r.bed.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo guide{r.guide.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo src{r.sourcesUbo[s].buffer, 0, sizeof(SourcesGpu)};
        const VkDescriptorBufferInfo ubo{r.frameUbo[s].buffer, 0, sizeof(FrameGpu)};
        std::array<VkWriteDescriptorSet, 9> w{};
        auto set = [&](VkWriteDescriptorSet& x, VkDescriptorSet ds, u32 binding, VkDescriptorType type,
                       const VkDescriptorBufferInfo* info) {
            x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            x.dstSet = ds; x.dstBinding = binding; x.descriptorType = type; x.descriptorCount = 1; x.pBufferInfo = info;
        };
        constexpr VkDescriptorType kSsbo = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        set(w[0], r.computeSets[s], 0, kSsbo, &a);
        set(w[1], r.computeSets[s], 1, kSsbo, &z);
        set(w[2], r.computeSets[s], 2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &src);
        set(w[3], r.computeSets[s], 3, kSsbo, &b);
        set(w[4], r.drawSets[s], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &ubo);
        set(w[5], r.drawSets[s], 1, kSsbo, &a);
        set(w[6], r.drawSets[s], 2, kSsbo, &z);
        set(w[7], r.drawSets[s], 5, kSsbo, &b);
        set(w[8], r.computeSets[s], 4, kSsbo, &guide);
        vkUpdateDescriptorSets(m_device, static_cast<u32>(w.size()), w.data(), 0, nullptr);
    }
    r.nx = nx;
    r.nz = nz;
    r.allocated = true;
    r.resetKey = 0;  // forces the initial upload
    r.bedKey = 0;
    r.hostValid = false;
    r.host.clear();
    return true;
}

VulkanShallowWater::Region* VulkanShallowWater::Acquire(const ShallowWaterView& view) {
    Region* region = nullptr;
    for (Region& r : m_regions)
        if (r.used && r.identity == view.identity) region = &r;
    if (!region) {
        // A free slot, or the one unseen for longest (stale after a few frames).
        for (Region& r : m_regions)
            if (!r.used || m_frame - r.lastSeenFrame > 2 * kMaxSlots + 2) {
                if (!region || r.lastSeenFrame < region->lastSeenFrame) region = &r;
            }
        if (!region) return nullptr;
        region->used = true;
        region->identity = view.identity;
        region->lastTime = -1.0f;
        region->resetKey = 0;
        region->hostValid = false;
        for (bool& p : region->readbackPending) p = false;
    }
    if (!region->allocated || region->nx != view.nx || region->nz != view.nz) {
        if (!Allocate(*region, view.nx, view.nz)) {
            LUMA_LOG_ERROR("VulkanShallowWater", "Shallow-water buffers ({}x{}) could not be allocated", view.nx, view.nz);
            Release(*region);
            region->used = false;
            return nullptr;
        }
    }
    region->lastSeenFrame = m_frame;
    return region;
}

void VulkanShallowWater::Simulate(VkCommandBuffer cmd, u32 frameSlot, const ShallowWaterView* views, u32 count) {
    if (!m_valid) return;
    ++m_frame;
    const u32 slot = frameSlot % m_slots;
    constexpr VkPipelineStageFlags kCompute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr VkPipelineStageFlags kDraw = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    for (u32 v = 0; v < count; ++v) {
        const ShallowWaterView& view = views[v];
        if (view.nx < 2 || view.nz < 2 || !view.initialState || !view.bed) continue;
        Region* r = Acquire(view);
        if (!r) continue;
        const usize cells = static_cast<usize>(view.nx) * view.nz;

        // This slot's previous read-back has landed (its fence was waited).
        if (r->readbackPending[slot]) {
            r->host.resize(cells);
            std::memcpy(r->host.data(), r->readback[slot].mapped, cells * 16);
            r->hostResetKey = r->readbackResetKey[slot];
            r->hostValid = true;
            r->readbackPending[slot] = false;
        }

        // The previous frame's draw read the state: finish before writing it.
        MemoryBarrier(cmd, kDraw | kCompute | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT | kCompute,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        const bool reset = r->resetKey != view.resetKey;
        const bool newBed = reset || r->bedKey != view.bedKey;
        if (reset || newBed) {
            auto* staging = static_cast<u8*>(r->staging[slot].mapped);
            std::memcpy(staging + cells * 16, view.bed, cells * 4);
            VkBufferCopy bedCopy{cells * 16, 0, cells * 4};
            vkCmdCopyBuffer(cmd, r->staging[slot].buffer, r->bed.buffer, 1, &bedCopy);
            // Spline guide (target surface, outside flag); none = no target.
            auto* guide = reinterpret_cast<f32*>(staging + cells * 20);
            for (usize c = 0; c < cells; ++c) {
                guide[2 * c] = view.guide ? view.guide[c].x : -1e30f;
                guide[2 * c + 1] = view.guide ? view.guide[c].y : 0.0f;
            }
            VkBufferCopy guideCopy{cells * 20, 0, cells * 8};
            vkCmdCopyBuffer(cmd, r->staging[slot].buffer, r->guide.buffer, 1, &guideCopy);
            if (reset) {
                std::memcpy(staging, view.initialState, cells * 16);
                VkBufferCopy stateCopy{0, 0, cells * 16};
                vkCmdCopyBuffer(cmd, r->staging[slot].buffer, r->stateA.buffer, 1, &stateCopy);
                r->current = 0;
                r->lastTime = view.time;
                r->resetKey = view.resetKey;
            }
            r->bedKey = view.bedKey;
            MemoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, kCompute | kDraw | VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                                                            VK_ACCESS_TRANSFER_READ_BIT);
        }

        // Substeps: CFL from the (read-back) wave speed with a margin.
        const f32 dt = r->lastTime < 0.0f ? 0.0f : std::clamp(view.time - r->lastTime, 0.0f, 0.1f);
        r->lastTime = view.time;
        if (dt > 0.0f) {
            SourcesGpu sources{};
            const u32 sourceCount = std::min(view.sourceCount, ShallowWaterView::kMaxSources);
            for (u32 i = 0; i < sourceCount; ++i) {
                Put(sources.sources[3 * i], view.sources[i].centreHalf);
                Put(sources.sources[3 * i + 1], view.sources[i].flow);
                Put(sources.sources[3 * i + 2], view.sources[i].axisCount);
            }
            const u32 moverCount = std::min(view.moverCount, ShallowWaterView::kMaxMovers);
            for (u32 i = 0; i < moverCount; ++i) {
                Put(sources.movers[2 * i], view.movers[i].positionRadius);
                Put(sources.movers[2 * i + 1], view.movers[i].velocityImmersion);
            }
            std::memcpy(r->sourcesUbo[slot].mapped, &sources, sizeof(sources));

            const f32 speed = std::max(view.maxWaveSpeed * 1.3f + 0.5f, 1.0f);
            const f32 maxStep = kCourant * view.cellSize / speed;
            const u32 steps = std::clamp(static_cast<u32>(std::ceil(dt / maxStep)), 1u, kMaxSubsteps);
            const f32 sub = std::min(dt / static_cast<f32>(steps), maxStep);  // slow motion past the cap
            StepPush push{};
            push.grid[0] = static_cast<f32>(view.nx);
            push.grid[1] = static_cast<f32>(view.nz);
            push.grid[2] = view.cellSize;
            push.grid[3] = sub;
            push.origin[0] = view.origin.x;
            push.origin[1] = view.origin.y;
            push.origin[2] = kGravity;
            push.origin[3] = std::max(view.manning, 0.0f);
            push.misc[0] = kMaxSpeed;
            push.misc[1] = std::max(view.foamAmount, 0.0f);
            push.misc[2] = kFoamDecay;
            push.flags[1] = view.openEdges;
            push.flags[2] = sourceCount;
            push.flags[3] = moverCount;
            push.guide[0] = std::max(view.matchSplineRate, 0.0f);
            push.guide[1] = std::max(view.removeOutsideRate, 0.0f);
            push.guide[2] = view.guide ? 1.0f : 0.0f;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_stepPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_computeLayout, 0, 1, &r->computeSets[slot],
                                    0, nullptr);
            // SSP-RK2: two stages per substep. Stage 0 writes U1 into the
            // other buffer; stage 1 writes the new state back into `current`.
            push.flags[0] = r->current;
            for (u32 s = 0; s < steps; ++s) {
                for (u32 stage = 0; stage < 2; ++stage) {
                    push.misc[3] = static_cast<f32>(stage);
                    vkCmdPushConstants(cmd, m_computeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
                    vkCmdDispatch(cmd, (view.nx + 7) / 8, (view.nz + 7) / 8, 1);
                    MemoryBarrier(cmd, kCompute, kCompute, VK_ACCESS_SHADER_WRITE_BIT,
                                  VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
                }
            }
        }

        // Read-back of the latest state; the draw reads the state after it.
        MemoryBarrier(cmd, kCompute | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT | kDraw,
                      VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT);
        VkBufferCopy back{0, 0, cells * 16};
        vkCmdCopyBuffer(cmd, r->current == 0 ? r->stateA.buffer : r->stateB.buffer, r->readback[slot].buffer, 1, &back);
        MemoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_ACCESS_HOST_READ_BIT);
        r->readbackPending[slot] = true;
        r->readbackResetKey[slot] = r->resetKey;
    }
    // Regions not in this frame's views stop being used after a while.
    for (Region& r : m_regions)
        if (r.used && m_frame - r.lastSeenFrame > 2 * kMaxSlots + 2) r.used = false;
}

void VulkanShallowWater::Draw(VkCommandBuffer cmd, u32 frameSlot, const ShallowWaterView* views, u32 count,
                              const Math::Mat4& viewProj, const Math::Vec3& cameraPos, VkDescriptorSet lightingSet,
                              VkImageView sceneColor, VkImageView sceneDepth, VkSampler sceneSampler) {
    if (!m_valid || !sceneColor || !sceneDepth) return;
    const u32 slot = frameSlot % m_slots;
    bool bound = false;
    for (u32 v = 0; v < count; ++v) {
        const ShallowWaterView& view = views[v];
        Region* r = nullptr;
        for (Region& c : m_regions)
            if (c.used && c.allocated && c.identity == view.identity && c.lastSeenFrame == m_frame) r = &c;
        if (!r || r->resetKey != view.resetKey) continue;

        const VkDescriptorImageInfo color{sceneSampler, sceneColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo depth{sceneSampler, sceneDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[2]{};
        for (u32 i = 0; i < 2; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = r->drawSets[slot];
            w[i].dstBinding = 3 + i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[i].pImageInfo = i == 0 ? &color : &depth;
        }
        vkUpdateDescriptorSets(m_device, 2, w, 0, nullptr);

        FrameGpu frame{};
        frame.viewProj = viewProj;
        frame.invViewProj = Math::Inverse(viewProj);
        frame.camPos[0] = cameraPos.x; frame.camPos[1] = cameraPos.y; frame.camPos[2] = cameraPos.z;
        frame.camPos[3] = view.time;
        frame.grid[0] = static_cast<f32>(view.nx);
        frame.grid[1] = static_cast<f32>(view.nz);
        frame.grid[2] = view.cellSize;
        frame.grid[3] = static_cast<f32>(r->current);
        frame.origin[0] = view.origin.x;
        frame.origin[1] = view.origin.y;
        frame.origin[2] = std::max(view.foamAmount, 0.0f);
        frame.origin[3] = view.reflectionIntensity;
        frame.foam[0] = view.foamColor.x; frame.foam[1] = view.foamColor.y; frame.foam[2] = view.foamColor.z;
        Put(frame.shallowColor, view.optics.shallowColor);
        Put(frame.deepColor, view.optics.deepColor);
        Put(frame.absorptionIOR, view.optics.absorptionIOR);
        Put(frame.scatteringRoughness, view.optics.scatteringRoughness);
        Put(frame.misc, view.optics.misc);
        frame.contact[0] = std::max(view.contactFoamWidth, 0.0f);
        frame.contact[1] = std::max(view.contactFoamStrength, 0.0f);
        std::memcpy(r->frameUbo[slot].mapped, &frame, sizeof(frame));

        if (!bound) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_drawPipeline);
            bound = true;
        }
        const VkDescriptorSet sets[2] = {r->drawSets[slot], lightingSet};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_drawLayout, 0, 2, sets, 0, nullptr);
        vkCmdDraw(cmd, 6u * (view.nx - 1) * (view.nz - 1), 1, 0, 0);
    }
}

bool VulkanShallowWater::ReadBack(u64 identity, std::vector<Math::Vec4>& state, u64& resetKey) const {
    for (const Region& r : m_regions) {
        if (!r.used || r.identity != identity || !r.hostValid) continue;
        state = r.host;
        resetKey = r.hostResetKey;
        return true;
    }
    return false;
}

}  // namespace Luma::Rendering

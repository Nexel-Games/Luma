#include "Vulkan/LumeX/GpuParticleSim.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>

#include "Luma/Core/Log.h"

namespace Luma {
namespace {

// GpuParticle is 5 * vec4 = 80 bytes, matching ParticleCommon.glsl and the
// renderer's GpuParticleCpu. Keep in sync with both.
constexpr VkDeviceSize kParticleSize = 80;
constexpr u32 kGroupSize = 64u;

inline u32 Groups(u32 n) { return (n + kGroupSize - 1u) / kGroupSize; }

// Push-constant blocks (std430: each vec4 is 16-byte aligned; all-vec4 blocks
// need no padding). Field order mirrors each shader's push_constant block.
struct InitPush {
    u32 capacity;
};
struct SpawnPush {
    float emitterOriginRadius[4];
    float initialVelSpread[4];
    float color[4];
    float lifeSize[4];
};
struct UpdatePush {
    float gravityDrag[4];
    float vortexCurl[4];
    float wind[4];
};
struct CollisionPush {
    float planeNormalD[4];
    float response[4];
};
struct ToRenderPush {
    float emissiveMatEntry[4];
    float baseColor[4];
    float flipbook[4];
};

std::vector<char> ReadFileBinary(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const std::streamsize size = in.tellg();
    if (size <= 0) return {};
    std::vector<char> data(static_cast<usize>(size));
    in.seekg(0);
    in.read(data.data(), size);
    return data;
}

VkDescriptorSetLayout MakeStorageLayout(VkDevice device, u32 bindingCount) {
    std::array<VkDescriptorSetLayoutBinding, 8> bindings{};
    for (u32 i = 0; i < bindingCount; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = bindingCount;
    info.pBindings = bindings.data();
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    vkCreateDescriptorSetLayout(device, &info, nullptr, &layout);
    return layout;
}

VkPipelineLayout MakePipeLayout(VkDevice device, VkDescriptorSetLayout set, u32 pushSize) {
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, pushSize};
    VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    info.setLayoutCount = 1;
    info.pSetLayouts = &set;
    info.pushConstantRangeCount = pushSize > 0 ? 1u : 0u;
    info.pPushConstantRanges = pushSize > 0 ? &range : nullptr;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    vkCreatePipelineLayout(device, &info, nullptr, &layout);
    return layout;
}

}  // namespace

GpuParticleSim::~GpuParticleSim() { Shutdown(); }

bool GpuParticleSim::Initialize(VkPhysicalDevice physical, VkDevice device,
                                const std::string& shaderDir) {
    m_physical = physical;
    m_device = device;

    // Descriptor-set layouts by binding shape.
    m_setLayouts[LayoutP] = MakeStorageLayout(device, 1);
    m_setLayouts[LayoutPDC] = MakeStorageLayout(device, 3);
    m_setLayouts[LayoutCompact] = MakeStorageLayout(device, 5);
    m_setLayouts[LayoutToRender] = MakeStorageLayout(device, 4);
    for (VkDescriptorSetLayout l : m_setLayouts)
        if (l == VK_NULL_HANDLE) { Shutdown(); return false; }

    // Descriptor pool: kMaxDomains domains * 4 sets, up to 5 storage buffers each.
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kMaxDomains * 16u};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = kMaxDomains * 4u;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &m_pool) != VK_SUCCESS) {
        Shutdown();
        return false;
    }

    if (!CreateLayoutsAndPipelines(shaderDir)) {
        Shutdown();
        return false;
    }

    // Shared identity alive-index buffer [0, 1, 2, ...] for dense render draws.
    m_identity = CreateBuffer(
        m_physical, m_device, sizeof(u32) * kMaxCapacityPerDomain,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    if (m_identity.mapped != nullptr) {
        auto* ids = static_cast<u32*>(m_identity.mapped);
        for (u32 i = 0; i < kMaxCapacityPerDomain; ++i) ids[i] = i;
    }

    m_ready = true;
    LUMA_LOG_INFO("GpuParticleSim", "GPU particle simulation ready");
    return true;
}

bool GpuParticleSim::CreateLayoutsAndPipelines(const std::string& shaderDir) {
    m_pipeLayouts[PipeInit] = MakePipeLayout(m_device, m_setLayouts[LayoutPDC], sizeof(InitPush));
    m_pipeLayouts[PipeSpawn] = MakePipeLayout(m_device, m_setLayouts[LayoutPDC], sizeof(SpawnPush));
    m_pipeLayouts[PipeUpdate] = MakePipeLayout(m_device, m_setLayouts[LayoutP], sizeof(UpdatePush));
    m_pipeLayouts[PipeCollision] =
        MakePipeLayout(m_device, m_setLayouts[LayoutP], sizeof(CollisionPush));
    m_pipeLayouts[PipeCompact] = MakePipeLayout(m_device, m_setLayouts[LayoutCompact], 0);
    m_pipeLayouts[PipeToRender] =
        MakePipeLayout(m_device, m_setLayouts[LayoutToRender], sizeof(ToRenderPush));
    for (VkPipelineLayout l : m_pipeLayouts)
        if (l == VK_NULL_HANDLE) return false;

    const std::string dir = shaderDir + "/lumex/";
    m_pipelines[PipeInit] = LoadComputePipeline(dir + "ParticleInit.comp.spv", m_pipeLayouts[PipeInit]);
    m_pipelines[PipeSpawn] = LoadComputePipeline(dir + "ParticleSpawn.comp.spv", m_pipeLayouts[PipeSpawn]);
    m_pipelines[PipeUpdate] = LoadComputePipeline(dir + "ParticleUpdate.comp.spv", m_pipeLayouts[PipeUpdate]);
    m_pipelines[PipeCollision] =
        LoadComputePipeline(dir + "ParticleCollision.comp.spv", m_pipeLayouts[PipeCollision]);
    m_pipelines[PipeCompact] =
        LoadComputePipeline(dir + "ParticleCompact.comp.spv", m_pipeLayouts[PipeCompact]);
    m_pipelines[PipeToRender] =
        LoadComputePipeline(dir + "ParticleToRender.comp.spv", m_pipeLayouts[PipeToRender]);
    for (VkPipeline p : m_pipelines)
        if (p == VK_NULL_HANDLE) return false;
    return true;
}

VkPipeline GpuParticleSim::LoadComputePipeline(const std::string& spvPath, VkPipelineLayout layout) {
    const std::vector<char> code = ReadFileBinary(spvPath);
    if (code.empty() || (code.size() % 4u) != 0u) {
        LUMA_LOG_WARN("GpuParticleSim", "missing or invalid compute shader: {}", spvPath);
        return VK_NULL_HANDLE;
    }
    VkShaderModuleCreateInfo modInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    modInfo.codeSize = code.size();
    modInfo.pCode = reinterpret_cast<const u32*>(code.data());
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(m_device, &modInfo, nullptr, &module) != VK_SUCCESS) return VK_NULL_HANDLE;

    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = module;
    info.stage.pName = "main";
    info.layout = layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
    vkDestroyShaderModule(m_device, module, nullptr);
    return pipeline;
}

GpuParticleSim::Domain* GpuParticleSim::GetOrCreateDomain(const LumeXGpuEmitter& e) {
    if (auto it = m_domains.find(e.key); it != m_domains.end()) {
        // Capacity change requires a rebuild.
        if (it->second.capacity == e.capacity) return &it->second;
        DestroyDomain(it->second);
        m_domains.erase(it);
    }
    if (m_domains.size() >= kMaxDomains) return nullptr;

    Domain d;
    d.capacity = std::max(64u, e.capacity);
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const VkMemoryPropertyFlags local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    d.particles = CreateBuffer(m_physical, m_device, kParticleSize * d.capacity, storage, local, false);
    d.deadList = CreateBuffer(m_physical, m_device, sizeof(u32) * d.capacity, storage, local, false);
    d.aliveOut = CreateBuffer(m_physical, m_device, sizeof(u32) * d.capacity, storage, local, false);
    d.counters = CreateBuffer(m_physical, m_device, sizeof(u32) * 4, storage, local, false);
    d.drawCmd = CreateBuffer(m_physical, m_device, sizeof(u32) * 4,
                             storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, local, false);
    d.renderBuffer =
        CreateBuffer(m_physical, m_device, kParticleSize * d.capacity, storage, local, false);
    if (d.particles.buffer == VK_NULL_HANDLE || d.renderBuffer.buffer == VK_NULL_HANDLE) {
        DestroyDomain(d);
        return nullptr;
    }

    // Allocate the four descriptor sets.
    std::array<VkDescriptorSetLayout, 4> layouts = {
        m_setLayouts[LayoutPDC], m_setLayouts[LayoutP], m_setLayouts[LayoutCompact],
        m_setLayouts[LayoutToRender]};
    std::array<VkDescriptorSet, 4> sets{};
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = m_pool;
    alloc.descriptorSetCount = 4;
    alloc.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(m_device, &alloc, sets.data()) != VK_SUCCESS) {
        DestroyDomain(d);
        return nullptr;
    }
    d.setPDC = sets[0];
    d.setP = sets[1];
    d.setCompact = sets[2];
    d.setToRender = sets[3];

    auto info = [](const GpuBuffer& b) {
        return VkDescriptorBufferInfo{b.buffer, 0, VK_WHOLE_SIZE};
    };
    const VkDescriptorBufferInfo iParticles = info(d.particles);
    const VkDescriptorBufferInfo iDead = info(d.deadList);
    const VkDescriptorBufferInfo iAlive = info(d.aliveOut);
    const VkDescriptorBufferInfo iCounters = info(d.counters);
    const VkDescriptorBufferInfo iDraw = info(d.drawCmd);
    const VkDescriptorBufferInfo iRender = info(d.renderBuffer);

    auto write = [&](VkDescriptorSet set, u32 binding, const VkDescriptorBufferInfo& bi) {
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(m_device, 1, &w, 0, nullptr);
    };
    // PDC (init/spawn): particles, deadList, counters.
    write(d.setPDC, 0, iParticles);
    write(d.setPDC, 1, iDead);
    write(d.setPDC, 2, iCounters);
    // P (update/collision): particles.
    write(d.setP, 0, iParticles);
    // Compact: particles, aliveOut, deadList, counters, drawCmd.
    write(d.setCompact, 0, iParticles);
    write(d.setCompact, 1, iAlive);
    write(d.setCompact, 2, iDead);
    write(d.setCompact, 3, iCounters);
    write(d.setCompact, 4, iDraw);
    // ToRender: particles, aliveOut, renderBuffer, counters.
    write(d.setToRender, 0, iParticles);
    write(d.setToRender, 1, iAlive);
    write(d.setToRender, 2, iRender);
    write(d.setToRender, 3, iCounters);

    auto [it, ok] = m_domains.emplace(e.key, std::move(d));
    return ok ? &it->second : nullptr;
}

void GpuParticleSim::BarrierCompute(VkCommandBuffer cmd) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
}

void GpuParticleSim::BarrierToDraw(VkCommandBuffer cmd) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    vkCmdPipelineBarrier(
        cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, 0, 1, &b, 0,
        nullptr, 0, nullptr);
}

void GpuParticleSim::Simulate(VkCommandBuffer cmd, const LumeXGpuEmitter* emitters, u32 count,
                              f32 dt) {
    m_drawItems.clear();
    if (!m_ready || emitters == nullptr || count == 0) return;
    ++m_frameCounter;

    for (u32 i = 0; i < count; ++i) {
        const LumeXGpuEmitter& e = emitters[i];
        if (e.key == 0) continue;
        Domain* dp = GetOrCreateDomain(e);
        if (dp == nullptr) continue;
        Domain& d = *dp;
        d.lastUsedFrame = m_frameCounter;
        const u32 cap = d.capacity;

        // --- Init (first use or explicit reset) ---
        if (!d.initialized || e.reset) {
            InitPush ip{cap};
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeInit]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeInit], 0, 1,
                                    &d.setPDC, 0, nullptr);
            vkCmdPushConstants(cmd, m_pipeLayouts[PipeInit], VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               sizeof(ip), &ip);
            vkCmdDispatch(cmd, Groups(cap), 1, 1);
            BarrierCompute(cmd);
            d.initialized = true;
        }

        // --- Spawn ---
        if (e.spawnCount > 0) {
            const u32 counterUpload[2] = {e.spawnCount, e.frameSeed};  // field2=spawnCount, field3=seed
            vkCmdUpdateBuffer(cmd, d.counters.buffer, 8, 8, counterUpload);
            BarrierCompute(cmd);
            SpawnPush sp{};
            sp.emitterOriginRadius[0] = e.emitterOrigin.x;
            sp.emitterOriginRadius[1] = e.emitterOrigin.y;
            sp.emitterOriginRadius[2] = e.emitterOrigin.z;
            sp.emitterOriginRadius[3] = e.spawnRadius;
            sp.initialVelSpread[0] = e.baseVelocity.x;
            sp.initialVelSpread[1] = e.baseVelocity.y;
            sp.initialVelSpread[2] = e.baseVelocity.z;
            sp.initialVelSpread[3] = e.velocitySpread;
            sp.color[0] = e.spawnColor.x;
            sp.color[1] = e.spawnColor.y;
            sp.color[2] = e.spawnColor.z;
            sp.color[3] = e.spawnColor.w;
            sp.lifeSize[0] = e.minLife;
            sp.lifeSize[1] = e.maxLife;
            sp.lifeSize[2] = e.sizeX;
            sp.lifeSize[3] = e.sizeY;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeSpawn]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeSpawn], 0, 1,
                                    &d.setPDC, 0, nullptr);
            vkCmdPushConstants(cmd, m_pipeLayouts[PipeSpawn], VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               sizeof(sp), &sp);
            vkCmdDispatch(cmd, Groups(std::min(e.spawnCount, cap)), 1, 1);
            BarrierCompute(cmd);
        }

        // --- Update ---
        {
            UpdatePush up{};
            up.gravityDrag[0] = e.gravity.x;
            up.gravityDrag[1] = e.gravity.y;
            up.gravityDrag[2] = e.gravity.z;
            up.gravityDrag[3] = e.linearDrag;
            up.vortexCurl[0] = e.vortexStrength;
            up.vortexCurl[1] = e.curlAmplitude;
            up.vortexCurl[2] = e.curlFrequency;
            up.vortexCurl[3] = dt;
            up.wind[0] = e.wind.x;
            up.wind[1] = e.wind.y;
            up.wind[2] = e.wind.z;
            up.wind[3] = static_cast<float>(cap);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeUpdate]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeUpdate], 0,
                                    1, &d.setP, 0, nullptr);
            vkCmdPushConstants(cmd, m_pipeLayouts[PipeUpdate], VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               sizeof(up), &up);
            vkCmdDispatch(cmd, Groups(cap), 1, 1);
            BarrierCompute(cmd);
        }

        // --- Collision (optional) ---
        if (e.enableCollision) {
            CollisionPush cp{};
            cp.planeNormalD[0] = e.collisionPlaneNormal.x;
            cp.planeNormalD[1] = e.collisionPlaneNormal.y;
            cp.planeNormalD[2] = e.collisionPlaneNormal.z;
            cp.planeNormalD[3] = e.collisionPlaneD;
            cp.response[0] = e.restitution;
            cp.response[1] = e.friction;
            cp.response[2] = e.collisionRadius;
            cp.response[3] = static_cast<float>(cap);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeCollision]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeCollision],
                                    0, 1, &d.setP, 0, nullptr);
            vkCmdPushConstants(cmd, m_pipeLayouts[PipeCollision], VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               sizeof(cp), &cp);
            vkCmdDispatch(cmd, Groups(cap), 1, 1);
            BarrierCompute(cmd);
        }

        // --- Compact prep + pass ---
        vkCmdFillBuffer(cmd, d.counters.buffer, 0, 8, 0);  // aliveCount=0, deadCount=0
        vkCmdUpdateBuffer(cmd, d.counters.buffer, 8, 4, &cap);  // field2 = capacity
        const u32 drawInit[4] = {6u, 0u, 0u, 0u};  // 6 verts/quad, instanceCount filled by Compact
        vkCmdUpdateBuffer(cmd, d.drawCmd.buffer, 0, 16, drawInit);
        BarrierCompute(cmd);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeCompact]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeCompact], 0, 1,
                                &d.setCompact, 0, nullptr);
        vkCmdDispatch(cmd, Groups(cap), 1, 1);
        BarrierCompute(cmd);

        // --- To render layout ---
        {
            ToRenderPush tp{};
            const float matEntry = (e.spriteMaterial == kNoSpriteMaterial)
                                       ? 0.0f
                                       : static_cast<float>(e.spriteMaterial + 1u);
            tp.emissiveMatEntry[0] = e.emissive.x;
            tp.emissiveMatEntry[1] = e.emissive.y;
            tp.emissiveMatEntry[2] = e.emissive.z;
            tp.emissiveMatEntry[3] = matEntry;
            tp.baseColor[0] = e.baseColor.x;
            tp.baseColor[1] = e.baseColor.y;
            tp.baseColor[2] = e.baseColor.z;
            tp.baseColor[3] = e.baseColor.w;
            tp.flipbook[0] = static_cast<float>(std::max(1u, e.flipbookCols));
            tp.flipbook[1] = static_cast<float>(std::max(1u, e.flipbookRows));
            tp.flipbook[2] = e.flipbookFps;
            tp.flipbook[3] = e.emissiveStrength;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelines[PipeToRender]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeLayouts[PipeToRender],
                                    0, 1, &d.setToRender, 0, nullptr);
            vkCmdPushConstants(cmd, m_pipeLayouts[PipeToRender], VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               sizeof(tp), &tp);
            vkCmdDispatch(cmd, Groups(cap), 1, 1);
        }
        BarrierToDraw(cmd);

        m_drawItems.push_back({d.renderBuffer.buffer, d.drawCmd.buffer, cap, e.spriteMaterial, e.key});
    }
}

void GpuParticleSim::DestroyDomain(Domain& d) {
    std::array<VkDescriptorSet, 4> sets = {d.setPDC, d.setP, d.setCompact, d.setToRender};
    u32 n = 0;
    std::array<VkDescriptorSet, 4> valid{};
    for (VkDescriptorSet s : sets)
        if (s != VK_NULL_HANDLE) valid[n++] = s;
    if (n > 0 && m_pool != VK_NULL_HANDLE) vkFreeDescriptorSets(m_device, m_pool, n, valid.data());
    DestroyBuffer(m_device, d.particles);
    DestroyBuffer(m_device, d.deadList);
    DestroyBuffer(m_device, d.aliveOut);
    DestroyBuffer(m_device, d.counters);
    DestroyBuffer(m_device, d.drawCmd);
    DestroyBuffer(m_device, d.renderBuffer);
}

void GpuParticleSim::Shutdown() {
    if (m_device == VK_NULL_HANDLE) return;
    for (auto& [key, d] : m_domains) DestroyDomain(d);
    m_domains.clear();
    DestroyBuffer(m_device, m_identity);
    for (VkPipeline& p : m_pipelines) { if (p) vkDestroyPipeline(m_device, p, nullptr); p = VK_NULL_HANDLE; }
    for (VkPipelineLayout& l : m_pipeLayouts) { if (l) vkDestroyPipelineLayout(m_device, l, nullptr); l = VK_NULL_HANDLE; }
    for (VkDescriptorSetLayout& l : m_setLayouts) { if (l) vkDestroyDescriptorSetLayout(m_device, l, nullptr); l = VK_NULL_HANDLE; }
    if (m_pool) { vkDestroyDescriptorPool(m_device, m_pool, nullptr); m_pool = VK_NULL_HANDLE; }
    m_ready = false;
    m_drawItems.clear();
    m_device = VK_NULL_HANDLE;
}

}  // namespace Luma

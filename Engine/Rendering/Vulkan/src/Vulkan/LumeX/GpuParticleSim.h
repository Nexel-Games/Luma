#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>

#include "Luma/Core/Types.h"
#include "Luma/RHI/Renderer.h"  // LumeXGpuEmitter
#include "Vulkan/VulkanMemory.h"  // GpuBuffer, CreateBuffer, DestroyBuffer

namespace Luma {

// GPU particle simulation for LumeX GPU-target emitters (SimulationTarget::GPU).
//
// Each emitter gets a persistent particle pool on the GPU. Every frame the pool
// runs, entirely in compute, through: init (once) -> spawn -> update (gravity /
// wind / curl / drag + aging) -> collision -> compact (rebuild the alive list &
// free list, write an indirect draw count) -> to-render (convert the compacted
// alive particles into the renderer's sprite layout). The host supplies only a
// per-frame parameter block per emitter and the number of particles to spawn;
// no per-particle CPU work happens.
//
// After Simulate(), DrawItems() lists one renderable output per emitter — a
// render-layout particle storage buffer plus an indirect draw command — which
// the Vulkan backend draws through its normal sprite pipeline.
//
// This module uses only standard Vulkan plus the shared VulkanMemory helpers, so
// it owns its pipelines, buffers and descriptors independently of the main
// renderer's private state.
class GpuParticleSim {
public:
    GpuParticleSim() = default;
    ~GpuParticleSim();
    GpuParticleSim(const GpuParticleSim&) = delete;
    GpuParticleSim& operator=(const GpuParticleSim&) = delete;

    // Creates the compute pipelines and descriptor pool. `shaderDir` is the
    // directory holding the compiled .spv files (same as the renderer's).
    bool Initialize(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir);
    void Shutdown();
    bool Ready() const { return m_ready; }

    // Records the full simulation for every emitter into `cmd` (call before the
    // render pass, on the graphics/compute queue). Populates DrawItems().
    void Simulate(VkCommandBuffer cmd, const LumeXGpuEmitter* emitters, u32 count, f32 dt);

    struct DrawItem {
        VkBuffer renderBuffer = VK_NULL_HANDLE;    // dense GpuParticle (render layout)
        VkBuffer indirectBuffer = VK_NULL_HANDLE;  // GpuDrawIndirectCommand {6, instanceCount, 0, 0}
        u32 capacity = 0;
        u32 spriteMaterial = 0;  // SceneView::spriteMaterials index (kNoSpriteMaterial = built-in)
        u64 key = 0;
    };
    const std::vector<DrawItem>& DrawItems() const { return m_drawItems; }

    // The render buffer of a DrawItem is dense (instance i = particle i), so the
    // sprite shader's alive-index binding (ParticleSprite.vert binding 1) is a
    // shared identity list [0, 1, 2, ...] up to kMaxCapacityPerDomain.
    VkBuffer IdentityAliveBuffer() const { return m_identity.buffer; }

    static constexpr u32 kMaxDomains = 64u;
    static constexpr u32 kMaxCapacityPerDomain = 16384u;

private:
    // Distinct descriptor-set layouts, by binding shape.
    enum Layout { LayoutP, LayoutPDC, LayoutCompact, LayoutToRender, LayoutCount };
    // Compute pipelines.
    enum Pipe { PipeInit, PipeSpawn, PipeUpdate, PipeCollision, PipeCompact, PipeToRender, PipeCount };

    struct Domain {
        u32 capacity = 0;
        bool initialized = false;
        GpuBuffer particles;     // capacity * sizeof(GpuParticle) (80 B)
        GpuBuffer deadList;      // capacity * u32
        GpuBuffer aliveOut;      // capacity * u32
        GpuBuffer counters;      // 4 * u32
        GpuBuffer drawCmd;       // GpuDrawIndirectCommand
        GpuBuffer renderBuffer;  // capacity * sizeof(GpuParticle) (render layout)
        VkDescriptorSet setPDC = VK_NULL_HANDLE;       // particles, deadList, counters (init/spawn)
        VkDescriptorSet setP = VK_NULL_HANDLE;         // particles (update/collision)
        VkDescriptorSet setCompact = VK_NULL_HANDLE;   // particles, aliveOut, deadList, counters, drawCmd
        VkDescriptorSet setToRender = VK_NULL_HANDLE;  // particles, aliveOut, renderBuffer, counters
        u64 lastUsedFrame = 0;
    };

    bool CreateLayoutsAndPipelines(const std::string& shaderDir);
    VkPipeline LoadComputePipeline(const std::string& spvPath, VkPipelineLayout layout);
    Domain* GetOrCreateDomain(const LumeXGpuEmitter& e);
    void DestroyDomain(Domain& d);
    void BarrierCompute(VkCommandBuffer cmd);
    void BarrierToDraw(VkCommandBuffer cmd);

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    bool m_ready = false;
    u64 m_frameCounter = 0;

    VkDescriptorSetLayout m_setLayouts[LayoutCount] = {};
    VkPipelineLayout m_pipeLayouts[PipeCount] = {};
    VkPipeline m_pipelines[PipeCount] = {};
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    GpuBuffer m_identity;  // shared [0..N) index list for dense render draws

    std::unordered_map<u64, Domain> m_domains;
    std::vector<DrawItem> m_drawItems;
};

}  // namespace Luma

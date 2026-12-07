#pragma once

#include <array>
#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/RHI/Renderer.h"
#include "Vulkan/VulkanCommon.h"
#include "Vulkan/VulkanMemory.h"

namespace Luma::Rendering {

// Waterscape running water on the GPU (ShallowWaterView): per region two
// ping-pong state buffers (h, hu, hv, foam) and a bed buffer, advanced every
// frame in CFL-stable substeps by shaders/waterscape/ShallowWaterStep.comp,
// read back to the host (a few frames late) for gameplay and buoyancy, and
// drawn as a surface mesh built from the state (ShallowWater.vert/.frag) with
// the ocean's optics: refraction of the opaque scene, absorption, sky
// reflection, sun glints, flow-carried ripples and foam.
class VulkanShallowWater {
public:
    static constexpr u32 kMaxRegions = 4;
    static constexpr u32 kMaxSlots = 4;
    static constexpr u32 kMaxSubsteps = 64;

    VulkanShallowWater(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                       VkDescriptorSetLayout lightingSetLayout, VkFormat colorFormat, VkFormat depthFormat,
                       u32 frameSlots);
    ~VulkanShallowWater();
    VulkanShallowWater(const VulkanShallowWater&) = delete;
    VulkanShallowWater& operator=(const VulkanShallowWater&) = delete;

    bool IsValid() const { return m_valid; }

    // Uploads new initial states / beds, steps every region to its view's
    // time and records the read-back copy. Outside any render pass.
    void Simulate(VkCommandBuffer cmd, u32 frameSlot, const ShallowWaterView* views, u32 count);
    // Draws the regions inside an active dynamic-rendering pass (colour +
    // depth formats as constructed; depth tested and written). sceneColor /
    // sceneDepth: copies of the lit opaque scene (refraction, thickness).
    void Draw(VkCommandBuffer cmd, u32 frameSlot, const ShallowWaterView* views, u32 count,
              const Math::Mat4& viewProj, const Math::Vec3& cameraPos, VkDescriptorSet lightingSet,
              VkImageView sceneColor, VkImageView sceneDepth, VkSampler sceneSampler);
    // Latest read-back state of a region (identity), nx*nz cells.
    bool ReadBack(u64 identity, std::vector<Math::Vec4>& state, u64& resetKey) const;

private:
    struct Region {
        u64 identity = 0;
        u32 nx = 0, nz = 0;
        u64 resetKey = 0, bedKey = 0;
        bool allocated = false;
        bool used = false;
        u64 lastSeenFrame = 0;
        GpuBuffer stateA, stateB, bed, guide;
        std::array<GpuBuffer, kMaxSlots> staging{};
        std::array<GpuBuffer, kMaxSlots> readback{};
        std::array<GpuBuffer, kMaxSlots> sourcesUbo{};
        std::array<GpuBuffer, kMaxSlots> frameUbo{};
        std::array<bool, kMaxSlots> readbackPending{};
        std::array<u64, kMaxSlots> readbackResetKey{};
        std::array<VkDescriptorSet, kMaxSlots> computeSets{};
        std::array<VkDescriptorSet, kMaxSlots> drawSets{};
        u32 current = 0;      // state buffer holding the latest state (0 A, 1 B)
        f32 lastTime = -1.0f;
        std::vector<Math::Vec4> host;  // latest read-back
        u64 hostResetKey = 0;
        bool hostValid = false;
    };

    bool CreatePipelines(const std::string& shaderDir, VkDescriptorSetLayout lightingSetLayout,
                         VkFormat colorFormat, VkFormat depthFormat);
    Region* Acquire(const ShallowWaterView& view);
    bool Allocate(Region& region, u32 nx, u32 nz);
    void Release(Region& region);

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    bool m_valid = false;
    u32 m_slots = 0;
    u64 m_frame = 0;
    std::array<Region, kMaxRegions> m_regions{};

    VkDescriptorSetLayout m_computeSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_drawSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_computeLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_drawLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkPipeline m_stepPipeline = VK_NULL_HANDLE;
    VkPipeline m_drawPipeline = VK_NULL_HANDLE;
};

}  // namespace Luma::Rendering

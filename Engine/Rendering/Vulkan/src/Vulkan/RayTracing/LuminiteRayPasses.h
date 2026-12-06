#pragma once

#include <string>

#include "Luma/Math/Math.h"
#include "Vulkan/VulkanCommon.h"
#include "Vulkan/VulkanMemory.h"

namespace Luma::Rendering {

// Per-pixel Luminite ray passes driven from the deferred GBuffer.
//
// Final gather (Task 3): for every visible pixel, one cosine-distributed
// indirect ray from the surface; the hit is shaded with direct sun (shadow
// ray) + the RTXGI-DDGI irradiance cache (infinite bounces), misses take the
// sky term the DDGI probes use. The result is the per-pixel estimate of
// irradiance / pi (same units as gatherDDGI), packed for NRD ReLAX as
// (radiance, hit distance) and sanitized (PackRelaxRadianceHitDist).
//
// Set 0 is VulkanLumeniteHardware's ray set (TLAS, Lumenite constants, hit
// geometry, DDGI textures), so the pass traces exactly the scene and cache the
// DDGI update just used. Set 1 is owned here (GBuffer depth + normal, output).
class LuminiteRayPasses {
public:
    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
    };

    // GBuffer views: depth sampled in DEPTH_STENCIL_READ_ONLY_OPTIMAL, normal
    // (rgb = N*0.5+0.5, a = roughness) in SHADER_READ_ONLY_OPTIMAL.
    struct Sources {
        VkImageView depth = VK_NULL_HANDLE;
        VkImageView normal = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        bool operator==(const Sources&) const = default;
    };

    struct FinalGatherView {
        Math::Mat4 inverseViewProjection;
        Math::Vec3 cameraPosition;
        u32 frameIndex = 0;
    };

    static constexpr VkFormat kFinalGatherFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    // `raySetLayout` = VulkanLumeniteHardware::RayLayout() (set 0).
    LuminiteRayPasses(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                      VkDescriptorSetLayout raySetLayout);
    ~LuminiteRayPasses();
    LuminiteRayPasses(const LuminiteRayPasses&) = delete;
    LuminiteRayPasses& operator=(const LuminiteRayPasses&) = delete;

    bool IsValid() const { return m_pipeline != VK_NULL_HANDLE; }

    // (Re)creates the targets at width x height and points set 1 at `sources`.
    // Same extent keeps the targets. Caller guarantees no in-flight use.
    bool Resize(u32 width, u32 height, const Sources& sources);
    void Release();

    u32 Width() const { return m_width; }
    u32 Height() const { return m_height; }
    // Noisy final gather: rgb = irradiance / pi estimate, a = hit distance.
    const Target& FinalGather() const { return m_finalGather; }

    // Traces the final gather. `raySet` must be the hardware ray set with this
    // frame's TLAS / constants / DDGI written and visible to ray tracing; the
    // GBuffer must be readable by ray tracing shaders. On return the target is
    // in GENERAL, written by RAY_TRACING_SHADER / SHADER_WRITE.
    void RecordFinalGather(VkCommandBuffer cmd, VkDescriptorSet raySet, const FinalGatherView& view);

private:
    bool CreatePipeline(const std::string& shaderDir, VkDescriptorSetLayout raySetLayout);
    bool CreateTarget(VkFormat format, Target& target);
    void DestroyTarget(Target& target);
    void WriteDescriptors();

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    PFN_vkCmdTraceRaysKHR m_traceRays = nullptr;
    u32 m_width = 0;
    u32 m_height = 0;
    bool m_targetInitialized = false;
    Sources m_sources;
    Target m_finalGather;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    GpuBuffer m_sbt;
    VkStridedDeviceAddressRegionKHR m_raygenRegion{};
    VkStridedDeviceAddressRegionKHR m_missRegion{};
    VkStridedDeviceAddressRegionKHR m_hitRegion{};
};

// CPU mirror of RELAX_FrontEnd_PackRadianceAndHitDist(radiance, hitDist,
// sanitize = true) as used by the final-gather shader: non-finite radiance ->
// 0, non-finite hit distance -> 0, both clamped to [0, 65504] (FP16 max).
Math::Vec4 PackRelaxRadianceHitDist(const Math::Vec3& radiance, f32 hitDist);

// NRD's view-to-clip matrix from the engine's Vulkan projection: NRD uses the
// D3D clip convention (+Y up, depth z/w in [0,1]); the engine's projection
// flips Y for Vulkan, so the Y row is negated back.
Math::Mat4 NrdViewToClip(const Math::Mat4& vulkanProjection);

}  // namespace Luma::Rendering

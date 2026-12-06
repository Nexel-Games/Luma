#pragma once

#include <string>

#include "Luma/Math/Math.h"
#include "Vulkan/VulkanCommon.h"

namespace Luma::Rendering {

// Guide buffers NRD (NVIDIA Real-Time Denoisers) needs for every Luminite
// denoiser, built from the deferred GBuffer by one compute pass:
//
//   IN_VIEWZ             R32_SFLOAT              view-space Z (same sign as the
//                                                engine's view matrix: negative
//                                                in front of the camera); sky =
//                                                +-kSkyViewZ (outside NRD's range)
//   IN_NORMAL_ROUGHNESS  A2B10G10R10_UNORM_PACK32 NRD_NORMAL_ENCODING 2 (world
//                                                normal, octahedral xy) +
//                                                NRD_ROUGHNESS_ENCODING 1 (linear)
//   IN_MV                R16G16B16A16_SFLOAT     world-space 3D motion
//                                                (CommonSettings::
//                                                isMotionVectorInWorldSpace)
//
// Motion is world-space, so camera movement is carried by NRD's matrices and the
// buffer only holds per-object displacement. The renderer does not track
// previous-frame object transforms yet (TAA is camera-only too), so the pass
// writes zero: exact for static geometry; moving objects reproject as static.
//
// Owns the targets (render resolution), descriptor set and pipeline. Its own
// module so the RT passes and the NRD integration consume one well-defined
// set of inputs.
class LuminiteDenoiseInputs {
public:
    // Device-local storage image owned by this module.
    struct Target {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
    };

    // GBuffer views read by the pass. Depth is sampled in
    // DEPTH_STENCIL_READ_ONLY_OPTIMAL, normal (rgb = N*0.5+0.5, a = roughness)
    // in SHADER_READ_ONLY_OPTIMAL.
    struct Sources {
        VkImageView depth = VK_NULL_HANDLE;
        VkImageView normal = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        bool operator==(const Sources&) const = default;
    };

    // |viewZ| written for background pixels: beyond any NRD denoisingRange the
    // renderer uses, so denoisers treat them as sky.
    static constexpr f32 kSkyViewZ = 1.0e6f;

    static constexpr VkFormat kViewZFormat = VK_FORMAT_R32_SFLOAT;
    static constexpr VkFormat kNormalRoughnessFormat = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    static constexpr VkFormat kMotionFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    LuminiteDenoiseInputs(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir);
    ~LuminiteDenoiseInputs();
    LuminiteDenoiseInputs(const LuminiteDenoiseInputs&) = delete;
    LuminiteDenoiseInputs& operator=(const LuminiteDenoiseInputs&) = delete;

    bool IsValid() const { return m_pipeline != VK_NULL_HANDLE; }

    // (Re)creates the targets at width x height and points the pass at
    // `sources`. The same extent keeps the targets (only descriptors are
    // rewritten if the sources changed). The caller guarantees no in-flight
    // work uses the old targets/descriptors (the renderer resizes after
    // vkDeviceWaitIdle). Returns false on allocation failure (targets released).
    bool Resize(u32 width, u32 height, const Sources& sources);
    // Frees the targets (pipeline is kept).
    void Release();

    u32 Width() const { return m_width; }
    u32 Height() const { return m_height; }
    const Target& ViewZ() const { return m_viewZ; }
    const Target& NormalRoughness() const { return m_normalRoughness; }
    const Target& Motion() const { return m_motion; }

    // Fills all three targets. Sources must be written and in the layouts
    // above, visible to the compute stage. Previous contents are discarded.
    // On return the targets are in VK_IMAGE_LAYOUT_GENERAL, written by
    // COMPUTE_SHADER / SHADER_WRITE: consumers add their own read barrier.
    void Record(VkCommandBuffer cmd, const Math::Mat4& inverseProjection);

private:
    bool CreateTarget(VkFormat format, Target& target);
    void DestroyTarget(Target& target);
    void WriteDescriptors();

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    u32 m_width = 0;
    u32 m_height = 0;
    Sources m_sources;
    Target m_viewZ;
    Target m_normalRoughness;
    Target m_motion;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
};

// CPU mirror of the shader's IN_NORMAL_ROUGHNESS packing:
// NRD_FrontEnd_PackNormalAndRoughness for R10G10B10A2_UNORM + linear roughness
// (materialID 0). `n` must be unit length.
Math::Vec4 PackNrdNormalRoughness(const Math::Vec3& n, f32 roughness);

// CPU mirror of the shader's IN_VIEWZ: view-space Z of the surface at
// `uv` (0..1) with device depth `depth`; depth >= 1 (cleared background)
// returns +-kSkyViewZ with the view-space sign of the camera's forward axis.
f32 LinearViewZ(f32 depth, const Math::Vec2& uv, const Math::Mat4& inverseProjection);

}  // namespace Luma::Rendering

#pragma once

#include <array>
#include <initializer_list>
#include <memory>
#include <vector>

#include "Luma/Math/Math.h"
#include "Vulkan/VulkanCommon.h"

namespace Luma::Rendering {

// Vulkan executor for NVIDIA NRD (Real-Time Denoisers). NRD itself only
// produces compute dispatch descriptions; this module owns everything needed
// to run them on the engine's device: pipelines built from NRD's embedded
// SPIR-V, the permanent (history) and transient texture pools, samplers, the
// constant ring and per-frame-slot descriptor pools.
//
// All images NRD touches (its pools, the caller's inputs and the outputs owned
// here) stay in VK_IMAGE_LAYOUT_GENERAL; dispatches are separated by compute
// memory barriers. Requires shaderStorageImage{Read,Write}WithoutFormat
// (enabled with hardware ray tracing by VulkanDevice).
//
// Only built with LUMA_WITH_RT_SDKS (NRD vendored).
class NrdIntegration {
public:
    enum class Denoiser : u8 { RelaxDiffuse };

    struct Texture {
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
    };

    // Caller-owned inputs, in GENERAL and visible to the compute stage.
    // diffuseRadianceHitDist: RELAX_FrontEnd_PackRadianceAndHitDist output.
    struct Inputs {
        Texture motion;
        Texture normalRoughness;
        Texture viewZ;
        Texture diffuseRadianceHitDist;
    };

    struct Frame {
        Math::Mat4 view = Math::Mat4::Identity();        // world -> view (engine RH)
        Math::Mat4 projection = Math::Mat4::Identity();  // engine Vulkan projection (unjittered)
        u32 frameIndex = 0;
        bool resetHistory = false;  // camera cut / settings change
        f32 denoisingRange = 1.0e5f;  // < LuminiteDenoiseInputs::kSkyViewZ
    };

    NrdIntegration(VkPhysicalDevice physical, VkDevice device, std::initializer_list<Denoiser> denoisers);
    ~NrdIntegration();
    NrdIntegration(const NrdIntegration&) = delete;
    NrdIntegration& operator=(const NrdIntegration&) = delete;

    bool IsValid() const;

    // (Re)creates pools and outputs at width x height and restarts history.
    // Same extent is a no-op. Caller guarantees no in-flight use.
    bool Resize(u32 width, u32 height);
    void Release();
    u32 Width() const { return m_width; }
    u32 Height() const { return m_height; }

    // Denoised ReLAX diffuse (rgb = radiance, a = hit distance), GENERAL.
    const Texture& DiffuseOutput() const { return m_diffuseOut.texture; }

    // Records every dispatch of the instance's denoisers. `frameSlot` < 2
    // selects the descriptor pool / constant ring; that slot's previous
    // submission must have completed. On return outputs are in GENERAL,
    // written by COMPUTE_SHADER / SHADER_WRITE.
    bool Denoise(VkCommandBuffer cmd, u32 frameSlot, const Frame& frame, const Inputs& inputs);

    static constexpr u32 kFrameSlots = 2;

private:
    struct OwnedTexture {
        Texture texture;
        VkDeviceMemory memory = VK_NULL_HANDLE;
    };
    struct Impl;

    bool CreateTexture(VkFormat format, u32 width, u32 height, OwnedTexture& out);
    void DestroyTexture(OwnedTexture& texture);

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    u32 m_width = 0;
    u32 m_height = 0;
    bool m_needsLayoutInit = false;
    OwnedTexture m_diffuseOut;
    std::vector<OwnedTexture> m_pool;  // permanent then transient
    std::unique_ptr<Impl> m_impl;
};

}  // namespace Luma::Rendering

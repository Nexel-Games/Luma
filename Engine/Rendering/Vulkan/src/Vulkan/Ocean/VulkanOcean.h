#pragma once

#include <array>
#include <string>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/RHI/Renderer.h"
#include "Vulkan/VulkanCommon.h"
#include "Vulkan/VulkanMemory.h"

namespace Luma::Rendering {

// GPU spectral ocean (Tessendorf 2001): a JONSWAP wind-sea spectrum in three
// FFT cascades (256^2 each), evolved and inverse-transformed on the GPU every
// frame into displacement / slope / foam texture arrays, drawn as a
// camera-centred polar grid that reaches the horizon. Fed by OceanView
// (Fluid Ocean component); lit with the frame's lighting set.
//   shaders/ocean/OceanSpectrum.comp, OceanFFT.comp, OceanAssemble.comp,
//   Ocean.vert, Ocean.frag
class VulkanOcean {
public:
    static constexpr u32 kN = 256;
    static constexpr u32 kCascades = 4;
    static constexpr u32 kMaxSlots = 4;

    VulkanOcean(VkPhysicalDevice physical, VkDevice device, const std::string& shaderDir,
                VkDescriptorSetLayout lightingSetLayout, VkFormat colorFormat, VkFormat depthFormat,
                u32 frameSlots);
    ~VulkanOcean();
    VulkanOcean(const VulkanOcean&) = delete;
    VulkanOcean& operator=(const VulkanOcean&) = delete;

    bool IsValid() const { return m_valid; }

    // Spectrum update + FFT + texture assembly (compute and transfer); record
    // outside any render pass, before Draw in the same frame.
    void Simulate(VkCommandBuffer cmd, u32 frameSlot, const OceanView& view);

    // Draws the surface inside an active dynamic-rendering pass whose colour
    // and depth formats match the constructor's (depth tested and written).
    // sceneColor / sceneDepth: copies of the opaque scene (lit colour and
    // depth, shader-read-only) the see-through water refracts and measures
    // its thickness against.
    void Draw(VkCommandBuffer cmd, u32 frameSlot, const OceanView& view, const Math::Mat4& viewProj,
              const Math::Vec3& cameraPos, VkDescriptorSet lightingSet, VkImageView sceneColor,
              VkImageView sceneDepth, VkSampler sceneSampler);

private:
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView sampled = VK_NULL_HANDLE;  // all mips, 2D array
        VkImageView storage = VK_NULL_HANDLE;  // mip 0, 2D array
        u32 mips = 1;
    };
    bool CreateImage(Image& out, VkFormat format, u32 layers, u32 mips);
    void DestroyImage(Image& img);
    bool CreatePipelines(const std::string& shaderDir, VkDescriptorSetLayout lightingSetLayout,
                         VkFormat colorFormat, VkFormat depthFormat);
    bool BuildGrid();

    VkPhysicalDevice m_physical = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    bool m_valid = false;
    u32 m_slots = 0;

    // Long swell -> wind waves -> chop -> capillary ripples (non-integer ratios
    // so the tiles of different cascades never line up).
    std::array<f32, kCascades> m_lengths{800.0f, 37.0f, 7.3f, 1.9f};  // from OceanView::cascadeLengths
    Image m_spectrum;      // rgba32f, 2 layers per cascade
    Image m_displacement;  // rgba16f, mips
    Image m_derivatives;   // rgba16f, mips
    VkSampler m_sampler = VK_NULL_HANDLE;
    bool m_texturesInitialised = false;

    std::array<GpuBuffer, kMaxSlots> m_initialSpectrum{};
    std::array<u64, kMaxSlots> m_slotSpectrumKey{};
    std::array<GpuBuffer, kMaxSlots> m_frameUbo{};
    GpuBuffer m_vertices;
    GpuBuffer m_indices;
    u32 m_indexCount = 0;
    f32 m_gridRadius = 0.0f;
    f32 m_lastTime = -1.0f;
    f32 m_dt = 0.0f;

    VkDescriptorSetLayout m_computeSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_drawSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_computeLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_drawLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kMaxSlots> m_computeSets{};
    std::array<VkDescriptorSet, kMaxSlots> m_drawSets{};
    VkPipeline m_spectrumPipeline = VK_NULL_HANDLE;
    VkPipeline m_fftPipeline = VK_NULL_HANDLE;
    VkPipeline m_assemblePipeline = VK_NULL_HANDLE;
    VkPipeline m_drawPipeline = VK_NULL_HANDLE;
};

}  // namespace Luma::Rendering

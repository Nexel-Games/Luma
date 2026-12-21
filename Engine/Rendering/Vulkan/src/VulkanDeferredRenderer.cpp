#include <tuple>
#include "Luma/Rendering/Vulkan/VulkanDeferredRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <chrono>
#include <numeric>
#include <vector>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4505)
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "Luma/Asset/ImageDecode.h"
#include "Luma/Core/Log.h"
#include "Luma/Math/MathUtils.h"
#include "Luma/Mesh/Mesh.h"
#include "Luma/Profiling/Profiler.h"
#include "Luma/Renderer/DeferredSceneView.h"
#include "Vulkan/Grid/VulkanGridPass.h"
#include "Vulkan/LumeX/GpuParticleSim.h"
#include "Vulkan/LumeX/VolumeClusters.h"
#include "Vulkan/Materials/VulkanMaterialLayout.h"
#include "Vulkan/Materials/VulkanMaterialPipelines.h"
#include "Vulkan/Materials/VulkanMaterialSystem.h"
#include "Vulkan/Meshes/VulkanMeshCache.h"
#include "Vulkan/RayTracing/VulkanLumeniteHardware.h"
#include "Vulkan/Denoise/LuminiteDenoiseInputs.h"
#include "Vulkan/Denoise/NrdIntegration.h"
#include "Vulkan/RayTracing/LuminiteRayPasses.h"
#include "Vulkan/Fluid/FluidDepthSmoother.h"
#include "Vulkan/Ocean/VulkanOcean.h"
#include "Vulkan/Waterscape/VulkanShallowWater.h"
#include "Vulkan/Selection/VulkanSelectionOutlinePass.h"
#include "Vulkan/Textures/VulkanTextureCache.h"
#include "Vulkan/Overlay/VulkanOverlayLinePass.h"
#include "Vulkan/Overlay/VulkanOverlaySurfacePass.h"
#include "Vulkan/Profiling/VulkanGpuTimer.h"
#include "Vulkan/EyeAdaptation/VulkanEyeAdaptation.h"
#include "Vulkan/PostProcess/TemporalJitter.h"
#include "Vulkan/SkyLight/VulkanSkyLight.h"
#include "Vulkan/UI/VulkanUIPass.h"
#include "Vulkan/VulkanShader.h"
#include "Vulkan/VulkanMemory.h"
#include "Vulkan/RuntimePaths.h"

namespace Luma {
namespace Rendering {

namespace {

void SetVec3(f32* dst, const Math::Vec3& v, f32 w = 1.0f) {
    dst[0] = v.x;
    dst[1] = v.y;
    dst[2] = v.z;
    dst[3] = w;
}

// Transforms a world point by a column-major matrix (w = 1, no perspective).
Math::Vec3 TransformPoint(const Math::Mat4& m, const Math::Vec3& p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

u16 FloatToHalf(f32 value) {
    u32 bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    const u32 sign = (bits >> 16) & 0x8000u;
    const u32 exponent = (bits >> 23) & 0xffu;
    const u32 mantissa = bits & 0x7fffffu;
    if (exponent == 0xffu) {
        return static_cast<u16>(sign | 0x7c00u |
                                (mantissa ? 0x0200u : 0u));
    }
    const i32 halfExponent = static_cast<i32>(exponent) - 127 + 15;
    if (halfExponent <= 0) return static_cast<u16>(sign);
    if (halfExponent >= 31) return static_cast<u16>(sign | 0x7c00u);
    return static_cast<u16>(sign |
                            (static_cast<u32>(halfExponent) << 10) |
                            ((mantissa + 0x1000u) >> 13));
}

f32 HalfToFloat(u16 h) {
    const u32 sign = static_cast<u32>(h & 0x8000u) << 16;
    u32 exponent = (h >> 10) & 0x1fu;
    u32 mantissa = h & 0x3ffu;
    u32 bits;
    if (exponent == 0) {
        if (mantissa == 0) {
            bits = sign;
        } else {  // subnormal: renormalize
            exponent = 1;
            while ((mantissa & 0x400u) == 0) {
                mantissa <<= 1;
                --exponent;
            }
            mantissa &= 0x3ffu;
            bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
        }
    } else if (exponent == 31) {
        bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
        bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
    }
    f32 value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

}  // namespace

VulkanDeferredRenderer::VulkanDeferredRenderer(
    VkPhysicalDevice physicalDevice, VkDevice device, VkQueue graphicsQueue,
    uint32_t graphicsQueueFamilyIndex, VulkanUIPass& uiPass,
    const std::string& shaderDir, bool useEnvironment, std::string environmentPath, u32 anisotropy, f32 mipBias,
    bool hardwareRayTracing)
    : m_physicalDevice(physicalDevice)
    , m_device(device)
    , m_graphicsQueue(graphicsQueue)
    , m_hardwareRayTracing(hardwareRayTracing)
    , m_graphicsQueueFamilyIndex(graphicsQueueFamilyIndex)
    , m_uiPass(uiPass)
    , m_shaderDir(shaderDir)
    , m_useEnvironment(useEnvironment)
    , m_environmentPath(std::move(environmentPath))
    , m_initialized(false)
    , m_lightingPipeline(VK_NULL_HANDLE)
    , m_lightingLayout(VK_NULL_HANDLE)
    , m_lightingSetLayout(VK_NULL_HANDLE)
    , m_lightingPool(VK_NULL_HANDLE)
    , m_commandPool(VK_NULL_HANDLE)
    , m_commandBuffer(VK_NULL_HANDLE)
{
    m_gBuffer.width = 0;
    m_gBuffer.height = 0;
    m_gBuffer.sampler = VK_NULL_HANDLE;
    m_gBuffer.albedo = {};
    m_gBuffer.normal = {};
    m_gBuffer.material = {};
    m_gBuffer.depth = {};
    m_gBuffer.lightAccum = {};

    m_textures = std::make_unique<VulkanTextureCache>(physicalDevice, device, graphicsQueue,
                                                      graphicsQueueFamilyIndex, 4096, anisotropy, mipBias);
    m_meshes = std::make_unique<VulkanMeshCache>(physicalDevice, device, graphicsQueue,
                                                 graphicsQueueFamilyIndex, m_hardwareRayTracing);
    if (m_hardwareRayTracing) {
        m_lumeniteHardware = std::make_unique<VulkanLumeniteHardware>(
            physicalDevice, device, graphicsQueue, graphicsQueueFamilyIndex, shaderDir);
        if (!m_lumeniteHardware->IsAvailable()) {
            LUMA_LOG_WARN("Lumenite", "Hardware backend unavailable: {}",
                          m_lumeniteHardware->Status());
        }
        m_denoiseInputs = std::make_unique<LuminiteDenoiseInputs>(physicalDevice, device, shaderDir);
        if (!m_denoiseInputs->IsValid()) m_denoiseInputs.reset();
        if (m_lumeniteHardware->IsAvailable() && m_denoiseInputs) {
            m_luminiteRays = std::make_unique<LuminiteRayPasses>(physicalDevice, device, shaderDir,
                                                                 m_lumeniteHardware->RayLayout());
            if (!m_luminiteRays->IsValid()) m_luminiteRays.reset();
            m_nrd = std::make_unique<NrdIntegration>(physicalDevice, device,
                                                     std::initializer_list<NrdIntegration::Denoiser>{
                                                         NrdIntegration::Denoiser::RelaxDiffuse});
            if (!m_nrd->IsValid()) m_nrd.reset();
            if (!m_luminiteRays || !m_nrd) {
                LUMA_LOG_WARN("Luminite", "Per-pixel final gather unavailable; hardware GI uses the DDGI cache only");
                m_luminiteRays.reset();
                m_nrd.reset();
            }
        }
    }
    m_materialLayout = std::make_unique<VulkanMaterialLayout>(physicalDevice, device, m_textures->Layout());
    m_materialPipelines = std::make_unique<VulkanMaterialPipelines>(device, m_materialLayout->PipelineLayout());
    m_materials = std::make_unique<VulkanMaterialSystem>(*m_materialPipelines);
    m_gpuTimer = std::make_unique<VulkanGpuTimer>(physicalDevice, device, graphicsQueueFamilyIndex, kFrameSlots,
                                                  m_profileName);
    if (!m_textures->IsValid() || !m_materialLayout->IsValid()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Scene content caches failed to initialize");
    }
    const MeshPrimitive kinds[kPrimitiveCount] = {MeshPrimitive::Cube, MeshPrimitive::Plane,
                                                  MeshPrimitive::Sphere, MeshPrimitive::Cylinder};
    for (u32 i = 0; i < kPrimitiveCount; ++i) {
        // Reserved keys: the top bits mark built-in content.
        m_primitiveMeshes[i] = m_meshes->Upload(0xB1170000'00000000ull | i, BuildPrimitive(kinds[i]));
    }
}

void VulkanDeferredRenderer::SetProfileName(std::string name) {
    m_profileName = std::move(name);
    m_gpuTimer = std::make_unique<VulkanGpuTimer>(m_physicalDevice, m_device, m_graphicsQueueFamilyIndex, kFrameSlots,
                                                  m_profileName);
}

bool VulkanDeferredRenderer::HardwareRayTracingAvailable() const {
    return m_lumeniteHardware && m_lumeniteHardware->IsAvailable();
}

bool VulkanDeferredRenderer::HardwareRayTracingActive() const {
    return m_lumeniteHardware && m_lumeniteHardware->IsActive();
}

std::string VulkanDeferredRenderer::HardwareRayTracingStatus() const {
    return m_lumeniteHardware ? m_lumeniteHardware->Status() : "GPU does not support Vulkan ray tracing";
}

uint64_t VulkanDeferredRenderer::SnapshotTexture(uint64_t key) const {
    const auto it = m_snapshots.find(key);
    return it != m_snapshots.end() && it->second.initialized ? it->second.uiTexture : 0;
}

void VulkanDeferredRenderer::ReleaseSnapshot(uint64_t key) {
    const auto it = m_snapshots.find(key);
    if (it == m_snapshots.end()) return;
    // Frames in flight may still sample or write it.
    vkDeviceWaitIdle(m_device);
    DestroyAttachment(it->second.image);
    if (it->second.uiTexture) m_freeSnapshotTextures.push_back(it->second.uiTexture);
    m_snapshots.erase(it);
}

void VulkanDeferredRenderer::DestroySnapshots() {
    if (m_snapshots.empty()) return;
    vkDeviceWaitIdle(m_device);
    for (auto& [key, snap] : m_snapshots) {
        DestroyAttachment(snap.image);
        if (snap.uiTexture) m_freeSnapshotTextures.push_back(snap.uiTexture);
    }
    m_snapshots.clear();
}

void VulkanDeferredRenderer::RecordSnapshot() {
    const uint64_t key = m_snapshotKey;
    m_snapshotKey = 0;
    if (key == 0) return;
    const Attachment& source = DisplayAttachment();
    if (source.image == VK_NULL_HANDLE) return;
    const i32 w = m_gBuffer.width;
    const i32 h = m_gBuffer.height;
    Snapshot& snap = m_snapshots[key];
    if (snap.image.image == VK_NULL_HANDLE || snap.width != w || snap.height != h) {
        if (snap.image.image != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(m_device);  // an earlier frame may still read it
            DestroyAttachment(snap.image);
        }
        if (!CreateAttachment(kLightFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                              &snap.image, w, h)) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Could not create a {}x{} preview snapshot", w, h);
            m_snapshots.erase(key);
            return;
        }
        snap.width = w;
        snap.height = h;
        snap.initialized = false;
        if (snap.uiTexture == 0) {
            if (!m_freeSnapshotTextures.empty()) {
                snap.uiTexture = m_freeSnapshotTextures.back();
                m_freeSnapshotTextures.pop_back();
                m_uiPass.UpdateExternalTexture(snap.uiTexture, snap.image.view);
            } else {
                snap.uiTexture = m_uiPass.RegisterExternalTexture(snap.image.view);
            }
        } else {
            m_uiPass.UpdateExternalTexture(snap.uiTexture, snap.image.view);
        }
    }
    auto barrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                       VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    // Display image: written this frame, read by the UI -> copy source.
    barrier(source.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    // Snapshot: fully overwritten; waits for earlier UI reads of it.
    barrier(snap.image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkImageCopy copy{};
    copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.dstSubresource = copy.srcSubresource;
    copy.extent = {static_cast<u32>(w), static_cast<u32>(h), 1};
    vkCmdCopyImage(m_commandBuffer, source.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, snap.image.image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(source.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    barrier(snap.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    snap.initialized = true;
}

VulkanDeferredRenderer::~VulkanDeferredRenderer() {
    DestroySnapshots();
    Cleanup();
    // Caches are released after the frame resources (members, reverse order).
}

MeshHandle VulkanDeferredRenderer::UploadMesh(u64 key, const MeshData& mesh) {
    ++m_contentRevision;
    return m_meshes->Upload(key, mesh);
}

bool VulkanDeferredRenderer::SetMeshLods(MeshHandle mesh, const std::vector<MeshLodData>& lods) {
    for (MeshHandle primitive : m_primitiveMeshes) {
        if (primitive == mesh) return false;  // built-in shapes are tiny
    }
    if (!m_meshes->SetLods(mesh, lods)) return false;
    ++m_contentRevision;
    return true;
}

bool VulkanDeferredRenderer::UpdateDynamicMesh(MeshHandle mesh, const MeshData& data) {
    for (MeshHandle primitive : m_primitiveMeshes) {
        if (primitive == mesh) return false;  // never rewrite a shared built-in
    }
    if (!m_meshes->Update(mesh, data)) return false;
    ++m_contentRevision;
    return true;
}

void VulkanDeferredRenderer::ReleaseMesh(MeshHandle mesh) {
    for (MeshHandle primitive : m_primitiveMeshes) {
        if (primitive == mesh) return;  // built-in shapes stay resident
    }
    m_garbagePending = true;
    ++m_contentRevision;
    m_meshes->Release(mesh);
}

GpuTextureHandle VulkanDeferredRenderer::UploadTexture(u64 key, const TextureUploadDesc& texture) {
    ++m_contentRevision;
    return m_textures->Upload(key, texture);
}

void VulkanDeferredRenderer::ReleaseTexture(GpuTextureHandle texture) {
    m_garbagePending = true;
    ++m_contentRevision;
    m_textures->Release(texture);
}

MaterialHandle VulkanDeferredRenderer::UpdateMaterial(u64 key, const CompiledMaterialGpu& material,
                                                     const MaterialParameterBlock& parameters) {
    ++m_contentRevision;
    return m_materials->Update(key, material, parameters);
}

void VulkanDeferredRenderer::UpdateMaterialParameters(MaterialHandle material,
                                                      const MaterialParameterBlock& parameters) {
    ++m_contentRevision;
    m_materials->UpdateParameters(material, parameters);
}

usize VulkanDeferredRenderer::MaterialPipelineCount() const { return m_materialPipelines->PipelineCount(); }

void VulkanDeferredRenderer::RegisterMaterialTargets() {
    VulkanMaterialPipelines::Target gbuffer;
    gbuffer.renderPass = m_gBuffer.renderPass;
    gbuffer.colorFormats = {kAlbedoFormat, VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_UNORM, kEmissiveFormat,
                            VK_FORMAT_R8G8B8A8_UNORM};
    gbuffer.depthFormat = kDepthFormat;
    m_materialPipelines->SetTarget(GpuPass::GBuffer, gbuffer);
    VulkanMaterialPipelines::Target shadow;
    shadow.depthFormat = kShadowFormat;
    m_materialPipelines->SetTarget(GpuPass::DepthOnly, shadow);
    VulkanMaterialPipelines::Target selection;
    selection.colorFormats = {VulkanSelectionOutlinePass::kMaskFormat};
    m_materialPipelines->SetTarget(GpuPass::SelectionMask, selection);
    VulkanMaterialPipelines::Target post;
    post.colorFormats = {kLightFormat};
    m_materialPipelines->SetTarget(GpuPass::PostProcess, post);
    VulkanMaterialPipelines::Target forward;
    forward.colorFormats = {kLightFormat};
    forward.depthFormat = kDepthFormat;
    m_materialPipelines->SetTarget(GpuPass::Forward, forward);
}

void VulkanDeferredRenderer::RecordPostProcessMaterials(const PostProcessParams& pp, GpuPostProcessLocation location,
                                                        VkImage target, VkImageView targetView) {
    struct Pass {
        MaterialHandle handle;
        const CompiledMaterialGpu* material;
        f32 weight;
    };
    std::vector<Pass> passes;
    for (const PostProcessParams::Material& m : pp.materials) {
        if (m.weight <= 0.0f) continue;
        const CompiledMaterialGpu* material = m_materials->Drawable(m.material);
        if (!material || !material->HasPass(GpuPass::PostProcess) || material->ppLocation != location) continue;
        passes.push_back({m.material, material, std::min(m.weight, 1.0f)});
    }
    if (passes.empty()) return;
    std::stable_sort(passes.begin(), passes.end(),
                     [](const Pass& a, const Pass& b) { return a.material->ppPriority < b.material->ppPriority; });

    auto imageBarrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                            VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    const VkExtent3D extent{static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height), 1};
    const VkViewport viewport{0, 0, static_cast<f32>(extent.width), static_cast<f32>(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, {extent.width, extent.height}};
    for (const Pass& pass : passes) {
        const VkPipeline pipeline = m_materialPipelines->Get(*pass.material, GpuPass::PostProcess);
        if (!pipeline) continue;
        // The current image becomes Post Process Input 0 ...
        imageBarrier(target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT);
        imageBarrier(m_gBuffer.ppInput.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy copy{};
        copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.dstSubresource = copy.srcSubresource;
        copy.extent = extent;
        vkCmdCopyImage(m_commandBuffer, target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_gBuffer.ppInput.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        imageBarrier(m_gBuffer.ppInput.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        imageBarrier(target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        // ... and the material's output replaces it (fullscreen).
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = targetView;
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = {extent.width, extent.height};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color;
        vkCmdBeginRendering(m_commandBuffer, &rendering);
        vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
        BindMaterialSets(m_mainViewOffset);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        VulkanMaterialLayout::Push push{};
        push.model = Math::Mat4::Identity();
        push.paramOffset = m_materials->ParamOffset(pass.handle);
        push.opacityMaskClip = pass.weight;
        vkCmdPushConstants(m_commandBuffer, m_materialLayout->PipelineLayout(),
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
        vkCmdEndRendering(m_commandBuffer);
        imageBarrier(target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
}

void VulkanDeferredRenderer::RecordTranslucency(const SceneView& source, const Math::Vec3& cameraPosition) {
    struct Draw {
        u32 instance;
        f32 distance;
    };
    std::vector<Draw> draws;
    bool refraction = false;
    for (u32 i = 0; i < source.instanceCount; ++i) {
        if (!m_visible[i]) continue;
        const SceneInstance& inst = source.instances[i];
        const GpuMesh* mesh = ResolveMesh(inst);
        if (!mesh) continue;
        bool translucent = false;
        for (u32 s = 0; s < mesh->sections.size(); ++s) {
            const CompiledMaterialGpu* m = m_materials->Drawable(SectionMaterial(inst, s));
            if (!m || !m->HasPass(GpuPass::Forward)) continue;
            translucent = true;
            refraction = refraction || m->usesRefraction;
        }
        if (!translucent) continue;
        const Math::Vec3 d = m_instanceCenters[i] - cameraPosition;
        draws.push_back({i, Math::Dot(d, d)});
    }
    if (draws.empty()) return;
    // Back to front (per object, as Unreal sorts translucency).
    std::stable_sort(draws.begin(), draws.end(), [](const Draw& a, const Draw& b) { return a.distance > b.distance; });

    auto imageBarrier = [&](VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                            VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    VkImageLayout lightLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (refraction) {
        // The scene behind the translucent surfaces, as refraction samples it.
        imageBarrier(m_gBuffer.lightAccum.image, lightLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT);
        imageBarrier(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy copy{};
        copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.dstSubresource = copy.srcSubresource;
        copy.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height), 1};
        vkCmdCopyImage(m_commandBuffer, m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        imageBarrier(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        lightLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    }
    imageBarrier(m_gBuffer.lightAccum.image, lightLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
                 VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    // Depth is tested, never written: read-only, so the shaders can sample it.
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = m_gBuffer.lightAccum.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = m_gBuffer.depth.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(m_commandBuffer, &rendering);
    const VkViewport viewport{0, 0, static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height), 0, 1};
    const VkRect2D scissor{{0, 0}, {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    BindMaterialSets(m_mainViewOffset);
    for (const Draw& d : draws) {
        DrawMaterialSections(source.instances[d.instance], m_instanceObjects[d.instance], GpuPass::Forward);
    }
    vkCmdEndRendering(m_commandBuffer);
    imageBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}

void VulkanDeferredRenderer::BindMaterialSets(u32 viewOffset) {
    m_boundMesh = nullptr;
    m_boundPipeline = VK_NULL_HANDLE;
    const VkDescriptorSet sets[3] = {m_materialLayout->FrameSet(m_frameSlot), m_textures->Set(),
                                     m_materialLayout->ParamSet(m_frameSlot)};
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_materialLayout->PipelineLayout(), 0, 3,
                            sets, 1, &viewOffset);
    ++m_stats.descriptorBinds;
}

Math::Mat4 VulkanDeferredRenderer::NormalMatrix(const Math::Mat4& model) const {
    // Inverse-transpose of the upper 3x3: correct normals under non-uniform scale.
    return Math::Inverse(model);
}

void VulkanDeferredRenderer::DrawMaterialSections(const SceneInstance& inst, u32 objectId, GpuPass pass) {
    const GpuMesh* mesh = ResolveMesh(inst);
    if (!mesh) return;
    for (u32 s = 0; s < mesh->sections.size(); ++s) {
        const MaterialHandle handle = SectionMaterial(inst, s);
        const CompiledMaterialGpu* material = m_materials->Drawable(handle);
        if (!material) continue;
        const VkPipeline pipeline = m_materialPipelines->Get(*material, pass);
        if (!pipeline) continue;  // the material doesn't draw in this pass
        DrawSection(inst, objectId, pass, mesh, s, handle, *material, pipeline);
    }
}

void VulkanDeferredRenderer::DrawSection(const SceneInstance& inst, u32 objectId, GpuPass pass,
                                        const GpuMesh* mesh, u32 sectionIndex, MaterialHandle handle,
                                        const CompiledMaterialGpu& material, VkPipeline pipeline, u32 lod) {
    // LOD n draws GpuMesh::lods[n - 1] (same vertices, its own indices).
    if (lod > mesh->lods.size()) lod = static_cast<u32>(mesh->lods.size());
    const MeshSection& section = lod == 0 ? mesh->sections[sectionIndex] : mesh->lods[lod - 1].sections[sectionIndex];
    if (section.indexCount == 0) return;  // simplified away in this LOD
    VulkanMaterialLayout::Push push{};
    push.model = inst.model;
    const Math::Mat4 inverse = NormalMatrix(inst.model);
    for (int col = 0; col < 3; ++col) {
        // column `col` of transpose(inverse) = row `col` of inverse
        for (int row = 0; row < 3; ++row) push.normalMatrix[col][row] = inverse.m[row * 4 + col];
        push.normalMatrix[col][3] = 0.0f;
    }
    push.objectId = objectId;
    const VkDeviceSize offset = 0;
    if (m_boundMesh != mesh || m_boundLod != lod) {
        if (m_boundMesh != mesh) vkCmdBindVertexBuffers(m_commandBuffer, 0, 1, &mesh->vertices.buffer, &offset);
        const VkBuffer indices = lod == 0 ? mesh->indices.buffer : mesh->lods[lod - 1].indices.buffer;
        vkCmdBindIndexBuffer(m_commandBuffer, indices, 0, VK_INDEX_TYPE_UINT32);
        m_boundMesh = mesh;
        m_boundLod = lod;
    }
    if (m_boundPipeline != pipeline) {
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        m_boundPipeline = pipeline;
        ++m_stats.pipelineBinds;
    }
    push.paramOffset = m_materials->ParamOffset(handle);
    push.opacityMaskClip = material.opacityMaskClip;
    vkCmdPushConstants(m_commandBuffer, m_materialLayout->PipelineLayout(),
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDrawIndexed(m_commandBuffer, section.indexCount, 1, section.indexOffset, 0, 0);
    ++m_stats.drawCalls;
    m_stats.triangles += section.indexCount / 3;
    if (pass == GpuPass::DepthOnly) ++m_stats.shadowDraws;
}

// Gather actual drawable sections once, then group identical pipeline/material/mesh
// state. The same depth list is reused across all cascade frusta.
void VulkanDeferredRenderer::BuildDrawList(const SceneView& source, GpuPass pass, std::vector<DrawItem>& list) {
    list.clear();
    for (u32 i = 0; i < source.instanceCount; ++i) {
        if (pass == GpuPass::GBuffer && !m_visible[i]) continue;
        const SceneInstance& inst = source.instances[i];
        const auto* mesh = ResolveMesh(inst);
        if (!mesh) continue;
        for (u32 section = 0; section < mesh->sections.size(); ++section) {
            const auto handle = SectionMaterial(inst, section);
            const auto* mat = m_materials->Drawable(handle);
            if (!mat || !mat->HasPass(pass)) continue;
            // Shadows tolerate one level coarser than the camera sees.
            u32 lod = i < m_instanceLods.size() ? m_instanceLods[i] : 0u;
            if (pass == GpuPass::DepthOnly && lod > 0) lod = std::min<u32>(lod + 1, static_cast<u32>(mesh->lods.size()));
            if (auto pipeline = m_materialPipelines->Get(*mat, pass))
                list.push_back({pipeline, handle, mesh, mat, i, section, lod});
        }
    }
    std::sort(list.begin(), list.end(), [](const DrawItem& a, const DrawItem& b) {
        return std::tie(a.pipeline, a.handle, a.mesh, a.lod, a.instance, a.section) <
               std::tie(b.pipeline, b.handle, b.mesh, b.lod, b.instance, b.section);
    });
}

void VulkanDeferredRenderer::ReleaseMaterial(MaterialHandle material) {
    ++m_contentRevision;
    m_materials->Release(material);
}

MeshHandle VulkanDeferredRenderer::PrimitiveMesh(MeshPrimitive primitive) const {
    const u32 i = static_cast<u32>(primitive);
    return i < kPrimitiveCount ? m_primitiveMeshes[i] : m_primitiveMeshes[0];
}

MaterialHandle VulkanDeferredRenderer::SectionMaterial(const SceneInstance& instance,
                                                       u32 section) {
    // Section s uses slot s; sections past the slot array reuse the last slot;
    // sections past the instance's count use the Default Material.
    if (section >= std::max(instance.sectionCount, 1u)) return kDefaultMaterialHandle;
    return instance.sectionMaterials[std::min(section, kMaxSectionMaterials - 1)];
}

const GpuMesh* VulkanDeferredRenderer::ResolveMesh(const SceneInstance& instance) const {
    if (instance.mesh != kInvalidHandle) {
        if (const GpuMesh* mesh = m_meshes->Get(instance.mesh)) return mesh;
    }
    return m_meshes->Get(PrimitiveMesh(instance.primitive));
}

bool VulkanDeferredRenderer::Initialize(int32_t width, int32_t height) {
    if (m_initialized) {
        LUMA_LOG_WARN("VulkanDeferredRenderer", "Already initialized");
        return true;
    }

    if (width <= 0 || height <= 0) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Invalid dimensions {}x{}",
                       width, height);
        return false;
    }

    LUMA_LOG_INFO("VulkanDeferredRenderer",
                  "Initializing deferred renderer ({}x{})", width, height);

    if (!CreateCommandPool()) return false;
    
    // Create fence for command buffer synchronization
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (auto& fence : m_fences) if (vkCreateFence(m_device, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create fence");
        return false;
    }
    
    // Allocate command buffer
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = kFrameSlots;
    
    if (vkAllocateCommandBuffers(m_device, &allocInfo, m_commands.data()) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to allocate command buffer");
        return false;
    }
    
    if (!CreateGBuffer(width, height)) return false;
    if (!CreateShadowResources()) return false;
    // Sky light must exist before the lighting descriptor set references it.
    m_skyLight = std::make_unique<VulkanSkyLight>(m_physicalDevice, m_device, m_shaderDir);
    if (!m_skyLight->IsValid()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Sky light capture failed to initialize");
        return false;
    }
    // Eye adaptation meters the HDR light buffer; must exist before the bloom
    // composite descriptor (which binds its exposure buffer) is written.
    m_eyeAdaptation = std::make_unique<VulkanEyeAdaptation>(
        m_physicalDevice, m_device, m_shaderDir, m_gBuffer.lightAccum.view,
        m_gBuffer.sampler);
    if (!m_eyeAdaptation->IsValid()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Eye adaptation failed to initialize");
        return false;
    }
    if (m_useEnvironment && m_environmentPath.empty()) {
        m_environmentPath = RenderPaths::ContentRoot() + "/skybox/braustuble_alley_2k.hdr";
    }
    if (!CreateEnvironmentTexture(m_useEnvironment ? m_environmentPath : std::string{})) {
        LUMA_LOG_WARN("VulkanDeferredRenderer",
                      "HDR environment unavailable; using fallback sky");
    }
    if (!CreateUBOs()) return false;
    if (!CreateLayouts()) return false;
    if (!CreateDescriptorSets()) return false;
    if (!CreatePipelines(m_shaderDir)) return false;
    if (!CreateFXAAPass()) return false;
    // The bloom chain also hosts the final tone-mapping composite. Don't fail
    // the renderer without it (the viewport stays usable, just untonemapped),
    // but report it loudly: the image will be wrong.
    if (!CreateBloomResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer",
                       "Post-process (bloom/tone-map) init failed; viewport "
                       "will show untonemapped HDR");
        DestroyBloomResources();
        m_bloomEnabled = false;
    }

    PointFXAAAt(m_bloomEnabled ? m_bloomCompositeOutput.view : m_gBuffer.lightAccum.view);

    // TAA is optional: if it fails to initialize, the viewport simply keeps
    // FXAA (TAA stays unavailable). Never fail the renderer over it.
    if (!CreateTaaResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "TAA init failed; temporal AA unavailable");
        DestroyTaaResources();
    }

    // SSAO is optional too; on failure lighting keeps the 1.0 fallback AO.
    if (!CreateSsaoResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "SSAO init failed; ambient occlusion unavailable");
        DestroySsaoResources();
    }
    // Clustered lighting compute passes. On failure, clusters stay empty (the
    // deferred pass then lights nothing from the SSBO — the sun/IBL still work).
    if (!CreateClusterResources(m_shaderDir)) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Clustered lighting init failed; punctual lights disabled");
        DestroyClusterResources();
    }
    if (!CreateLumeXResources()) {
        LUMA_LOG_WARN("VulkanDeferredRenderer", "LumeX particle pipeline init failed; particles disabled");
        DestroyLumeXResources();
    }
    if (m_lumexPipeline && !CreateFluidResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Fluid GPU pipeline init failed");
        DestroyFluidResources();
    }
    // Rebind the lighting set's SSAO slot (binding 11) now the target exists.
    for (u32 slot = 0; slot < kFrameSlots; ++slot) UpdateLightingSet(slot);

    // Editor ground grid: 1-sample targets matching the deferred pass formats.
    m_gridPass = std::make_unique<VulkanGridPass>(
        m_physicalDevice, m_device, m_shaderDir, VK_SAMPLE_COUNT_1_BIT,
        kLightFormat, kDepthFormat);
    // Editor overlay (transform gizmo), drawn onto the final display image.
    m_overlayPass = std::make_unique<VulkanOverlayLinePass>(
        m_physicalDevice, m_device, m_shaderDir, kLightFormat);
    // Depth-tested world lines (SceneView::lines, e.g. DebugDraw).
    m_depthLinePass = std::make_unique<VulkanOverlayLinePass>(
        m_physicalDevice, m_device, m_shaderDir, kLightFormat, kDepthFormat);
    m_overlaySurfacePass = std::make_unique<VulkanOverlaySurfacePass>(
        m_physicalDevice, m_device, m_shaderDir, kLightFormat, kDepthFormat);
    // Selection outline over the final image (sized to the viewport).
    m_selectionPass = std::make_unique<VulkanSelectionOutlinePass>(
        m_physicalDevice, m_device, m_shaderDir, static_cast<u32>(width),
        static_cast<u32>(height), kLightFormat);
    RegisterMaterialTargets();

    // Register the FXAA-resolved texture with the UI pass (the viewport
    // displays this instead of the raw light accumulation buffer).
    if (m_textureHandle == 0) {
        m_textureHandle = m_uiPass.RegisterExternalTexture(
            DisplayAttachment().view);
    } else {
        m_uiPass.UpdateExternalTexture(m_textureHandle,
                                       DisplayAttachment().view);
    }
    m_registeredLightView = DisplayAttachment().view;

    m_initialized = true;
    LUMA_LOG_INFO("VulkanDeferredRenderer",
                  "Initialized successfully (GBuffer: {}x{})", width, height);
    return true;
}

void VulkanDeferredRenderer::Cleanup() {
    if (!m_initialized && m_commandPool == VK_NULL_HANDLE) return;

    if (m_commandPool) {
        vkDeviceWaitIdle(m_device);
    }

    m_nrd.reset();
    m_luminiteRays.reset();
    m_denoiseInputs.reset();
    m_lumeniteHardware.reset();
    m_gridPass.reset();
    m_overlayPass.reset();
    m_selectionPass.reset();
    m_skyLight.reset();
    DestroyBloomResources();
    m_eyeAdaptation.reset();
    DestroyTaaResources();
    DestroySsaoResources();
    DestroyFXAAPass();
    DestroyEnvironmentTexture();
    for (auto& ubo : m_lightingUBOs) DestroyBuffer(m_device, ubo);
    for (auto& buf : m_lightBuffers)
        if (buf.buffer) DestroyBuffer(m_device, buf);
    for (auto& buf : m_lumeniteProbeBuffers)
        if (buf.buffer) DestroyBuffer(m_device, buf);
    for (u32 s = 0; s < kFrameSlots; ++s) {
        if (m_clusterAabb[s].buffer) DestroyBuffer(m_device, m_clusterAabb[s]);
        if (m_clusterCounts[s].buffer) DestroyBuffer(m_device, m_clusterCounts[s]);
        if (m_clusterIndex[s].buffer) DestroyBuffer(m_device, m_clusterIndex[s]);
        if (m_clusterCullUBO[s].buffer) DestroyBuffer(m_device, m_clusterCullUBO[s]);
        if (m_clusterInfoUBO[s].buffer) DestroyBuffer(m_device, m_clusterInfoUBO[s]);
    }
    DestroyClusterResources();
    m_ocean.reset();
    m_shallowWater.reset();
    DestroyFluidResources();
    DestroyLumeXResources();
    DestroyShadowResources();

    if (m_lightingPipeline)
        vkDestroyPipeline(m_device, m_lightingPipeline, nullptr);
    if (m_lightingLayout)
        vkDestroyPipelineLayout(m_device, m_lightingLayout, nullptr);
    m_lightingPipeline = VK_NULL_HANDLE;
    m_lightingLayout = VK_NULL_HANDLE;

    if (m_lightingPool)
        vkDestroyDescriptorPool(m_device, m_lightingPool, nullptr);
    if (m_lightingSetLayout)
        vkDestroyDescriptorSetLayout(m_device, m_lightingSetLayout, nullptr);
    m_lightingPool = VK_NULL_HANDLE;
    m_lightingSetLayout = VK_NULL_HANDLE;

    for (auto& fence : m_fences) {
        if (fence) vkDestroyFence(m_device, fence, nullptr);
        fence = VK_NULL_HANDLE;
    }

    DestroyGBufferTargets();
    if (m_gBuffer.renderPass) vkDestroyRenderPass(m_device, m_gBuffer.renderPass, nullptr);
    if (m_gBuffer.lightingRenderPass) vkDestroyRenderPass(m_device, m_gBuffer.lightingRenderPass, nullptr);
    m_gBuffer.renderPass = m_gBuffer.lightingRenderPass = VK_NULL_HANDLE;
    if (m_gBuffer.sampler)
        vkDestroySampler(m_device, m_gBuffer.sampler, nullptr);
    m_gBuffer.sampler = VK_NULL_HANDLE;

    if (m_commandPool)
        vkDestroyCommandPool(m_device, m_commandPool, nullptr);
    m_commandBuffer = VK_NULL_HANDLE;
    m_commandPool = VK_NULL_HANDLE;

    m_initialized = false;
    m_gBufferInitialized = false;
}

bool VulkanDeferredRenderer::CreateCommandPool() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = m_graphicsQueueFamilyIndex;

    if (vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create command pool");
        return false;
    }

    return true;
}

void VulkanDeferredRenderer::DestroyGBufferTargets() {
    if (m_gBuffer.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(m_device, m_gBuffer.framebuffer, nullptr);
        m_gBuffer.framebuffer = VK_NULL_HANDLE;
    }
    if (m_gBuffer.lightingFramebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(m_device, m_gBuffer.lightingFramebuffer, nullptr);
        m_gBuffer.lightingFramebuffer = VK_NULL_HANDLE;
    }

    DestroyAttachment(m_gBuffer.lightAccum);
    DestroyAttachment(m_gBuffer.depth);
    DestroyAttachment(m_gBuffer.depthCopy);
    DestroyAttachment(m_gBuffer.material);
    DestroyAttachment(m_gBuffer.normal);
    DestroyAttachment(m_gBuffer.albedo);
    DestroyAttachment(m_gBuffer.emissive);
    DestroyAttachment(m_gBuffer.custom);
    DestroyAttachment(m_gBuffer.sceneColor);
    DestroyAttachment(m_gBuffer.fluidDensity);
    DestroyAttachment(m_gBuffer.fluidDepth);
    DestroyAttachment(m_gBuffer.ppInput);
    if (m_denoiseInputs) m_denoiseInputs->Release();
    if (m_luminiteRays) m_luminiteRays->Release();
    if (m_nrd) m_nrd->Release();

    m_gBufferInitialized = false;
}

bool VulkanDeferredRenderer::CreateGBuffer(int32_t width, int32_t height) {
    m_gBuffer.width = width;
    m_gBuffer.height = height;

    // Create MRT attachments
    if (!CreateAttachment(kAlbedoFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.albedo)) {
        return false;
    }
    if (!CreateAttachment(kEmissiveFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.emissive)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_R16G16B16A16_SFLOAT,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.normal)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.material)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.custom)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_D32_SFLOAT,
                          VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          &m_gBuffer.depth)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          &m_gBuffer.depthCopy)) {
        return false;
    }
    // HDR light accumulation (scene-referred linear radiance).
    if (!CreateAttachment(kLightFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          &m_gBuffer.lightAccum)) {
        return false;
    }
    // Its copy for refraction (translucent materials read what is behind them).
    if (!CreateAttachment(kLightFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          &m_gBuffer.sceneColor)) {
        return false;
    }
    if (!CreateAttachment(kLightFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                          &m_gBuffer.fluidDensity)) {
        return false;
    }
    if (!CreateAttachment(VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                                    VK_IMAGE_USAGE_STORAGE_BIT,
                          &m_gBuffer.fluidDepth)) {
        return false;
    }
    // Post Process Input 0 for post-process materials.
    if (!CreateAttachment(kLightFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          &m_gBuffer.ppInput)) {
        return false;
    }

    if (!m_gBuffer.renderPass && !CreateRenderPass()) return false;
    if (!CreateFramebuffer()) return false;
    if (!m_gBuffer.lightingRenderPass && !CreateLightingRenderPass()) return false;
    if (!CreateLightingFramebuffer()) return false;
    if (!m_gBuffer.sampler && !CreateSampler()) return false;
    // NRD inputs follow the render resolution. Failure only disables the
    // per-pixel RT layer (Record skips without targets), not the viewport.
    if (m_denoiseInputs &&
        !m_denoiseInputs->Resize(static_cast<u32>(width), static_cast<u32>(height),
                                 {m_gBuffer.depth.view, m_gBuffer.normal.view, m_gBuffer.sampler})) {
        LUMA_LOG_WARN("Luminite", "NRD input targets unavailable at {}x{}", width, height);
    }
    if (m_luminiteRays &&
        !m_luminiteRays->Resize(static_cast<u32>(width), static_cast<u32>(height),
                                {m_gBuffer.depth.view, m_gBuffer.normal.view, m_gBuffer.sampler})) {
        LUMA_LOG_WARN("Luminite", "Final-gather target unavailable at {}x{}", width, height);
    }
    if (m_nrd && !m_nrd->Resize(static_cast<u32>(width), static_cast<u32>(height))) {
        LUMA_LOG_WARN("Luminite", "NRD resources unavailable at {}x{}", width, height);
    }

    return true;
}

bool VulkanDeferredRenderer::CreateRenderPass() {
    // MRT attachments: base color, normal, material, emissive, custom data, depth
    std::array<VkAttachmentDescription, 6> attachments{};

    // Base color + shading model
    attachments[0].format = kAlbedoFormat;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Normal
    attachments[1].format = VK_FORMAT_R16G16B16A16_SFLOAT;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Material
    attachments[2].format = VK_FORMAT_R8G8B8A8_UNORM;
    attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[2].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[2].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Emissive radiance
    attachments[3].format = kEmissiveFormat;
    attachments[3].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[3].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[3].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[3].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[3].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[3].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[3].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Shading-model custom data (RT4)
    attachments[4] = attachments[2];

    // Depth
    attachments[5].format = VK_FORMAT_D32_SFLOAT;
    attachments[5].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[5].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[5].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[5].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[5].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[5].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    attachments[5].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    std::array<VkAttachmentReference, 5> colorReferences{};
    colorReferences[0].attachment = 0; // albedo
    colorReferences[0].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorReferences[1].attachment = 1; // normal
    colorReferences[1].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorReferences[2].attachment = 2; // material
    colorReferences[2].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorReferences[3].attachment = 3; // emissive
    colorReferences[3].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorReferences[4].attachment = 4; // custom data
    colorReferences[4].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthReference{};
    depthReference.attachment = 5;
    depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pColorAttachments = colorReferences.data();
    subpass.colorAttachmentCount = static_cast<uint32_t>(colorReferences.size());
    subpass.pDepthStencilAttachment = &depthReference;

    // Subpass dependencies
    std::array<VkSubpassDependency, 2> dependencies{};

    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_MEMORY_READ_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.pAttachments = attachments.data();
    renderPassInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
    renderPassInfo.pDependencies = dependencies.data();

    if (vkCreateRenderPass(m_device, &renderPassInfo, nullptr, &m_gBuffer.renderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create render pass");
        return false;
    }

    return true;
}

bool VulkanDeferredRenderer::CreateLightingRenderPass() {
    VkAttachmentDescription attachment{};
    attachment.format = kLightFormat;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &attachment;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    return vkCreateRenderPass(m_device, &info, nullptr,
                              &m_gBuffer.lightingRenderPass) == VK_SUCCESS;
}

bool VulkanDeferredRenderer::CreateLightingFramebuffer() {
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = m_gBuffer.lightingRenderPass;
    info.attachmentCount = 1;
    info.pAttachments = &m_gBuffer.lightAccum.view;
    info.width = static_cast<u32>(m_gBuffer.width);
    info.height = static_cast<u32>(m_gBuffer.height);
    info.layers = 1;
    return vkCreateFramebuffer(m_device, &info, nullptr,
                               &m_gBuffer.lightingFramebuffer) == VK_SUCCESS;
}

bool VulkanDeferredRenderer::CreateAttachment(VkFormat format, VkImageUsageFlags usage,
                          Attachment* attachment, i32 width, i32 height) {
    // Non-positive extent = full viewport (G-Buffer) size.
    const i32 w = width > 0 ? width : m_gBuffer.width;
    const i32 h = height > 0 ? height : m_gBuffer.height;
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<u32>(w);
    imageInfo.extent.height = static_cast<u32>(h);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(m_device, &imageInfo, nullptr, &attachment->image) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create image");
        return false;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(m_device, attachment->image, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_physicalDevice, memRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (vkAllocateMemory(m_device, &allocInfo, nullptr, &attachment->memory) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to allocate image memory");
        vkDestroyImage(m_device, attachment->image, nullptr);
        return false;
    }

    vkBindImageMemory(m_device, attachment->image, attachment->memory, 0);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = attachment->image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    if (format == VK_FORMAT_D32_SFLOAT) {
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    }

    if (vkCreateImageView(m_device, &viewInfo, nullptr, &attachment->view) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create image view");
        return false;
    }

    attachment->format = format;
    return true;
}

void VulkanDeferredRenderer::DestroyAttachment(Attachment& attachment) {
    if (attachment.view != VK_NULL_HANDLE) {
        vkDestroyImageView(m_device, attachment.view, nullptr);
        attachment.view = VK_NULL_HANDLE;
    }
    if (attachment.image != VK_NULL_HANDLE) {
        vkDestroyImage(m_device, attachment.image, nullptr);
        attachment.image = VK_NULL_HANDLE;
    }
    if (attachment.memory != VK_NULL_HANDLE) {
        vkFreeMemory(m_device, attachment.memory, nullptr);
        attachment.memory = VK_NULL_HANDLE;
    }
}

bool VulkanDeferredRenderer::CreateFramebuffer() {
    std::array<VkImageView, 6> attachments{};
    attachments[0] = m_gBuffer.albedo.view;
    attachments[1] = m_gBuffer.normal.view;
    attachments[2] = m_gBuffer.material.view;
    attachments[3] = m_gBuffer.emissive.view;
    attachments[4] = m_gBuffer.custom.view;
    attachments[5] = m_gBuffer.depth.view;

    VkFramebufferCreateInfo fbufInfo{};
    fbufInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbufInfo.renderPass = m_gBuffer.renderPass;
    fbufInfo.pAttachments = attachments.data();
    fbufInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    fbufInfo.width = m_gBuffer.width;
    fbufInfo.height = m_gBuffer.height;
    fbufInfo.layers = 1;

    if (vkCreateFramebuffer(m_device, &fbufInfo, nullptr, &m_gBuffer.framebuffer) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create framebuffer");
        return false;
    }

    return true;
}

bool VulkanDeferredRenderer::CreateSampler() {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;

    if (vkCreateSampler(m_device, &samplerInfo, nullptr, &m_gBuffer.sampler) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create sampler");
        return false;
    }

    return true;
}

bool VulkanDeferredRenderer::CreateEnvironmentTexture(const std::string& path) {
    // Equirectangular HDR (.hdr / .exr / LDR) -> RGBA16F with a full mip
    // chain: lighting samples mip 0, the background a blurred mip.
    u32 width = 1, height = 1;
    std::vector<u16> pixels;
    if (!path.empty()) {
        std::string error;
        if (auto image = Import::DecodeImageFile(path, &error)) {
            width = image->width;
            height = image->height;
            pixels.resize(static_cast<size_t>(width) * height * 4);
            for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i) {
                for (int c = 0; c < 3; ++c) {
                    // Preserve scene-linear HDR values for material illumination.
                    const f32 v = image->isFloat ? image->pixelsF[i * 4 + c]
                                                 : std::pow(image->pixels8[i * 4 + c] / 255.0f, 2.2f);
                    pixels[i * 4 + c] = FloatToHalf(std::max(v, 0.0f));
                }
                pixels[i * 4 + 3] = FloatToHalf(1.0f);
            }
        } else {
            LUMA_LOG_WARN("VulkanDeferredRenderer", "Failed to load HDR environment {}: {}", path, error);
        }
    }
    if (pixels.empty()) {
        width = height = 1;
        pixels = {FloatToHalf(0.12f), FloatToHalf(0.15f), FloatToHalf(0.20f), FloatToHalf(1.0f)};
    }
    u32 mips = 1;
    while ((std::max(width, height) >> mips) > 0) ++mips;
    m_environmentMips = mips;

    const VkDeviceSize imageSize = pixels.size() * sizeof(u16);
    GpuBuffer staging = CreateBuffer(
        m_physicalDevice, m_device, imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        true);
    if (staging.buffer == VK_NULL_HANDLE) return false;
    std::memcpy(staging.mapped, pixels.data(), static_cast<size_t>(imageSize));

    VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    imageInfo.extent = {width, height, 1};
    imageInfo.mipLevels = mips;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateImage(m_device, &imageInfo, nullptr, &m_environmentImage) != VK_SUCCESS) {
        DestroyBuffer(m_device, staging);
        return false;
    }

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(m_device, m_environmentImage, &requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = FindMemoryType(
        m_physicalDevice, requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &allocation, nullptr,
                         &m_environmentMemory) != VK_SUCCESS) {
        DestroyBuffer(m_device, staging);
        DestroyEnvironmentTexture();
        return false;
    }
    vkBindImageMemory(m_device, m_environmentImage, m_environmentMemory, 0);

    VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_commandPool);
    auto barrier = [&](u32 mip, u32 count, VkImageLayout from, VkImageLayout to, VkAccessFlags src,
                       VkAccessFlags dst, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_environmentImage;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, mip, count, 0, 1};
        b.srcAccessMask = src;
        b.dstAccessMask = dst;
        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    barrier(0, mips, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {width, height, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, m_environmentImage,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    // Mip chain by successive linear blits (box-ish downsample = blur).
    i32 mw = static_cast<i32>(width), mh = static_cast<i32>(height);
    for (u32 mip = 1; mip < mips; ++mip) {
        barrier(mip - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);
        const i32 nw = std::max(mw / 2, 1), nh = std::max(mh / 2, 1);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip - 1, 0, 1};
        blit.srcOffsets[1] = {mw, mh, 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, 1};
        blit.dstOffsets[1] = {nw, nh, 1};
        vkCmdBlitImage(cmd, m_environmentImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_environmentImage,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        mw = nw;
        mh = nh;
    }
    if (mips > 1) {
        barrier(0, mips - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    barrier(mips - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    EndOneTimeCommands(m_device, m_commandPool, m_graphicsQueue, cmd);
    DestroyBuffer(m_device, staging);

    VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewInfo.image = m_environmentImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1};
    if (vkCreateImageView(m_device, &viewInfo, nullptr,
                          &m_environmentView) != VK_SUCCESS) {
        DestroyEnvironmentTexture();
        return false;
    }

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = VK_FILTER_LINEAR;
    sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.maxLod = static_cast<f32>(mips - 1);
    if (vkCreateSampler(m_device, &sampler, nullptr,
                        &m_environmentSampler) != VK_SUCCESS) {
        DestroyEnvironmentTexture();
        return false;
    }
    return true;
}

void VulkanDeferredRenderer::DestroyEnvironmentTexture() {
    if (m_environmentSampler) vkDestroySampler(m_device, m_environmentSampler, nullptr);
    if (m_environmentView) vkDestroyImageView(m_device, m_environmentView, nullptr);
    if (m_environmentImage) vkDestroyImage(m_device, m_environmentImage, nullptr);
    if (m_environmentMemory) vkFreeMemory(m_device, m_environmentMemory, nullptr);
    m_environmentSampler = VK_NULL_HANDLE;
    m_environmentView = VK_NULL_HANDLE;
    m_environmentImage = VK_NULL_HANDLE;
    m_environmentMemory = VK_NULL_HANDLE;
}

// --- FXAA Anti-Aliasing Pass ------------------------------------------------
// Reads from lightAccum (the lit, tone-mapped scene) and writes to a resolved
// texture that is registered with the UI pass. FXAA smooths geometry edges
// and texture seams without the cost of multi-sample rendering.

bool VulkanDeferredRenderer::CreateFXAATarget() {
    // 1. Create the resolved output texture (same format/size as lightAccum)
    // Transfer source: ReadFinalImage copies it back (thumbnails, captures).
    if (!CreateAttachment(kLightFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          &m_fxaaResolved)) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create FXAA resolved texture");
        return false;
    }

    // 3. Create the FXAA framebuffer (single output attachment)
    VkFramebufferCreateInfo fboInfo{};
    fboInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fboInfo.renderPass = m_fxaaRenderPass;
    fboInfo.attachmentCount = 1;
    fboInfo.pAttachments = &m_fxaaResolved.view;
    fboInfo.width = static_cast<u32>(m_gBuffer.width);
    fboInfo.height = static_cast<u32>(m_gBuffer.height);
    fboInfo.layers = 1;
    if (vkCreateFramebuffer(m_device, &fboInfo, nullptr, &m_fxaaFramebuffer) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create FXAA framebuffer");
        return false;
    }

    return true;
}

bool VulkanDeferredRenderer::CreateFXAAPass() {
    // 2. Create a simple single-attachment render pass (color output only)
    //    lightAccum is transitioned to SHADER_READ before this pass, then
    //    sampled as a combined image sampler (not a subpass input attachment).
    VkAttachmentDescription colorAtt{};
    colorAtt.format = kLightFormat;
    colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &colorAtt;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dep;
    if (vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_fxaaRenderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create FXAA render pass");
        return false;
    }

    if (!CreateFXAATarget()) return false;

    // 4. Descriptor set layout (combined image sampler + push constants)
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslInfo{};
    dslInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslInfo.bindingCount = 1;
    dslInfo.pBindings = &binding;
    vkCreateDescriptorSetLayout(m_device, &dslInfo, nullptr, &m_fxaaSetLayout);

    // 5. Create pipeline layout
    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(Math::Vec2);
    VkPipelineLayoutCreateInfo plInfo{};
    plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &m_fxaaSetLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pushRange;
    vkCreatePipelineLayout(m_device, &plInfo, nullptr, &m_fxaaLayout);

    // 7. Create descriptor pool + set
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_fxaaPool);

    VkDescriptorSetAllocateInfo setAlloc{};
    setAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setAlloc.descriptorPool = m_fxaaPool;
    setAlloc.descriptorSetCount = 1;
    setAlloc.pSetLayouts = &m_fxaaSetLayout;
    vkAllocateDescriptorSets(m_device, &setAlloc, &m_fxaaSet);

    PointFXAAAt(m_gBuffer.lightAccum.view);

    // 7. Create FXAA pipeline (fullscreen triangle, no vertex input)
    VkShaderModule vertMod = LoadShaderModule(m_device, m_shaderDir + "/deferred_lighting.vert.spv");
    VkShaderModule fragMod = LoadShaderModule(m_device, m_shaderDir + "/fxaa.frag.spv");
    if (!vertMod || !fragMod) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to load FXAA shaders");
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertMod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragMod;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vin{};
    vin.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;

    VkFormat colorFmt = kLightFormat;
    VkPipelineRenderingCreateInfo ri{};
    ri.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &colorFmt;

    VkGraphicsPipelineCreateInfo gpInfo{};
    gpInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpInfo.pNext = &ri;
    gpInfo.stageCount = 2;
    gpInfo.pStages = stages;
    gpInfo.pVertexInputState = &vin;
    gpInfo.pInputAssemblyState = &ia;
    gpInfo.pViewportState = &vp;
    gpInfo.pRasterizationState = &rs;
    gpInfo.pMultisampleState = &ms;
    gpInfo.pDepthStencilState = &ds;
    gpInfo.pColorBlendState = &cb;
    gpInfo.pDynamicState = &dyn;
    gpInfo.layout = m_fxaaLayout;
    gpInfo.renderPass = m_fxaaRenderPass;
    if (vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gpInfo, nullptr, &m_fxaaPipeline) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create FXAA pipeline");
        m_fxaaPipeline = VK_NULL_HANDLE;
    }
    vkDestroyShaderModule(m_device, vertMod, nullptr);
    vkDestroyShaderModule(m_device, fragMod, nullptr);

    LUMA_LOG_INFO("VulkanDeferredRenderer", "FXAA pass created");
    return true;
}

void VulkanDeferredRenderer::DestroyFXAAPass() {
    if (m_fxaaPipeline) vkDestroyPipeline(m_device, m_fxaaPipeline, nullptr);
    if (m_fxaaLayout) vkDestroyPipelineLayout(m_device, m_fxaaLayout, nullptr);
    if (m_fxaaPool) vkDestroyDescriptorPool(m_device, m_fxaaPool, nullptr);
    if (m_fxaaSetLayout) vkDestroyDescriptorSetLayout(m_device, m_fxaaSetLayout, nullptr);
    if (m_fxaaFramebuffer) vkDestroyFramebuffer(m_device, m_fxaaFramebuffer, nullptr);
    if (m_fxaaRenderPass) vkDestroyRenderPass(m_device, m_fxaaRenderPass, nullptr);
    DestroyAttachment(m_fxaaResolved);
    m_fxaaPipeline = VK_NULL_HANDLE;
    m_fxaaLayout = VK_NULL_HANDLE;
    m_fxaaPool = VK_NULL_HANDLE;
    m_fxaaSetLayout = VK_NULL_HANDLE;
    m_fxaaFramebuffer = VK_NULL_HANDLE;
    m_fxaaRenderPass = VK_NULL_HANDLE;
    m_fxaaSet = VK_NULL_HANDLE;
}

void VulkanDeferredRenderer::PointFXAAAt(VkImageView sourceView) {
    if (m_fxaaSet == VK_NULL_HANDLE || sourceView == VK_NULL_HANDLE ||
        m_gBuffer.sampler == VK_NULL_HANDLE) {
        return;
    }
    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = sourceView;
    imageInfo.sampler = m_gBuffer.sampler;
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = m_fxaaSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
}

// --- TAA (temporal anti-aliasing) -------------------------------------------
namespace {
// Must match taa_resolve.frag's TaaParams (std140).
struct TaaGpuParams {
    Math::Mat4 invCurViewProj;
    Math::Mat4 prevViewProj;
    float resolution[2];
    float historyWeight;
    float hasHistory;
};
}  // namespace

bool VulkanDeferredRenderer::CreateTaaResources() {
    const u32 w = static_cast<u32>(m_gBuffer.width);
    const u32 h = static_cast<u32>(m_gBuffer.height);

    for (auto& hist : m_taaHistory) {
        if (!CreateAttachment(kLightFormat,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                              &hist)) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create TAA history target");
            return false;
        }
    }

    // Render pass: single HDR color attachment, result sampled next frame.
    VkAttachmentDescription colorAtt{};
    colorAtt.format = kLightFormat;
    colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;  // fully overwritten
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo rpInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &colorAtt;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dep;
    if (vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_taaRenderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create TAA render pass");
        return false;
    }

    for (u32 i = 0; i < 2; ++i) {
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fb.renderPass = m_taaRenderPass;
        fb.attachmentCount = 1;
        fb.pAttachments = &m_taaHistory[i].view;
        fb.width = w;
        fb.height = h;
        fb.layers = 1;
        if (vkCreateFramebuffer(m_device, &fb, nullptr, &m_taaFBO[i]) != VK_SUCCESS) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create TAA framebuffer");
            return false;
        }
    }

    // Descriptor set layout: 3 sampled images (current/history/depth) + 1 UBO.
    VkDescriptorSetLayoutBinding binds[4]{};
    for (u32 i = 0; i < 3; ++i) {
        binds[i].binding = i;
        binds[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binds[i].descriptorCount = 1;
        binds[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    binds[3].binding = 3;
    binds[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binds[3].descriptorCount = 1;
    binds[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dslInfo.bindingCount = 4;
    dslInfo.pBindings = binds;
    if (vkCreateDescriptorSetLayout(m_device, &dslInfo, nullptr, &m_taaSetLayout) != VK_SUCCESS) return false;

    VkPipelineLayoutCreateInfo plInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &m_taaSetLayout;
    if (vkCreatePipelineLayout(m_device, &plInfo, nullptr, &m_taaLayout) != VK_SUCCESS) return false;

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * kFrameSlots};
    poolSizes[1] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFrameSlots};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = kFrameSlots;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_taaPool) != VK_SUCCESS) return false;

    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = m_taaPool;
        a.descriptorSetCount = 1;
        a.pSetLayouts = &m_taaSetLayout;
        if (vkAllocateDescriptorSets(m_device, &a, &m_taaSets[s]) != VK_SUCCESS) return false;
        m_taaUBOs[s] = CreateBuffer(m_physicalDevice, m_device, sizeof(TaaGpuParams),
                                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!m_taaUBOs[s].mapped) return false;
    }

    VkShaderModule vert = LoadShaderModule(m_device, m_shaderDir + "/deferred_lighting.vert.spv");
    VkShaderModule frag = LoadShaderModule(m_device, m_shaderDir + "/taa_resolve.frag.spv");
    if (!vert || !frag) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to load TAA shaders");
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo dss{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                        VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vin;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &dss;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = m_taaLayout;
    gp.renderPass = m_taaRenderPass;
    VkResult pr = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr, &m_taaPipeline);
    vkDestroyShaderModule(m_device, vert, nullptr);
    vkDestroyShaderModule(m_device, frag, nullptr);
    if (pr != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create TAA pipeline");
        m_taaPipeline = VK_NULL_HANDLE;
        return false;
    }

    m_taaHasHistory = false;
    m_taaIndex = 0;
    m_hasPrevViewProj = false;
    LUMA_LOG_INFO("VulkanDeferredRenderer", "TAA pass created");
    return true;
}

void VulkanDeferredRenderer::DestroyTaaResources() {
    if (m_taaPipeline) vkDestroyPipeline(m_device, m_taaPipeline, nullptr);
    if (m_taaLayout) vkDestroyPipelineLayout(m_device, m_taaLayout, nullptr);
    if (m_taaPool) vkDestroyDescriptorPool(m_device, m_taaPool, nullptr);
    if (m_taaSetLayout) vkDestroyDescriptorSetLayout(m_device, m_taaSetLayout, nullptr);
    for (auto& fb : m_taaFBO) {
        if (fb) vkDestroyFramebuffer(m_device, fb, nullptr);
        fb = VK_NULL_HANDLE;
    }
    if (m_taaRenderPass) vkDestroyRenderPass(m_device, m_taaRenderPass, nullptr);
    for (auto& hist : m_taaHistory) DestroyAttachment(hist);
    for (auto& ubo : m_taaUBOs) {
        if (ubo.buffer) DestroyBuffer(m_device, ubo);
    }
    m_taaPipeline = VK_NULL_HANDLE;
    m_taaLayout = VK_NULL_HANDLE;
    m_taaPool = VK_NULL_HANDLE;
    m_taaSetLayout = VK_NULL_HANDLE;
    m_taaRenderPass = VK_NULL_HANDLE;
    m_taaSets = {};
    m_taaHasHistory = false;
    m_hasPrevViewProj = false;
}

void VulkanDeferredRenderer::RecordTaa(const Renderer2::DeferredSceneView& scene) {
    const u32 cur = m_taaIndex;
    const u32 prev = 1u - cur;
    const u32 w = static_cast<u32>(m_gBuffer.width);
    const u32 h = static_cast<u32>(m_gBuffer.height);

    auto barrier = [&](VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
                       VkAccessFlags srcA, VkAccessFlags dstA, VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {aspect, 0, 1, 0, 1};
        b.srcAccessMask = srcA;
        b.dstAccessMask = dstA;
        vkCmdPipelineBarrier(m_commandBuffer, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };

    // First TAA frame (or post-resize): make the history we would sample valid.
    if (!m_taaHasHistory) {
        barrier(m_taaHistory[prev].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }

    // Upload reprojection matrices (un-jittered) + params for this frame slot.
    TaaGpuParams params{};
    params.invCurViewProj = Math::Inverse(scene.viewProjectionMatrix);
    params.prevViewProj = m_hasPrevViewProj ? m_prevViewProj : scene.viewProjectionMatrix;
    params.resolution[0] = static_cast<float>(w);
    params.resolution[1] = static_cast<float>(h);
    params.historyWeight = 0.9f;
    params.hasHistory = m_taaHasHistory ? 1.0f : 0.0f;
    std::memcpy(m_taaUBOs[m_frameSlot].mapped, &params, sizeof(params));

    // Bind current scene (lightAccum), reprojected history, depth, and the UBO.
    VkDescriptorImageInfo imgs[3]{};
    imgs[0] = {m_gBuffer.sampler, m_gBuffer.lightAccum.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imgs[1] = {m_gBuffer.sampler, m_taaHistory[prev].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imgs[2] = {m_gBuffer.sampler, m_gBuffer.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo buf{m_taaUBOs[m_frameSlot].buffer, 0, sizeof(TaaGpuParams)};
    VkWriteDescriptorSet writes[4]{};
    for (u32 i = 0; i < 3; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_taaSets[m_frameSlot];
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[3].dstSet = m_taaSets[m_frameSlot];
    writes[3].dstBinding = 3;
    writes[3].descriptorCount = 1;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[3].pBufferInfo = &buf;
    vkUpdateDescriptorSets(m_device, 4, writes, 0, nullptr);

    // Resolve into history[cur].
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass = m_taaRenderPass;
    rp.framebuffer = m_taaFBO[cur];
    rp.renderArea.extent = {w, h};
    vkCmdBeginRenderPass(m_commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0, 0, static_cast<f32>(w), static_cast<f32>(h), 0, 1};
    const VkRect2D scissor{{0, 0}, {w, h}};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_taaPipeline);
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_taaLayout, 0, 1,
                            &m_taaSets[m_frameSlot], 0, nullptr);
    vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
    vkCmdEndRenderPass(m_commandBuffer);  // history[cur] -> SHADER_READ_ONLY

    // Copy the resolved result back over lightAccum so the post chain is unchanged.
    barrier(m_taaHistory[cur].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkImageCopy copy{};
    copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.dstSubresource = copy.srcSubresource;
    copy.extent = {w, h, 1};
    vkCmdCopyImage(m_commandBuffer, m_taaHistory[cur].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    barrier(m_taaHistory[cur].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    // Advance temporal state: next frame reads this frame's output.
    m_prevViewProj = scene.viewProjectionMatrix;
    m_hasPrevViewProj = true;
    m_taaHasHistory = true;
    m_taaIndex = prev;
}

// --- SSAO (screen-space ambient occlusion) ----------------------------------
namespace {
// Must match ssao.frag's SsaoParams (std140).
struct SsaoGpuParams {
    Math::Mat4 invViewProj;
    Math::Mat4 viewProj;
    float resolution[2];
    float radius;
    float bias;
    float intensity;
    float power;
    float sampleCount;
    float pad;
};
}  // namespace

bool VulkanDeferredRenderer::CreateSsaoResources() {
    const u32 w = static_cast<u32>(m_gBuffer.width);
    const u32 h = static_cast<u32>(m_gBuffer.height);

    if (!CreateAttachment(VK_FORMAT_R8_UNORM,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                          &m_ssaoTarget)) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create SSAO target");
        return false;
    }

    // Render pass: single R8 color attachment, sampled by the lighting pass.
    VkAttachmentDescription colorAtt{};
    colorAtt.format = VK_FORMAT_R8_UNORM;
    colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    // Output -> lighting pass shader read (the deferred lighting pass samples it).
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo rpInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &colorAtt;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 2;
    rpInfo.pDependencies = deps;
    if (vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_ssaoRenderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create SSAO render pass");
        return false;
    }

    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass = m_ssaoRenderPass;
    fb.attachmentCount = 1;
    fb.pAttachments = &m_ssaoTarget.view;
    fb.width = w;
    fb.height = h;
    fb.layers = 1;
    if (vkCreateFramebuffer(m_device, &fb, nullptr, &m_ssaoFBO) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create SSAO framebuffer");
        return false;
    }

    // Initialize to 1.0 (fully lit) and SHADER_READ so the lighting pass can
    // always bind it, even when SSAO is off (lighting then reads 1.0 -> no change).
    {
        VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_commandPool);
        VkImageMemoryBarrier toDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toDst.srcQueueFamilyIndex = toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toDst.image = m_ssaoTarget.image;
        toDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &toDst);
        VkClearColorValue white{};
        white.float32[0] = white.float32[1] = white.float32[2] = white.float32[3] = 1.0f;
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, m_ssaoTarget.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &white, 1, &range);
        VkImageMemoryBarrier toRead = toDst;
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &toRead);
        EndOneTimeCommands(m_device, m_commandPool, m_graphicsQueue, cmd);
    }

    // Descriptor set layout: depth + normal samplers + params UBO.
    VkDescriptorSetLayoutBinding binds[3]{};
    binds[0].binding = 0;
    binds[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binds[0].descriptorCount = 1;
    binds[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    binds[1] = binds[0];
    binds[1].binding = 1;
    binds[2].binding = 2;
    binds[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binds[2].descriptorCount = 1;
    binds[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dslInfo.bindingCount = 3;
    dslInfo.pBindings = binds;
    if (vkCreateDescriptorSetLayout(m_device, &dslInfo, nullptr, &m_ssaoSetLayout) != VK_SUCCESS) return false;

    VkPipelineLayoutCreateInfo plInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plInfo.setLayoutCount = 1;
    plInfo.pSetLayouts = &m_ssaoSetLayout;
    if (vkCreatePipelineLayout(m_device, &plInfo, nullptr, &m_ssaoLayout) != VK_SUCCESS) return false;

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * kFrameSlots};
    poolSizes[1] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFrameSlots};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = kFrameSlots;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_ssaoPool) != VK_SUCCESS) return false;

    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = m_ssaoPool;
        a.descriptorSetCount = 1;
        a.pSetLayouts = &m_ssaoSetLayout;
        if (vkAllocateDescriptorSets(m_device, &a, &m_ssaoSets[s]) != VK_SUCCESS) return false;
        m_ssaoUBOs[s] = CreateBuffer(m_physicalDevice, m_device, sizeof(SsaoGpuParams),
                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!m_ssaoUBOs[s].mapped) return false;
    }

    VkShaderModule vert = LoadShaderModule(m_device, m_shaderDir + "/deferred_lighting.vert.spv");
    VkShaderModule frag = LoadShaderModule(m_device, m_shaderDir + "/ssao.frag.spv");
    if (!vert || !frag) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to load SSAO shaders");
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo dss{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vin;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &dss;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = m_ssaoLayout;
    gp.renderPass = m_ssaoRenderPass;
    VkResult pr = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr, &m_ssaoPipeline);
    vkDestroyShaderModule(m_device, vert, nullptr);
    vkDestroyShaderModule(m_device, frag, nullptr);
    if (pr != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create SSAO pipeline");
        m_ssaoPipeline = VK_NULL_HANDLE;
        return false;
    }
    LUMA_LOG_INFO("VulkanDeferredRenderer", "SSAO pass created");
    return true;
}

void VulkanDeferredRenderer::DestroySsaoResources() {
    if (m_ssaoPipeline) vkDestroyPipeline(m_device, m_ssaoPipeline, nullptr);
    if (m_ssaoLayout) vkDestroyPipelineLayout(m_device, m_ssaoLayout, nullptr);
    if (m_ssaoPool) vkDestroyDescriptorPool(m_device, m_ssaoPool, nullptr);
    if (m_ssaoSetLayout) vkDestroyDescriptorSetLayout(m_device, m_ssaoSetLayout, nullptr);
    if (m_ssaoFBO) vkDestroyFramebuffer(m_device, m_ssaoFBO, nullptr);
    if (m_ssaoRenderPass) vkDestroyRenderPass(m_device, m_ssaoRenderPass, nullptr);
    DestroyAttachment(m_ssaoTarget);
    for (auto& ubo : m_ssaoUBOs) {
        if (ubo.buffer) DestroyBuffer(m_device, ubo);
    }
    m_ssaoPipeline = VK_NULL_HANDLE;
    m_ssaoLayout = VK_NULL_HANDLE;
    m_ssaoPool = VK_NULL_HANDLE;
    m_ssaoSetLayout = VK_NULL_HANDLE;
    m_ssaoFBO = VK_NULL_HANDLE;
    m_ssaoRenderPass = VK_NULL_HANDLE;
    m_ssaoSets = {};
}

void VulkanDeferredRenderer::RecordSsao(const Renderer2::DeferredSceneView& scene) {
    const Luma::SceneView& source = *scene.sceneData;
    const PostProcessParams& pp = source.postProcess;
    const u32 w = static_cast<u32>(m_gBuffer.width);
    const u32 h = static_cast<u32>(m_gBuffer.height);

    SsaoGpuParams params{};
    params.invViewProj = Math::Inverse(scene.viewProjectionMatrix);
    params.viewProj = scene.viewProjectionMatrix;
    params.resolution[0] = static_cast<float>(w);
    params.resolution[1] = static_cast<float>(h);
    params.radius = pp.ssaoRadius;
    params.bias = pp.ssaoBias;
    params.intensity = pp.ssaoIntensity;
    params.power = pp.ssaoPower;
    params.sampleCount = static_cast<float>(pp.ssaoSamples > 0 ? pp.ssaoSamples : 16);
    std::memcpy(m_ssaoUBOs[m_frameSlot].mapped, &params, sizeof(params));

    VkDescriptorImageInfo imgs[2]{};
    imgs[0] = {m_gBuffer.sampler, m_gBuffer.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    imgs[1] = {m_gBuffer.sampler, m_gBuffer.normal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo buf{m_ssaoUBOs[m_frameSlot].buffer, 0, sizeof(SsaoGpuParams)};
    VkWriteDescriptorSet writes[3]{};
    for (u32 i = 0; i < 2; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_ssaoSets[m_frameSlot];
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &imgs[i];
    }
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = m_ssaoSets[m_frameSlot];
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[2].pBufferInfo = &buf;
    vkUpdateDescriptorSets(m_device, 3, writes, 0, nullptr);

    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass = m_ssaoRenderPass;
    rp.framebuffer = m_ssaoFBO;
    rp.renderArea.extent = {w, h};
    vkCmdBeginRenderPass(m_commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0, 0, static_cast<f32>(w), static_cast<f32>(h), 0, 1};
    const VkRect2D scissor{{0, 0}, {w, h}};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ssaoPipeline);
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ssaoLayout, 0, 1,
                            &m_ssaoSets[m_frameSlot], 0, nullptr);
    vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
    vkCmdEndRenderPass(m_commandBuffer);  // m_ssaoTarget -> SHADER_READ
}

bool VulkanDeferredRenderer::CreateClusterResources(const std::string& shaderDir) {
    // One descriptor set layout shared by both compute passes:
    //   0 AABB SSBO, 1 CullParams UBO, 2 lights SSBO, 3 counts SSBO, 4 index SSBO.
    VkDescriptorSetLayoutBinding cb[5]{};
    const VkDescriptorType types[5] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};
    for (u32 i = 0; i < 5; ++i) { cb[i].binding = i; cb[i].descriptorType = types[i]; cb[i].descriptorCount = 1; cb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT; }
    VkDescriptorSetLayoutCreateInfo sli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    sli.bindingCount = 5; sli.pBindings = cb;
    if (vkCreateDescriptorSetLayout(m_device, &sli, nullptr, &m_clusterSetLayout) != VK_SUCCESS) return false;
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 1; pli.pSetLayouts = &m_clusterSetLayout;
    if (vkCreatePipelineLayout(m_device, &pli, nullptr, &m_clusterPipelineLayout) != VK_SUCCESS) return false;

    auto makePipeline = [&](const std::string& spv) -> VkPipeline {
        VkShaderModule m = LoadShaderModule(m_device, spv);
        if (!m) return VK_NULL_HANDLE;
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", nullptr};
        ci.layout = m_clusterPipelineLayout;
        VkPipeline p = VK_NULL_HANDLE;
        if (vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &ci, nullptr, &p) != VK_SUCCESS) p = VK_NULL_HANDLE;
        vkDestroyShaderModule(m_device, m, nullptr);
        return p;
    };
    m_clusterBuildPipeline = makePipeline(shaderDir + "/cluster_build.comp.spv");
    m_lightCullPipeline = makePipeline(shaderDir + "/light_cull.comp.spv");
    if (!m_clusterBuildPipeline || !m_lightCullPipeline) return false;

    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 * kFrameSlots},
                                  {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 * kFrameSlots}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = kFrameSlots; pci.poolSizeCount = 2; pci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(m_device, &pci, nullptr, &m_clusterPool) != VK_SUCCESS) return false;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_clusterPool; ai.descriptorSetCount = 1; ai.pSetLayouts = &m_clusterSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &m_clusterSets[s]) != VK_SUCCESS) return false;
        VkDescriptorBufferInfo bi[5] = {
            {m_clusterAabb[s].buffer, 0, VK_WHOLE_SIZE}, {m_clusterCullUBO[s].buffer, 0, VK_WHOLE_SIZE},
            {m_lightBuffers[s].buffer, 0, VK_WHOLE_SIZE}, {m_clusterCounts[s].buffer, 0, VK_WHOLE_SIZE},
            {m_clusterIndex[s].buffer, 0, VK_WHOLE_SIZE}};
        VkWriteDescriptorSet w[5]{};
        for (u32 i = 0; i < 5; ++i) { w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w[i].dstSet = m_clusterSets[s]; w[i].dstBinding = i; w[i].descriptorCount = 1; w[i].descriptorType = types[i]; w[i].pBufferInfo = &bi[i]; }
        vkUpdateDescriptorSets(m_device, 5, w, 0, nullptr);
    }
    return true;
}

void VulkanDeferredRenderer::DestroyClusterResources() {
    if (m_clusterBuildPipeline) { vkDestroyPipeline(m_device, m_clusterBuildPipeline, nullptr); m_clusterBuildPipeline = VK_NULL_HANDLE; }
    if (m_lightCullPipeline) { vkDestroyPipeline(m_device, m_lightCullPipeline, nullptr); m_lightCullPipeline = VK_NULL_HANDLE; }
    if (m_clusterPipelineLayout) { vkDestroyPipelineLayout(m_device, m_clusterPipelineLayout, nullptr); m_clusterPipelineLayout = VK_NULL_HANDLE; }
    if (m_clusterPool) { vkDestroyDescriptorPool(m_device, m_clusterPool, nullptr); m_clusterPool = VK_NULL_HANDLE; }
    if (m_clusterSetLayout) { vkDestroyDescriptorSetLayout(m_device, m_clusterSetLayout, nullptr); m_clusterSetLayout = VK_NULL_HANDLE; }
    m_clusterSets = {};
}

bool VulkanDeferredRenderer::CreateFluidResources() {
    std::array<VkDescriptorSetLayoutBinding, 7> bindings{};
    for (u32 i = 0; i < bindings.size(); ++i)
        bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dsl.bindingCount = static_cast<u32>(bindings.size());
    dsl.pBindings = bindings.data();
    if (vkCreateDescriptorSetLayout(m_device, &dsl, nullptr, &m_fluidComputeSetLayout) != VK_SUCCESS) return false;

    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, 80};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &m_fluidComputeSetLayout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &range;
    if (vkCreatePipelineLayout(m_device, &layout, nullptr, &m_fluidComputeLayout) != VK_SUCCESS) return false;

    std::array<VkDescriptorSetLayoutBinding, 8> surfaceBindings{{
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},  // anisotropy
        {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},  // scene depth
    }};
    dsl.bindingCount = static_cast<u32>(surfaceBindings.size());
    dsl.pBindings = surfaceBindings.data();
    if (vkCreateDescriptorSetLayout(m_device, &dsl, nullptr, &m_fluidSurfaceSetLayout) != VK_SUCCESS) return false;
    // 0..111 sprite view params (vertex), 112..127 inverse projection (water composite).
    VkPushConstantRange surfaceRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};
    // Set 1 = the frame's lighting set (sun, sky light cube + SH, shadows),
    // so the water composite is lit by the scene (FluidWater.frag).
    const VkDescriptorSetLayout surfaceSetLayouts[2] = {m_fluidSurfaceSetLayout, m_lightingSetLayout};
    layout.setLayoutCount = 2;
    layout.pSetLayouts = surfaceSetLayouts;
    layout.pPushConstantRanges = &surfaceRange;
    if (vkCreatePipelineLayout(m_device, &layout, nullptr, &m_fluidSurfaceLayout) != VK_SUCCESS) return false;
    layout.setLayoutCount = 1;

    constexpr u32 kMaxDomains = 64;
    std::array<VkDescriptorPoolSize, 3> sizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kMaxDomains * 10},  // 7 compute + 3 sprite
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxDomains * 4},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kMaxDomains}
    }};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool.maxSets = kMaxDomains * 2;
    pool.poolSizeCount = static_cast<u32>(sizes.size());
    pool.pPoolSizes = sizes.data();
    if (vkCreateDescriptorPool(m_device, &pool, nullptr, &m_fluidPool) != VK_SUCCESS) return false;

    constexpr const char* names[] = {"FluidPredict", "FluidHashClear", "FluidSpatialHash",
        "FluidLambda", "FluidCorrection", "FluidApply", "FluidVelocity", "FluidAnisotropy"};
    for (u32 i = 0; i < m_fluidPipelines.size(); ++i) {
        VkShaderModule module = LoadShaderModule(m_device,
            m_shaderDir + "/fluid/" + names[i] + ".comp.spv");
        if (!module) return false;
        VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = module;
        stage.pName = "main";
        VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        info.stage = stage;
        info.layout = m_fluidComputeLayout;
        const VkResult result = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &info,
                                                         nullptr, &m_fluidPipelines[i]);
        vkDestroyShaderModule(m_device, module, nullptr);
        if (result != VK_SUCCESS) return false;
    }
    VkShaderModule spriteVert = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleSprite.vert.spv");
    VkShaderModule densityFrag = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidDensity.frag.spv");
    VkShaderModule surfaceVert = LoadShaderModule(m_device, m_shaderDir + "/deferred_lighting.vert.spv");
    VkShaderModule waterFrag = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidWater.frag.spv");
    VkShaderModule ellipsoidVert = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidEllipsoid.vert.spv");
    VkShaderModule ellipsoidDepthFrag = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidEllipsoidDepth.frag.spv");
    VkShaderModule foamVert = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidFoam.vert.spv");
    VkShaderModule foamFrag = LoadShaderModule(m_device, m_shaderDir + "/fluid/FluidFoam.frag.spv");
    if (!spriteVert || !densityFrag || !surfaceVert || !waterFrag || !ellipsoidVert || !ellipsoidDepthFrag ||
        !foamVert || !foamFrag) {
        for (VkShaderModule module : {spriteVert, densityFrag, surfaceVert, waterFrag, ellipsoidVert,
                                      ellipsoidDepthFrag, foamVert, foamFrag})
            if (module) vkDestroyShaderModule(m_device, module, nullptr);
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                 VK_SHADER_STAGE_VERTEX_BIT, spriteVert, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                 VK_SHADER_STAGE_FRAGMENT_BIT, densityFrag, "main", nullptr};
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
    depth.depthWriteEnable = VK_FALSE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo colorBlend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blend;
    VkDynamicState dynamicStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkFormat colorFormat = kLightFormat;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &colorFormat;
    rendering.depthAttachmentFormat = kDepthFormat;
    VkGraphicsPipelineCreateInfo graphics{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    graphics.pNext = &rendering;
    graphics.stageCount = 2;
    graphics.pStages = stages;
    graphics.pVertexInputState = &vertexInput;
    graphics.pInputAssemblyState = &assembly;
    graphics.pViewportState = &viewport;
    graphics.pRasterizationState = &raster;
    graphics.pMultisampleState = &multisample;
    graphics.pDepthStencilState = &depth;
    graphics.pColorBlendState = &colorBlend;
    graphics.pDynamicState = &dynamic;
    graphics.layout = m_fluidSurfaceLayout;
    VkResult densityResult = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1,
                                                        &graphics, nullptr, &m_fluidDensityPipeline);
    // Foam/spray splats: same additive state into the same target (B channel).
    if (densityResult == VK_SUCCESS) {
        stages[0].module = foamVert;
        stages[1].module = foamFrag;
        densityResult = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &graphics, nullptr,
                                                  &m_fluidFoamPipeline);
    }
    // Ellipsoid depth: ray-cast anisotropic particles, nearest front surface
    // kept (MIN) in R32F.
    if (densityResult == VK_SUCCESS) {
        VkPipelineColorBlendAttachmentState depthBlend = blend;
        depthBlend.colorBlendOp = VK_BLEND_OP_MIN;
        depthBlend.alphaBlendOp = VK_BLEND_OP_MIN;
        depthBlend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
        colorBlend.pAttachments = &depthBlend;
        // Not depth tested: the surface must continue behind occluders so the
        // depth filter does not bend it down around them; FluidWater.frag
        // resolves occlusion per pixel against the scene depth.
        depth.depthTestEnable = VK_FALSE;
        const VkFormat depthTargetFormat = VK_FORMAT_R32_SFLOAT;
        rendering.pColorAttachmentFormats = &depthTargetFormat;
        stages[0].module = ellipsoidVert;
        stages[1].module = ellipsoidDepthFrag;
        densityResult = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &graphics, nullptr,
                                                  &m_fluidDepthPipeline);
        colorBlend.pAttachments = &blend;
        rendering.pColorAttachmentFormats = &colorFormat;
        depth.depthTestEnable = VK_TRUE;
    }
    stages[0].module = surfaceVert;
    stages[1].module = waterFrag;
    depth.depthTestEnable = VK_FALSE;
    rendering.depthAttachmentFormat = VK_FORMAT_UNDEFINED;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    const VkResult surfaceResult = densityResult == VK_SUCCESS
        ? vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &graphics, nullptr, &m_fluidSurfacePipeline)
        : densityResult;
    for (VkShaderModule module : {spriteVert, densityFrag, surfaceVert, waterFrag, ellipsoidVert,
                                  ellipsoidDepthFrag, foamVert, foamFrag})
        vkDestroyShaderModule(m_device, module, nullptr);
    if (densityResult != VK_SUCCESS || surfaceResult != VK_SUCCESS) return false;
    m_fluidDepthSmoother = std::make_unique<FluidDepthSmoother>(m_physicalDevice, m_device, m_shaderDir);
    if (!m_fluidDepthSmoother->IsValid()) {
        LUMA_LOG_WARN("VulkanDeferredRenderer", "Fluid depth smoothing unavailable; water surface unsmoothed");
        m_fluidDepthSmoother.reset();
    } else if (m_gBuffer.fluidDepth.view) {
        m_fluidDepthSmoother->Resize(static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height),
                                     m_gBuffer.fluidDepth.view);
    }
    LUMA_LOG_INFO("VulkanDeferredRenderer", "Fluid GPU compute pipelines ready");
    return true;
}

void VulkanDeferredRenderer::DestroyFluidResources() {
    m_fluidDepthSmoother.reset();
    for (auto& [identity, domain] : m_fluidDomains) {
        for (auto& buffer : domain.buffers)
            if (buffer.buffer) DestroyBuffer(m_device, buffer);
        if (domain.opticsBuffer.buffer) DestroyBuffer(m_device, domain.opticsBuffer);
        if (domain.staging.buffer) DestroyBuffer(m_device, domain.staging);
    }
    m_fluidDomains.clear();
    if (m_fluidSurfacePipeline) vkDestroyPipeline(m_device, m_fluidSurfacePipeline, nullptr);
    if (m_fluidDensityPipeline) vkDestroyPipeline(m_device, m_fluidDensityPipeline, nullptr);
    if (m_fluidDepthPipeline) vkDestroyPipeline(m_device, m_fluidDepthPipeline, nullptr);
    if (m_fluidFoamPipeline) vkDestroyPipeline(m_device, m_fluidFoamPipeline, nullptr);
    m_fluidDepthPipeline = VK_NULL_HANDLE;
    m_fluidFoamPipeline = VK_NULL_HANDLE;
    m_fluidSurfacePipeline = VK_NULL_HANDLE;
    m_fluidDensityPipeline = VK_NULL_HANDLE;
    for (auto& pipeline : m_fluidPipelines) {
        if (pipeline) vkDestroyPipeline(m_device, pipeline, nullptr);
        pipeline = VK_NULL_HANDLE;
    }
    if (m_fluidPool) vkDestroyDescriptorPool(m_device, m_fluidPool, nullptr);
    if (m_fluidComputeLayout) vkDestroyPipelineLayout(m_device, m_fluidComputeLayout, nullptr);
    if (m_fluidComputeSetLayout) vkDestroyDescriptorSetLayout(m_device, m_fluidComputeSetLayout, nullptr);
    if (m_fluidSurfaceLayout) vkDestroyPipelineLayout(m_device, m_fluidSurfaceLayout, nullptr);
    if (m_fluidSurfaceSetLayout) vkDestroyDescriptorSetLayout(m_device, m_fluidSurfaceSetLayout, nullptr);
    m_fluidPool = VK_NULL_HANDLE;
    m_fluidComputeLayout = VK_NULL_HANDLE;
    m_fluidComputeSetLayout = VK_NULL_HANDLE;
    m_fluidSurfaceLayout = VK_NULL_HANDLE;
    m_fluidSurfaceSetLayout = VK_NULL_HANDLE;
}

void VulkanDeferredRenderer::RecordFluidSimulation(const SceneView& source, f32 deltaTime) {
    if (!m_fluidPipelines[0]) return;
    std::vector<u64> staleDomains;
    for (const auto& [identity, domain] : m_fluidDomains) {
        bool present = false;
        for (u32 i = 0; source.fluidDomains && i < source.fluidDomainCount; ++i)
            present = present || source.fluidDomains[i].identity == identity;
        if (!present) staleDomains.push_back(identity);
    }
    if (!staleDomains.empty()) {
        vkDeviceWaitIdle(m_device); // Domain edits/deletes are rare; previous frames may still read these sets.
        for (u64 identity : staleDomains) {
            auto it = m_fluidDomains.find(identity);
            if (it == m_fluidDomains.end()) continue;
            const VkDescriptorSet sets[2] = {it->second.computeSet, it->second.spriteSet};
            vkFreeDescriptorSets(m_device, m_fluidPool, 2, sets);
            for (auto& buffer : it->second.buffers) if (buffer.buffer) DestroyBuffer(m_device, buffer);
            if (it->second.opticsBuffer.buffer) DestroyBuffer(m_device, it->second.opticsBuffer);
            if (it->second.staging.buffer) DestroyBuffer(m_device, it->second.staging);
            m_fluidDomains.erase(it);
        }
    }
    if (!source.fluidDomains || !source.fluidDomainCount) return;
    VkMemoryBarrier previousFrame{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    previousFrame.srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    previousFrame.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
                                  VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(m_commandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                         1, &previousFrame, 0, nullptr, 0, nullptr);
    constexpr u32 kMaxGpuParticles = 65536;
    constexpr u32 kMaxDomains = 64;
    constexpr u32 kMaxFluidColliders = 256;  // per domain per frame
    struct Particle {
        Math::Vec4 positionAge, velocityLife, color, sizeRotSeed, custom0;
    };
    static_assert(sizeof(Particle) == 80);
    struct Params {
        Math::Vec4 boundsMin, boundsMax, gravityDt, params;
        u32 counts[4];
    };
    static_assert(sizeof(Params) == 80);
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    auto barrier = [this]() {
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    };
    for (u32 domainIndex = 0; domainIndex < source.fluidDomainCount; ++domainIndex) {
        const FluidDomainView& view = source.fluidDomains[domainIndex];
        const u32 count = view.initialPositions ? std::min(view.initialCount, kMaxGpuParticles) : 0u;
        // An empty domain is still created when it has room: inlets fill it.
        if (!count && !view.capacity) continue;
        auto it = m_fluidDomains.find(view.identity);
        if (it == m_fluidDomains.end()) {
            if (m_fluidDomains.size() >= kMaxDomains) {
                LUMA_LOG_ERROR("VulkanDeferredRenderer", "Fluid GPU domain limit reached");
                break;
            }
            FluidGpuDomain domain;
            domain.count = count;
            domain.capacity = std::max(count, std::min(view.capacity, kMaxGpuParticles));
            domain.tableSize = std::max(256u, domain.capacity * 2u);
            const VkDeviceSize sizes[8] = {
                sizeof(Particle) * domain.capacity, sizeof(u32) * domain.tableSize,
                sizeof(u32) * domain.capacity, sizeof(u32) * 2 * domain.capacity,
                sizeof(Math::Vec4) * domain.capacity, sizeof(u32) * domain.capacity,
                sizeof(FluidCollider) * kMaxFluidColliders * kFrameSlots,
                sizeof(Math::Vec4) * 4 * domain.capacity
            };
            // Solver state lives in device-local memory: the solver reads every
            // neighbour many times per frame, and host-visible (system) memory
            // over PCIe made large domains hundreds of times slower. Only the
            // per-frame collider list stays host-visible; particles are
            // uploaded through domain.staging.
            bool allocated = true;
            for (u32 b = 0; b < domain.buffers.size(); ++b) {
                const bool hostWritten = b == 6;
                domain.buffers[b] = CreateBuffer(m_physicalDevice, m_device, sizes[b],
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    hostWritten ? host : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, hostWritten);
                allocated = allocated && domain.buffers[b].buffer && (!hostWritten || domain.buffers[b].mapped);
            }
            domain.staging = CreateBuffer(m_physicalDevice, m_device,
                (sizeof(Particle) + sizeof(u32)) * domain.capacity,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host, true);
            allocated = allocated && domain.staging.mapped;
            domain.opticsBuffer = CreateBuffer(m_physicalDevice, m_device, sizeof(FluidWaterOptics),
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host, true);
            allocated = allocated && domain.opticsBuffer.mapped;
            if (!allocated) {
                for (auto& buffer : domain.buffers) if (buffer.buffer) DestroyBuffer(m_device, buffer);
                if (domain.opticsBuffer.buffer) DestroyBuffer(m_device, domain.opticsBuffer);
                if (domain.staging.buffer) DestroyBuffer(m_device, domain.staging);
                LUMA_LOG_ERROR("VulkanDeferredRenderer", "Fluid GPU buffer allocation failed");
                continue;
            }
            auto* particles = static_cast<Particle*>(domain.staging.mapped);
            auto* alive = reinterpret_cast<u32*>(particles + domain.capacity);
            const f32 displayDiameter = std::max(view.radius * 2.0f, view.spacing * 1.75f);
            for (u32 i = 0; i < domain.capacity; ++i) alive[i] = i;  // identity, uploaded once
            for (u32 i = 0; i < count; ++i) {
                const auto p = view.initialPositions[i];
                particles[i] = {{p.x, p.y, p.z, 0.0f}, {0, 0, 0, 1},
                    {view.color.x, view.color.y, view.color.z, 0.82f},
                    {displayDiameter, displayDiameter, 0, 0}, {p.x, p.y, p.z, 0}};
            }
            const VkBufferCopy aliveCopy{sizeof(Particle) * domain.capacity, 0, sizeof(u32) * domain.capacity};
            vkCmdCopyBuffer(m_commandBuffer, domain.staging.buffer, domain.buffers[5].buffer, 1, &aliveCopy);
            if (count) {
                const VkBufferCopy seedCopy{0, 0, sizeof(Particle) * count};
                vkCmdCopyBuffer(m_commandBuffer, domain.staging.buffer, domain.buffers[0].buffer, 1, &seedCopy);
            }
            domain.optics = view.optics;
            std::memcpy(domain.opticsBuffer.mapped, &domain.optics, sizeof(domain.optics));
            VkDescriptorSetLayout layouts[2] = {m_fluidComputeSetLayout, m_fluidSurfaceSetLayout};
            VkDescriptorSet sets[2]{};
            VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            alloc.descriptorPool = m_fluidPool;
            alloc.descriptorSetCount = 2;
            alloc.pSetLayouts = layouts;
            if (vkAllocateDescriptorSets(m_device, &alloc, sets) != VK_SUCCESS) {
                vkDeviceWaitIdle(m_device);  // the seed copies above are already recorded
                for (auto& buffer : domain.buffers) DestroyBuffer(m_device, buffer);
                DestroyBuffer(m_device, domain.opticsBuffer);
                DestroyBuffer(m_device, domain.staging);
                LUMA_LOG_ERROR("VulkanDeferredRenderer", "Fluid descriptor allocation failed");
                continue;
            }
            domain.computeSet = sets[0]; domain.spriteSet = sets[1];
            std::array<VkDescriptorBufferInfo, 8> infos{};
            for (u32 b = 0; b < infos.size(); ++b)
                infos[b] = {domain.buffers[b].buffer, 0, VK_WHOLE_SIZE};
            std::array<VkWriteDescriptorSet, 15> writes{};
            for (u32 b = 0; b < 5; ++b) {
                writes[b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[b].dstSet = domain.computeSet;
                writes[b].dstBinding = b;
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[b].descriptorCount = 1;
                writes[b].pBufferInfo = &infos[b];
            }
            for (u32 b = 0; b < 2; ++b) {
                writes[5+b] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[5+b].dstSet = domain.spriteSet;
                writes[5+b].dstBinding = b;
                writes[5+b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[5+b].descriptorCount = 1;
                writes[5+b].pBufferInfo = &infos[b == 0 ? 0 : 5];
            }
            VkDescriptorBufferInfo opticsInfo{domain.opticsBuffer.buffer, 0, sizeof(FluidWaterOptics)};
            writes[7] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[7].dstSet = domain.spriteSet;
            writes[7].dstBinding = 2;
            writes[7].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[7].descriptorCount = 1;
            writes[7].pBufferInfo = &opticsInfo;
            VkDescriptorImageInfo sprite{m_lumexSpriteSampler, m_gBuffer.sceneColor.view,
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[8] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[8].dstSet = domain.spriteSet;
            writes[8].dstBinding = 3;
            writes[8].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[8].descriptorCount = 1;
            writes[8].pImageInfo = &sprite;
            VkDescriptorImageInfo density{m_lumexSpriteSampler, m_gBuffer.fluidDensity.view,
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[9] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[9].dstSet = domain.spriteSet;
            writes[9].dstBinding = 4;
            writes[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[9].descriptorCount = 1;
            writes[9].pImageInfo = &density;
            writes[10] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[10].dstSet = domain.computeSet;
            writes[10].dstBinding = 5;
            writes[10].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[10].descriptorCount = 1;
            writes[10].pBufferInfo = &infos[6];
            VkDescriptorImageInfo fluidDepth{m_lumexSpriteSampler, m_gBuffer.fluidDepth.view,
                                             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            writes[11] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[11].dstSet = domain.spriteSet;
            writes[11].dstBinding = 5;
            writes[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[11].descriptorCount = 1;
            writes[11].pImageInfo = &fluidDepth;
            for (u32 w = 0; w < 2; ++w) {  // anisotropy: written by compute, read by the ellipsoid splat
                writes[12 + w] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[12 + w].dstSet = w == 0 ? domain.computeSet : domain.spriteSet;
                writes[12 + w].dstBinding = 6;
                writes[12 + w].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[12 + w].descriptorCount = 1;
                writes[12 + w].pBufferInfo = &infos[7];
            }
            VkDescriptorImageInfo sceneDepth{m_gBuffer.sampler, m_gBuffer.depth.view,
                                             VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
            writes[14] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[14].dstSet = domain.spriteSet;
            writes[14].dstBinding = 7;
            writes[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[14].descriptorCount = 1;
            writes[14].pImageInfo = &sceneDepth;
            vkUpdateDescriptorSets(m_device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
            it = m_fluidDomains.emplace(view.identity, std::move(domain)).first;
            LUMA_LOG_INFO("VulkanDeferredRenderer", "Fluid GPU domain seeded: {} particles, {} cells",
                          count, it->second.tableSize);
        }
        FluidGpuDomain& domain = it->second;
        domain.lastSeenFrame = m_frameIndex;
        if (std::memcmp(&domain.optics, &view.optics, sizeof(domain.optics)) != 0) {
            vkDeviceWaitIdle(m_device);
            domain.optics = view.optics;
            std::memcpy(domain.opticsBuffer.mapped, &domain.optics, sizeof(domain.optics));
        }
        Params params{};
        // Colliders for this frame go to this frame slot's region (the other
        // slot may still be read by the frame in flight).
        const u32 colliderCount =
            view.colliders ? std::min(view.colliderCount, kMaxFluidColliders) : 0u;
        if (view.colliderCount > kMaxFluidColliders && !domain.warnedColliderLimit) {
            LUMA_LOG_WARN("VulkanDeferredRenderer",
                          "Fluid domain overlaps {} colliders; only the first {} collide",
                          view.colliderCount, kMaxFluidColliders);
            domain.warnedColliderLimit = true;
        }
        const u32 colliderBase = m_frameSlot * kMaxFluidColliders;
        if (colliderCount)
            std::memcpy(static_cast<FluidCollider*>(domain.buffers[6].mapped) + colliderBase,
                        view.colliders, sizeof(FluidCollider) * colliderCount);
        // Emission: inlets (velocityRadius.w = particles/s) add particles at
        // random points of their box until the domain capacity is reached.
        // Slots at or past domain.count are not read by frames in flight.
        const f32 dt = std::clamp(deltaTime > 0.0f ? deltaTime : view.fixedStep,
                                  1.0f / 240.0f, 1.0f / 30.0f);
        if (domain.count < domain.capacity) {
            auto* particles = static_cast<Particle*>(domain.staging.mapped);
            const u32 firstNew = domain.count;
            const f32 displayDiameter = std::max(view.radius * 2.0f, view.spacing * 1.75f);
            auto rand01 = [&domain] {
                domain.emitRng = domain.emitRng * 1664525u + 1013904223u;
                return static_cast<f32>(domain.emitRng >> 8) * (1.0f / 16777216.0f);
            };
            for (u32 c = 0; c < colliderCount; ++c) {
                const FluidCollider& inlet = view.colliders[c];
                if (static_cast<u32>(inlet.centerKind.w + 0.5f) != FluidCollider::Inlet ||
                    inlet.velocityRadius.w <= 0.0f)
                    continue;
                domain.emitCarry += inlet.velocityRadius.w * dt;
                u32 add = static_cast<u32>(domain.emitCarry);
                domain.emitCarry -= static_cast<f32>(add);
                add = std::min(add, domain.capacity - domain.count);
                for (u32 k = 0; k < add; ++k) {
                    const f32 rx = rand01() * 2.0f - 1.0f, ry = rand01() * 2.0f - 1.0f,
                              rz = rand01() * 2.0f - 1.0f;
                    Math::Vec3 p{inlet.centerKind.x, inlet.centerKind.y, inlet.centerKind.z};
                    const Math::Vec4* axes[3] = {&inlet.axisX, &inlet.axisY, &inlet.axisZ};
                    const f32 r[3] = {rx, ry, rz};
                    for (int a = 0; a < 3; ++a) {
                        p.x += axes[a]->x * axes[a]->w * r[a];
                        p.y += axes[a]->y * axes[a]->w * r[a];
                        p.z += axes[a]->z * axes[a]->w * r[a];
                    }
                    p.x = std::clamp(p.x, view.boundsMin.x + view.radius, view.boundsMax.x - view.radius);
                    p.y = std::clamp(p.y, view.boundsMin.y + view.radius, view.boundsMax.y - view.radius);
                    p.z = std::clamp(p.z, view.boundsMin.z + view.radius, view.boundsMax.z - view.radius);
                    const u32 i = domain.count++;
                    particles[i] = {{p.x, p.y, p.z, 0.0f},
                        {inlet.velocityRadius.x, inlet.velocityRadius.y, inlet.velocityRadius.z, 1.0f},
                        {view.color.x, view.color.y, view.color.z, 0.82f},
                        {displayDiameter, displayDiameter, 0, 0}, {p.x, p.y, p.z, 0}};
                }
            }
            if (domain.count > firstNew) {
                const VkBufferCopy emitted{sizeof(Particle) * firstNew, sizeof(Particle) * firstNew,
                                           sizeof(Particle) * (domain.count - firstNew)};
                vkCmdCopyBuffer(m_commandBuffer, domain.staging.buffer, domain.buffers[0].buffer, 1, &emitted);
            }
        }
        {
            // Seed / emission uploads must land before the solver reads them.
            VkMemoryBarrier uploaded{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            uploaded.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            uploaded.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &uploaded, 0, nullptr, 0, nullptr);
        }
        params.boundsMin = {view.boundsMin.x + view.radius, view.boundsMin.y + view.radius,
                            view.boundsMin.z + view.radius, view.radius};
        params.boundsMax = {view.boundsMax.x - view.radius, view.boundsMax.y - view.radius,
                            view.boundsMax.z - view.radius, static_cast<f32>(colliderBase)};
        params.gravityDt = {0, -9.81f, 0, dt};
        params.params = {view.smoothingRadius, view.spacing,
                         view.mass / std::max(view.restDensity, 1e-5f), view.restDensity};
        params.counts[0] = domain.count;
        params.counts[1] = domain.tableSize;
        params.counts[2] = 48;
        params.counts[3] = colliderCount;
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
            m_fluidComputeLayout, 0, 1, &domain.computeSet, 0, nullptr);
        vkCmdPushConstants(m_commandBuffer, m_fluidComputeLayout,
            VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(params), &params);
        auto dispatch = [&](u32 stage, u32 items) {
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_fluidPipelines[stage]);
            vkCmdDispatch(m_commandBuffer, (items + 63u) / 64u, 1, 1);
            barrier();
        };
        dispatch(0, domain.count);
        for (u32 iteration = 0; iteration < std::clamp(view.iterations, 1u, 8u); ++iteration) {
            dispatch(1, domain.tableSize);
            dispatch(2, domain.count);
            dispatch(3, domain.count);
            dispatch(4, domain.count);
            dispatch(5, domain.count);
        }
        dispatch(6, domain.count);
        dispatch(7, domain.count);  // render-only anisotropy (ellipsoid splatting)
    }
    VkMemoryBarrier toVertex{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    toVertex.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    toVertex.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &toVertex, 0, nullptr, 0, nullptr);
}

void VulkanDeferredRenderer::RecordClusterCull(const Renderer2::DeferredSceneView& scene) {
    if (!m_clusterBuildPipeline || !m_lightCullPipeline) return;
    // Effective grid: clamp to the allocated capacity (defends against custom
    // quality dims that exceed the Epic-sized buffers).
    u32 cx = std::max(m_quality.clusterX, 1u), cy = std::max(m_quality.clusterY, 1u), cz = std::max(m_quality.clusterZ, 1u);
    u32 maxPer = std::clamp(m_quality.maxLightsPerCluster, 1u, kMaxLightsPerClusterCap);
    if (static_cast<u64>(cx) * cy * cz > kMaxClusters) { cx = 16; cy = 9; cz = 24; }  // High fallback
    const u32 clusterCount = cx * cy * cz;
    const u32 lightCount = scene.sceneData ? std::min(scene.sceneData->lightCount, kMaxSceneLightsCap) : 0u;

    // CullParams UBO (std140): view, invProj, dims(+maxPer), params(near,far,w,h), misc(lightCount).
    struct CullParams { Math::Mat4 view; Math::Mat4 invProj; u32 dims[4]; f32 params[4]; u32 misc[4]; };
    CullParams cp{};
    cp.view = scene.viewMatrix;
    cp.invProj = Math::Inverse(scene.projectionMatrix);
    cp.dims[0] = cx; cp.dims[1] = cy; cp.dims[2] = cz; cp.dims[3] = maxPer;
    cp.params[0] = scene.nearPlane; cp.params[1] = scene.farPlane;
    cp.params[2] = static_cast<f32>(m_gBuffer.width); cp.params[3] = static_cast<f32>(m_gBuffer.height);
    cp.misc[0] = lightCount;
    std::memcpy(m_clusterCullUBO[m_frameSlot].mapped, &cp, sizeof(cp));
    // ClusterInfo UBO (std140) for the fragment lookup: dims + params.
    struct ClusterInfo { u32 dims[4]; f32 params[4]; };
    ClusterInfo info{{cx, cy, cz, maxPer}, {scene.nearPlane, scene.farPlane,
                     static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height)}};
    std::memcpy(m_clusterInfoUBO[m_frameSlot].mapped, &info, sizeof(info));

    const u32 groups = (clusterCount + 63u) / 64u;
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_clusterPipelineLayout, 0, 1, &m_clusterSets[m_frameSlot], 0, nullptr);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_clusterBuildPipeline);
    vkCmdDispatch(m_commandBuffer, groups, 1, 1);
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lightCullPipeline);
    vkCmdDispatch(m_commandBuffer, groups, 1, 1);
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
}

bool VulkanDeferredRenderer::CreateUBOs() {
    for (auto& ubo : m_lightingUBOs) {
        ubo = CreateBuffer(m_physicalDevice, m_device, sizeof(LightingUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!ubo.mapped) return false;
    }
    for (auto& buf : m_lightBuffers) {
        buf = CreateBuffer(m_physicalDevice, m_device, sizeof(GpuLight) * kMaxSceneLightsCap,
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!buf.mapped) return false;
    }
    for (auto& buf : m_lumeniteProbeBuffers) {
        buf = CreateBuffer(m_physicalDevice, m_device, sizeof(Math::Vec4) * kMaxLumeniteProbes,
                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
        if (!buf.mapped) return false;
        std::memset(buf.mapped, 0, sizeof(Math::Vec4) * kMaxLumeniteProbes);
    }
    // Clustered lighting buffers (sized to the largest tier; GPU-local for the
    // SSBOs that compute writes, host-visible for the small per-frame UBOs).
    const auto hostFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        m_clusterAabb[s] = CreateBuffer(m_physicalDevice, m_device, sizeof(f32) * 8 * kMaxClusters,
                                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        m_clusterCounts[s] = CreateBuffer(m_physicalDevice, m_device, sizeof(u32) * kMaxClusters,
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        m_clusterIndex[s] = CreateBuffer(m_physicalDevice, m_device,
                                         sizeof(u32) * kMaxClusters * kMaxLightsPerClusterCap,
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        m_clusterCullUBO[s] = CreateBuffer(m_physicalDevice, m_device, 192, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostFlags, true);
        m_clusterInfoUBO[s] = CreateBuffer(m_physicalDevice, m_device, 32, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostFlags, true);
        if (!m_clusterAabb[s].buffer || !m_clusterCounts[s].buffer || !m_clusterIndex[s].buffer ||
            !m_clusterCullUBO[s].mapped || !m_clusterInfoUBO[s].mapped)
            return false;
    }
    return true;
}

bool VulkanDeferredRenderer::CreateLayouts() {
    VkDescriptorSetLayoutBinding lb[21]{};
    for (u32 i = 0; i < 4; ++i) { lb[i].binding = i; lb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[i].descriptorCount = 1; lb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT; }
    lb[4].binding = 4; lb[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; lb[4].descriptorCount = 1; lb[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[5].binding = 5; lb[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[5].descriptorCount = 1; lb[5].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[6].binding = 6; lb[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[6].descriptorCount = 1; lb[6].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // Sky light: 7 = GGX-prefiltered sky cube, 8 = diffuse SH buffer.
    lb[7].binding = 7; lb[7].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[7].descriptorCount = 1; lb[7].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[8].binding = 8; lb[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[8].descriptorCount = 1; lb[8].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // 9 = emissive G-buffer target (RT3).
    lb[9].binding = 9; lb[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[9].descriptorCount = 1; lb[9].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // 10 = shading-model data G-buffer target (RT4).
    lb[10].binding = 10; lb[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[10].descriptorCount = 1; lb[10].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // 11 = screen-space AO (R8); 1.0 when SSAO is off, so lighting is unchanged.
    lb[11].binding = 11; lb[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[11].descriptorCount = 1; lb[11].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // binding 12: the scene-light storage buffer (deferred lighting reads all lights).
    lb[12].binding = 12; lb[12].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[12].descriptorCount = 1; lb[12].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // bindings 13-15: clustered lighting grid (counts SSBO, index SSBO, info UBO).
    lb[13].binding = 13; lb[13].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[13].descriptorCount = 1; lb[13].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[14].binding = 14; lb[14].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[14].descriptorCount = 1; lb[14].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[15].binding = 15; lb[15].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; lb[15].descriptorCount = 1; lb[15].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // binding 16: Lumenite GI radiance probe buffer.
    lb[16].binding = 16; lb[16].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[16].descriptorCount = 1; lb[16].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    for (u32 i = 17; i < 20; ++i) {
        lb[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    }
    // binding 20: Luminite denoised final-gather GI (irradiance / pi).
    lb[20] = {20, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    li.bindingCount = 21; li.pBindings = lb;
    if (vkCreateDescriptorSetLayout(m_device, &li, nullptr, &m_lightingSetLayout) != VK_SUCCESS) return false;

    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1; pl.pSetLayouts = &m_lightingSetLayout;
    return vkCreatePipelineLayout(m_device, &pl, nullptr, &m_lightingLayout) == VK_SUCCESS;
}

bool VulkanDeferredRenderer::CreateDescriptorSets() {
    VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},   // UBO(4) + clusterInfo(15)
                                     {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 14},  // +1 SSAO (11), +1 final gather (20)
                                     {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5}};  // skySH(8)+lights(12)+counts(13)+index(14)+lumenite(16)
    for (auto& size : sizes) size.descriptorCount *= kFrameSlots;
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pi.maxSets = kFrameSlots; pi.poolSizeCount = 3; pi.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(m_device, &pi, nullptr, &m_lightingPool) != VK_SUCCESS) return false;
    for (u32 slot = 0; slot < kFrameSlots; ++slot) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_lightingPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &m_lightingSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &m_lightingSets[slot]) != VK_SUCCESS) return false;
        UpdateLightingSet(slot);
    }
    return true;
}

void VulkanDeferredRenderer::UpdateLightingSet(u32 slot) {
    const auto set = m_lightingSets[slot];
    VkDescriptorBufferInfo lb{m_lightingUBOs[slot].buffer, 0, sizeof(LightingUBO)};
    VkDescriptorImageInfo shadow{m_shadowSampler, m_shadowArrayView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo environment{m_environmentSampler, m_environmentView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo g[4] = {{m_gBuffer.sampler, m_gBuffer.albedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {m_gBuffer.sampler, m_gBuffer.normal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {m_gBuffer.sampler, m_gBuffer.material.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {m_gBuffer.sampler, m_gBuffer.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet writes[7]{};
    for (u32 i = 0; i < 4; ++i) { writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[i].dstSet = set; writes[i].dstBinding = i; writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; writes[i].descriptorCount = 1; writes[i].pImageInfo = &g[i]; }
    writes[4] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[4].dstSet = set; writes[4].dstBinding = 4; writes[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; writes[4].descriptorCount = 1; writes[4].pBufferInfo = &lb;
    writes[5] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[5].dstSet = set; writes[5].dstBinding = 5; writes[5].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; writes[5].descriptorCount = 1; writes[5].pImageInfo = &shadow;
    writes[6] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; writes[6].dstSet = set; writes[6].dstBinding = 6; writes[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; writes[6].descriptorCount = 1; writes[6].pImageInfo = &environment;
    VkDescriptorImageInfo skyCube{m_skyLight->Sampler(), m_skyLight->FilteredCubeView(),
                                  VulkanSkyLight::kCubeLayout};
    VkDescriptorBufferInfo skySH{m_skyLight->SHBuffer(), 0, m_skyLight->SHBufferSize()};
    VkWriteDescriptorSet skyWrites[2]{};
    skyWrites[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; skyWrites[0].dstSet = set; skyWrites[0].dstBinding = 7; skyWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; skyWrites[0].descriptorCount = 1; skyWrites[0].pImageInfo = &skyCube;
    skyWrites[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; skyWrites[1].dstSet = set; skyWrites[1].dstBinding = 8; skyWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; skyWrites[1].descriptorCount = 1; skyWrites[1].pBufferInfo = &skySH;
    vkUpdateDescriptorSets(m_device, 7, writes, 0, nullptr);
    VkDescriptorImageInfo emissiveInfo{m_gBuffer.sampler, m_gBuffer.emissive.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet emissiveWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; emissiveWrite.dstSet = set; emissiveWrite.dstBinding = 9; emissiveWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; emissiveWrite.descriptorCount = 1; emissiveWrite.pImageInfo = &emissiveInfo;
    vkUpdateDescriptorSets(m_device, 1, &emissiveWrite, 0, nullptr);
    VkDescriptorImageInfo customInfo{m_gBuffer.sampler, m_gBuffer.custom.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet customWrite = emissiveWrite;
    customWrite.dstBinding = 10;
    customWrite.pImageInfo = &customInfo;
    vkUpdateDescriptorSets(m_device, 1, &customWrite, 0, nullptr);
    vkUpdateDescriptorSets(m_device, 2, skyWrites, 0, nullptr);
    // SSAO (binding 11): the AO target, or a 1.0 fallback until it exists.
    VkImageView ssaoView = m_ssaoTarget.view ? m_ssaoTarget.view : m_gBuffer.material.view;
    VkDescriptorImageInfo ssaoInfo{m_gBuffer.sampler, ssaoView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet ssaoWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    ssaoWrite.dstSet = set; ssaoWrite.dstBinding = 11;
    ssaoWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; ssaoWrite.descriptorCount = 1;
    ssaoWrite.pImageInfo = &ssaoInfo;
    vkUpdateDescriptorSets(m_device, 1, &ssaoWrite, 0, nullptr);
    // Luminite final gather (binding 20): rewritten per frame; any valid
    // sampled view until then (only read when lumenite0.x > 2.5).
    VkDescriptorImageInfo gatherInfo{m_gBuffer.sampler, m_gBuffer.material.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet gatherWrite = ssaoWrite;
    gatherWrite.dstBinding = 20;
    gatherWrite.pImageInfo = &gatherInfo;
    vkUpdateDescriptorSets(m_device, 1, &gatherWrite, 0, nullptr);
    // Scene-light storage buffer (binding 12).
    VkDescriptorBufferInfo lightsInfo{m_lightBuffers[slot].buffer, 0,
                                      sizeof(GpuLight) * kMaxSceneLightsCap};
    VkWriteDescriptorSet lightsWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    lightsWrite.dstSet = set; lightsWrite.dstBinding = 12;
    lightsWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lightsWrite.descriptorCount = 1;
    lightsWrite.pBufferInfo = &lightsInfo;
    vkUpdateDescriptorSets(m_device, 1, &lightsWrite, 0, nullptr);
    // Clustered lighting grid (bindings 13 counts, 14 index, 15 info UBO).
    VkDescriptorBufferInfo countsInfo{m_clusterCounts[slot].buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo indexInfo{m_clusterIndex[slot].buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo infoInfo{m_clusterInfoUBO[slot].buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet clusterWrites[3]{};
    for (u32 i = 0; i < 3; ++i) { clusterWrites[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; clusterWrites[i].dstSet = set; clusterWrites[i].descriptorCount = 1; }
    clusterWrites[0].dstBinding = 13; clusterWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; clusterWrites[0].pBufferInfo = &countsInfo;
    clusterWrites[1].dstBinding = 14; clusterWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; clusterWrites[1].pBufferInfo = &indexInfo;
    clusterWrites[2].dstBinding = 15; clusterWrites[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; clusterWrites[2].pBufferInfo = &infoInfo;
    vkUpdateDescriptorSets(m_device, 3, clusterWrites, 0, nullptr);
    // Lumenite GI radiance probe buffer (binding 16).
    VkDescriptorBufferInfo lumeniteInfo{m_lumeniteProbeBuffers[slot].buffer, 0,
                                        sizeof(Math::Vec4) * kMaxLumeniteProbes};
    VkWriteDescriptorSet lumeniteWrite{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    lumeniteWrite.dstSet = set;
    lumeniteWrite.dstBinding = 16;
    lumeniteWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    lumeniteWrite.descriptorCount = 1;
    lumeniteWrite.pBufferInfo = &lumeniteInfo;
    vkUpdateDescriptorSets(m_device, 1, &lumeniteWrite, 0, nullptr);
}

bool VulkanDeferredRenderer::CreatePipelines(const std::string& shaderDir) {
    VkShaderModule lv = LoadShaderModule(m_device, shaderDir + "/deferred_lighting.vert.spv");
    VkShaderModule lf = LoadShaderModule(m_device, shaderDir + "/deferred_lighting.frag.spv");
    if (!lv || !lf) {
        if (lv) vkDestroyShaderModule(m_device, lv, nullptr);
        if (lf) vkDestroyShaderModule(m_device, lf, nullptr);
        return false;
    }
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = 1; vp.scissorCount = 1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dynamic.dynamicStateCount = 2; dynamic.pDynamicStates = dyn;
    VkPipelineShaderStageCreateInfo ls[2]{};
    ls[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, lv, "main", nullptr}; ls[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, lf, "main", nullptr};
    VkPipelineVertexInputStateCreateInfo noVin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineRasterizationStateCreateInfo lrs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; lrs.cullMode = VK_CULL_MODE_NONE; lrs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; lrs.polygonMode = VK_POLYGON_MODE_FILL; lrs.lineWidth = 1.0f;
    VkPipelineDepthStencilStateCreateInfo lds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState lb{}; lb.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo lcb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; lcb.attachmentCount = 1; lcb.pAttachments = &lb;
    VkGraphicsPipelineCreateInfo li{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; li.stageCount = 2; li.pStages = ls; li.pVertexInputState = &noVin; li.pInputAssemblyState = &ia; li.pViewportState = &vp; li.pRasterizationState = &lrs; li.pMultisampleState = &ms; li.pDepthStencilState = &lds; li.pColorBlendState = &lcb; li.pDynamicState = &dynamic; li.layout = m_lightingLayout; li.renderPass = m_gBuffer.lightingRenderPass;
    bool ok = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &li, nullptr, &m_lightingPipeline) == VK_SUCCESS;
    if (ok && m_lumeniteHardware && m_lumeniteHardware->IsAvailable()) {
        VkDescriptorSetLayout layouts[] = {m_lightingSetLayout, m_lumeniteHardware->RayLayout()};
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount = 2; layout.pSetLayouts = layouts;
        auto& hw = *m_lumeniteHardware;
        VkShaderModule rt = LoadShaderModule(m_device, shaderDir + "/deferred_lighting_rt.frag.spv");
        if (rt && vkCreatePipelineLayout(m_device, &layout, nullptr, &hw.reflectionLayout) == VK_SUCCESS) {
            li.layout = hw.reflectionLayout;
            ls[1].module = rt;
            if (vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &li, nullptr, &hw.reflectionPipeline) != VK_SUCCESS)
                LUMA_LOG_ERROR("Lumenite", "Failed to create hardware reflection pipeline");
        }
        if (rt) vkDestroyShaderModule(m_device, rt, nullptr);
    }
    vkDestroyShaderModule(m_device, lv, nullptr); vkDestroyShaderModule(m_device, lf, nullptr);
    return ok;
}

bool VulkanDeferredRenderer::CreateShadowResources() {
    // Cascaded sun shadow map: one m_quality.shadowMapSize^2 depth layer per cascade.
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D; info.format = kShadowFormat;
    info.extent = {m_quality.shadowMapSize, m_quality.shadowMapSize, 1}; info.mipLevels = 1; info.arrayLayers = m_quality.maxCascades;
    info.samples = VK_SAMPLE_COUNT_1_BIT; info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkCreateImage(m_device, &info, nullptr, &m_shadowImage) != VK_SUCCESS) return false;
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(m_device, m_shadowImage, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; alloc.allocationSize = req.size; alloc.memoryTypeIndex = FindMemoryType(m_physicalDevice, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &alloc, nullptr, &m_shadowMem) != VK_SUCCESS) return false;
    vkBindImageMemory(m_device, m_shadowImage, m_shadowMem, 0);
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; view.image = m_shadowImage; view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; view.format = kShadowFormat; view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, m_quality.maxCascades};
    if (vkCreateImageView(m_device, &view, nullptr, &m_shadowArrayView) != VK_SUCCESS) return false;
    // Single-layer views: render targets for each cascade's depth pass.
    for (u32 i = 0; i < m_quality.maxCascades; ++i) {
        VkImageViewCreateInfo layer{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        layer.image = m_shadowImage;
        layer.viewType = VK_IMAGE_VIEW_TYPE_2D;
        layer.format = kShadowFormat;
        layer.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, i, 1};
        if (vkCreateImageView(m_device, &layer, nullptr, &m_shadowLayerViews[i]) != VK_SUCCESS) return false;
    }
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; sampler.magFilter = VK_FILTER_LINEAR; sampler.minFilter = VK_FILTER_LINEAR; sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; sampler.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    return vkCreateSampler(m_device, &sampler, nullptr, &m_shadowSampler) == VK_SUCCESS;
}

void VulkanDeferredRenderer::DestroyShadowResources() {
    for (VkImageView& layer : m_shadowLayerViews) {
        if (layer) vkDestroyImageView(m_device, layer, nullptr);
        layer = VK_NULL_HANDLE;
    }
    if (m_shadowSampler) vkDestroySampler(m_device, m_shadowSampler, nullptr);
    if (m_shadowArrayView) vkDestroyImageView(m_device, m_shadowArrayView, nullptr);
    if (m_shadowImage) vkDestroyImage(m_device, m_shadowImage, nullptr);
    if (m_shadowMem) vkFreeMemory(m_device, m_shadowMem, nullptr);
    m_shadowSampler = VK_NULL_HANDLE; m_shadowArrayView = VK_NULL_HANDLE; m_shadowImage = VK_NULL_HANDLE; m_shadowMem = VK_NULL_HANDLE;
    m_shadowImageInitialized = false;
    m_shadowCacheValid = false;
}

u64 VulkanDeferredRenderer::ShadowCacheKey(const SceneView& source, const Renderer2::SunCascades& cascades,
                                           bool enabled) const {
    u64 h = 0xCBF29CE484222325ull;
    auto bytes = [&h](const void* data, usize size) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (usize i = 0; i < size; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
    };
    auto value = [&bytes](const auto& v) { bytes(&v, sizeof(v)); };
    value(enabled);
    value(m_quality.shadows);
    value(m_quality.shadowMapSize);
    value(m_quality.maxCascades);
    value(m_quality.shadowCasterCulling);
    value(m_contentRevision);  // meshes, materials, textures (masked shadows)
    value(cascades.count);
    for (u32 c = 0; c < cascades.count; ++c) value(cascades.viewProj[c]);
    value(source.instanceCount);
    bytes(m_instanceLods.data(), m_instanceLods.size() * sizeof(u32));  // LOD switches change casters
    for (u32 i = 0; i < source.instanceCount; ++i) {
        const SceneInstance& inst = source.instances[i];
        value(inst.model);
        value(inst.mesh);
        value(inst.primitive);
        value(inst.sectionCount);
        for (u32 s = 0; s < std::min(inst.sectionCount, kMaxSectionMaterials); ++s) {
            const MaterialHandle m = inst.sectionMaterials[s];
            value(m);
            // World Position Offset can animate (time): never cache those casters.
            if (const CompiledMaterialGpu* material = m_materials->Drawable(m); material && material->usesWPO) {
                return 0;
            }
        }
        if (inst.sectionCount == 0) {
            if (const CompiledMaterialGpu* material = m_materials->Drawable(kDefaultMaterialHandle);
                material && material->usesWPO) {
                return 0;
            }
        }
    }
    return h == 0 ? 1 : h;
}

void VulkanDeferredRenderer::RecordSunShadows(const SceneView& source,
                                              const Renderer2::SunCascades& cascades,
                                              bool enabled) {
    auto layerBarrier = [&](VkImageLayout oldL, VkImageLayout newL,
                            VkAccessFlags src, VkAccessFlags dst,
                            VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldL; b.newLayout = newL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_shadowImage;
        b.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, m_quality.maxCascades};
        b.srcAccessMask = src; b.dstAccessMask = dst;
        vkCmdPipelineBarrier(m_commandBuffer, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };

    if (!enabled) {
        if (!m_shadowImageInitialized) {
            layerBarrier(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         0, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            m_shadowImageInitialized = true;
        }
        return;
    }
    m_shadowImageInitialized = true;
    // Contents are fully rewritten every frame, so the old layout is discarded.
    layerBarrier(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                 0, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                 VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);

    const VkViewport viewport{0, 0, static_cast<f32>(m_quality.shadowMapSize),
                              static_cast<f32>(m_quality.shadowMapSize), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, {m_quality.shadowMapSize, m_quality.shadowMapSize}};
    BuildDrawList(source, GpuPass::DepthOnly, m_depthDraws);
    for (u32 c = 0; c < cascades.count; ++c) {
        const auto frustum = Renderer2::Frustum::FromViewProj(cascades.viewProj[c], true);
        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depth.imageView = m_shadowLayerViews[c];
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = {m_quality.shadowMapSize, m_quality.shadowMapSize};
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(m_commandBuffer, &rendering);

        if (enabled && c < cascades.count) {
            vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
            vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
            BindMaterialSets(m_cascadeViewOffsets[c]);
            for (const auto& item : m_depthDraws) {
                const u32 i = item.instance;
                if (m_quality.shadowCasterCulling && m_staticBounds[i] && !frustum.IntersectsAabb(m_worldBounds[i])) continue;
                DrawSection(source.instances[i], m_instanceObjects[i], GpuPass::DepthOnly, item.mesh,
                            item.section, item.handle, *item.material, item.pipeline, item.lod);
            }
        }
        vkCmdEndRendering(m_commandBuffer);
    }

    layerBarrier(VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

void VulkanDeferredRenderer::SetViewportDimensions(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return;
    if (!m_initialized) {
        Cleanup();
        Initialize(width, height);
        return;
    }
    if (m_gBuffer.width == width && m_gBuffer.height == height) return;
    vkDeviceWaitIdle(m_device);
    DestroyBloomTargets();
    vkDestroyFramebuffer(m_device, m_fxaaFramebuffer, nullptr);
    m_fxaaFramebuffer = VK_NULL_HANDLE;
    DestroyAttachment(m_fxaaResolved);
    DestroyGBufferTargets();
    if (!CreateGBuffer(width, height) || !CreateFXAATarget() ||
        !(m_bloomCompositePipeline ? CreateBloomTargets() : CreateBloomResources()) ||
        !m_selectionPass->Resize(m_physicalDevice, width, height)) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Could not resize viewport to {}x{}", width, height);
        Cleanup();
        return;
    }
    // Rebuild TAA size-dependent resources; history is invalid after a resize.
    DestroyTaaResources();
    if (!CreateTaaResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "TAA resize failed; temporal AA unavailable");
        DestroyTaaResources();
    }
    // Rebuild SSAO (target is gbuffer-sized).
    DestroySsaoResources();
    if (!CreateSsaoResources()) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "SSAO resize failed; ambient occlusion unavailable");
        DestroySsaoResources();
    }
    m_eyeAdaptation->SetSource(m_gBuffer.lightAccum.view, m_gBuffer.sampler);
    if (m_fluidDepthSmoother &&
        !m_fluidDepthSmoother->Resize(static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height),
                                      m_gBuffer.fluidDepth.view)) {
        LUMA_LOG_WARN("VulkanDeferredRenderer", "Fluid depth smoothing resize failed");
        m_fluidDepthSmoother.reset();
    }
    for (auto& [identity, domain] : m_fluidDomains) {
        VkDescriptorImageInfo images[4] = {
            {m_lumexSpriteSampler, m_gBuffer.sceneColor.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {m_lumexSpriteSampler, m_gBuffer.fluidDensity.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {m_lumexSpriteSampler, m_gBuffer.fluidDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {m_gBuffer.sampler, m_gBuffer.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}
        };
        VkWriteDescriptorSet writes[4]{};
        for (u32 i = 0; i < 4; ++i) {
            writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            writes[i].dstSet = domain.spriteSet;
            writes[i].dstBinding = i < 3 ? 3 + i : 7;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[i].pImageInfo = &images[i];
        }
        vkUpdateDescriptorSets(m_device, 4, writes, 0, nullptr);
    }
    for (u32 slot = 0; slot < kFrameSlots; ++slot) UpdateLightingSet(slot);
    PointFXAAAt(m_bloomCompositeOutput.view);
    m_registeredLightView = DisplayAttachment().view;
    m_uiPass.UpdateExternalTexture(m_textureHandle, m_registeredLightView);
}

const VulkanDeferredRenderer::Attachment& VulkanDeferredRenderer::DisplayAttachment() const {
    if (m_quality.fxaa) return m_fxaaResolved;
    return m_bloomEnabled ? m_bloomCompositeOutput : m_gBuffer.lightAccum;
}

void VulkanDeferredRenderer::SetQuality(const Renderer2::RenderQuality& quality) {
    if (m_quality == quality) return;
    const bool resizeShadow = m_quality.shadowMapSize != quality.shadowMapSize ||
                              m_quality.maxCascades != quality.maxCascades;
    const bool outputChanged = m_quality.fxaa != quality.fxaa;
    ++m_contentRevision;
    m_quality = quality;
    if (!m_initialized || (!resizeShadow && !outputChanged)) return;
    vkDeviceWaitIdle(m_device);
    if (resizeShadow) {
        DestroyShadowResources();
        if (!CreateShadowResources()) {
            LUMA_LOG_ERROR("Vulkan", "Could not allocate the requested shadow maps");
            Cleanup();
            return;
        }
        for (u32 slot = 0; slot < kFrameSlots; ++slot) UpdateLightingSet(slot);
    }
    if (outputChanged) {
        m_registeredLightView = DisplayAttachment().view;
        m_uiPass.UpdateExternalTexture(m_textureHandle, m_registeredLightView);
    }
}

void VulkanDeferredRenderer::PrepareScene() {
    // Prepare scene data for rendering
}

void VulkanDeferredRenderer::RenderScene(const Renderer2::DeferredSceneView& scene) {
    if (!m_initialized || !scene.sceneData) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Cannot render - not initialized");
        return;
    }
    LUMA_PROFILE_SCOPE(m_profileName + " Render");
    static_assert(kFrameSlots == VulkanMaterialLayout::kFramesInFlight);
    m_frameSlot = (m_frameSlot + 1) % kFrameSlots;
    m_commandBuffer = m_commands[m_frameSlot];
    {
        LUMA_PROFILE_SCOPE("Wait Frame Slot");
        vkWaitForFences(m_device, 1, &m_fences[m_frameSlot], VK_TRUE, std::numeric_limits<u64>::max());
    }
    vkResetCommandBuffer(m_commandBuffer, 0);
    m_stats = Profiling::FrameCounters{};

    // The previous frame has finished: content released since is unused now,
    // and this frame's material table copy can be published.
    if (m_garbagePending) {
        // A released cache entry may still be referenced by the other slot.
        vkWaitForFences(m_device, kFrameSlots, m_fences.data(), VK_TRUE, UINT64_MAX);
        m_meshes->CollectGarbage();
        m_textures->CollectGarbage();
        m_garbagePending = false;
    }
    m_materialPipelines->EndFrame();
    m_materialLayout->BeginFrame(m_frameSlot);
    m_materials->Flush(*m_materialLayout, *m_textures);

    const SceneView& source = *scene.sceneData;
    if (m_lumeniteHardware) {
        if (source.lumenite.enabled && (source.lumenite.debugMode & 0x40000000u))
            vkWaitForFences(m_device, kFrameSlots, m_fences.data(), VK_TRUE, UINT64_MAX);
        std::vector<std::pair<MeshHandle, const GpuMesh*>> rayMeshes;
        std::vector<Math::Mat4> rayTransforms;
        std::vector<VulkanLumeniteHardware::InstanceMaterials> rayMaterials;
        rayMeshes.reserve(source.instanceCount);
        rayTransforms.reserve(source.instanceCount);
        rayMaterials.reserve(source.instanceCount);
        for (u32 i = 0; i < source.instanceCount; ++i) {
            const SceneInstance& instance = source.instances[i];
            const MeshHandle key = instance.mesh != kInvalidHandle ? instance.mesh : PrimitiveMesh(instance.primitive);
            rayMeshes.emplace_back(key, ResolveMesh(instance));
            rayTransforms.push_back(instance.model);
            VulkanLumeniteHardware::InstanceMaterials colors{};
            for (u32 section = 0; section < kMaxSectionMaterials; ++section) {
                colors[section] = m_materials->RayAlbedo(instance.sectionMaterials[section]);
            }
            rayMaterials.push_back(colors);
        }
        if (!m_lumeniteHardware->Prepare(source, rayMeshes, rayTransforms, rayMaterials) &&
            (source.lumenite.debugMode & 0x40000000u)) {
            LUMA_LOG_WARN("Lumenite", "Hardware backend fell back this frame: {}",
                          m_lumeniteHardware->Status());
        }
    }
    // Per-object data (bounds, world-to-local) for every instance.
    const auto frustum = Renderer2::Frustum::FromViewProj(scene.viewProjectionMatrix);
    m_worldBounds.resize(source.instanceCount);
    m_staticBounds.assign(source.instanceCount, true);
    m_visible.assign(source.instanceCount, true);
    m_instanceLods.assign(source.instanceCount, 0u);
    m_instanceObjects.assign(source.instanceCount, 0u);
    m_instanceCenters.assign(source.instanceCount, Math::Vec3{0.0f, 0.0f, 0.0f});
    for (u32 i = 0; i < source.instanceCount; ++i) {
        const SceneInstance& inst = source.instances[i];
        VulkanMaterialLayout::ObjectData object{};
        object.worldToLocal = Math::Inverse(inst.model);
        if (!inst.skinMatrices.empty()) {
            // Animated vertices may leave their bind-pose AABB; keep them out
            // of static frustum and shadow-caster culling.
            m_staticBounds[i] = false;
        }
        if (const GpuMesh* mesh = ResolveMesh(inst)) {
            const Math::Vec3 center = (mesh->boundsMin + mesh->boundsMax) * 0.5f;
            const Math::Vec3 extent = (mesh->boundsMax - mesh->boundsMin) * 0.5f;
            m_worldBounds[i] = Renderer2::TransformAabb(inst.model, mesh->boundsMin, mesh->boundsMax);
            for (u32 section = 0; section < mesh->sections.size(); ++section) {
                const auto* mat = m_materials->Drawable(SectionMaterial(inst, section));
                if (mat && mat->usesWPO) { m_staticBounds[i] = false; break; }
            }
            if (m_quality.frustumCulling && m_staticBounds[i] && !frustum.IntersectsAabb(m_worldBounds[i])) {
                m_visible[i] = false;
                ++m_stats.culledInstances;
            }
            const f32* m = inst.model.m;  // column-major
            const Math::Vec3 worldCenter{m[0] * center.x + m[4] * center.y + m[8] * center.z + m[12],
                                         m[1] * center.x + m[5] * center.y + m[9] * center.z + m[13],
                                         m[2] * center.x + m[6] * center.y + m[10] * center.z + m[14]};
            const f32 scale = std::max({Math::Length(Math::Vec3{inst.model.m[0], inst.model.m[1], inst.model.m[2]}),
                                        Math::Length(Math::Vec3{inst.model.m[4], inst.model.m[5], inst.model.m[6]}),
                                        Math::Length(Math::Vec3{inst.model.m[8], inst.model.m[9], inst.model.m[10]})});
            SetVec3(object.boundsCenterRadius, worldCenter, Math::Length(extent) * scale);
            // LOD by screen size (Unreal's LOD screen sizes): the coarsest LOD
            // whose threshold the bounding sphere has shrunk below, + bias.
            if (m_quality.meshLods && !mesh->lods.empty()) {
                const f32 radius = Math::Length(extent) * scale;
                const Math::Vec3 toCamera = worldCenter - scene.cameraPosition;
                const f32 distance = Math::Length(toCamera);
                const f32 halfTan = std::tan(std::max(scene.fov, 1e-3f) * 0.5f);
                const f32 screenSize = distance <= radius ? 1.0f : std::min(radius / (distance * halfTan), 1.0f);
                i32 lod = 0;
                for (usize l = 0; l < mesh->lods.size(); ++l) {
                    if (screenSize < mesh->lods[l].screenSize) lod = static_cast<i32>(l) + 1;
                }
                lod = std::clamp(lod + m_quality.lodBias, 0, static_cast<i32>(mesh->lods.size()));
                m_instanceLods[i] = static_cast<u32>(lod);
            }
            m_instanceCenters[i] = worldCenter;
            SetVec3(object.boundsExtent, extent, 0.0f);
        }
        m_instanceObjects[i] =
            m_materialLayout->AddObject(object, inst.skinInfluenceRanges,
                                        inst.skinInfluences, inst.skinMatrices);
    }
    const f32 width = static_cast<f32>(std::max(m_gBuffer.width, 1));
    const f32 height = static_cast<f32>(std::max(m_gBuffer.height, 1));
    VulkanMaterialLayout::FrameData view{};
    view.view = scene.viewMatrix;
    view.proj = scene.projectionMatrix;
    view.viewProj = scene.viewProjectionMatrix;
    view.invViewProj = Math::Inverse(scene.viewProjectionMatrix);
    view.prevViewProj = scene.viewProjectionMatrix;
    // TAA (main viewport only): render the G-buffer with a sub-pixel jittered
    // projection so successive frames sample different coverage; TAA resolves
    // them. prevViewProj carries the previous frame's un-jittered VP (for the
    // resolve reprojection), tracked here each frame.
    const bool taaActive = (m_snapshotKey == 0) && m_quality.taa && (m_taaRenderPass != VK_NULL_HANDLE);
    if (taaActive) {
        const Math::Vec2 jitter = JitterOffsetPixels(static_cast<u64>(m_frameIndex));
        const Math::Mat4 jProj = ApplyJitter(scene.projectionMatrix, jitter,
                                             static_cast<u32>(m_gBuffer.width),
                                             static_cast<u32>(m_gBuffer.height));
        view.proj = jProj;
        view.viewProj = jProj * scene.viewMatrix;
        // m_prevViewProj still holds the previous frame's un-jittered VP here;
        // RecordTaa consumes it and then advances it to this frame's VP.
        view.prevViewProj = m_hasPrevViewProj ? m_prevViewProj : scene.viewProjectionMatrix;
    }
    SetVec3(view.camPos, scene.cameraPosition);
    view.time[0] = scene.time;
    view.time[1] = scene.deltaTime;
    view.time[2] = static_cast<f32>(m_frameIndex++);
    view.viewport[0] = width;
    view.viewport[1] = height;
    view.viewport[2] = 1.0f / width;
    view.viewport[3] = 1.0f / height;
    m_mainViewOffset = m_materialLayout->AddView(view);

    LightingUBO lighting{};
    lighting.invViewProj = Math::Inverse(scene.viewProjectionMatrix);
    SetVec3(lighting.camPos, scene.cameraPosition);
    SetVec3(lighting.camForward, scene.cameraDirection);
    const LightingParams fallback{};
    const LightingParams& params = scene.lightingParams ? *scene.lightingParams : fallback;
    SetVec3(lighting.sunDir, params.sunDirection);
    SetVec3(lighting.sunColor, params.sunColor, params.sunIntensity);
    SetVec3(lighting.skyZenith, params.skyZenith);
    SetVec3(lighting.skyHorizon, params.skyHorizon, params.iblIntensity);
    SetVec3(lighting.groundColor, params.groundColor);
    FillAtmosphereParams(lighting.atmo, source.sky);
    const u32 activeLightCount = std::min(source.lightCount, kMaxSceneLightsCap);
    lighting.params[0] = static_cast<f32>(activeLightCount);

    // Cascaded sun shadows: fit stable cascades to the camera frustum (capped
    // at the shadow distance). The depth passes are recorded below.
    Renderer2::SunCascadeInput cascadeIn;
    cascadeIn.view = scene.viewMatrix;
    cascadeIn.fovYRadians = scene.fov;
    cascadeIn.aspect = static_cast<f32>(std::max(m_gBuffer.width, 1)) /
                       static_cast<f32>(std::max(m_gBuffer.height, 1));
    cascadeIn.nearZ = scene.nearPlane;
    cascadeIn.farZ = std::min({scene.farPlane, params.shadowDistance, m_quality.maxShadowDistance});
    cascadeIn.sunDirection = params.sunDirection;
    cascadeIn.cascadeCount = std::min(params.cascadeCount, m_quality.maxCascades);
    cascadeIn.splitLambda = params.cascadeSplitLambda;
    cascadeIn.shadowMapSize = m_quality.shadowMapSize;
    cascadeIn.casterDistance = std::max(params.shadowDistance, 50.0f);
    const Renderer2::SunCascades cascades = Renderer2::FitSunCascades(cascadeIn);
    // No shadows once the sun is below the horizon (the sky is dark anyway).
    const bool sunShadows = m_quality.shadows && params.sunShadows && cascades.count > 0 &&
                            Math::Normalize(params.sunDirection).y > -0.05f;

    for (u32 c = 0; c < m_quality.maxCascades; ++c) {
        // A shadow view: the sun's matrix; camera data stays the main view's
        // so World Position Offset matches what the camera sees.
        VulkanMaterialLayout::FrameData cascadeView = view;
        cascadeView.viewProj = c < cascades.count ? cascades.viewProj[c] : Math::Mat4::Identity();
        cascadeView.invViewProj = Math::Inverse(cascadeView.viewProj);
        m_cascadeViewOffsets[c] = m_materialLayout->AddView(cascadeView);
    }
    m_materialLayout->EndFrame();

    lighting.params[1] = sunShadows ? 1.0f : 0.0f;
    lighting.params[2] = 1.0f / static_cast<f32>(m_quality.shadowMapSize);
    // w > 0.5: HDR environment on (background + IBL); w - 1 = background blur mip.
    {
        const f32 blur = m_environmentBlurLod >= 0.0f
            ? m_environmentBlurLod
            : std::max(static_cast<f32>(m_environmentMips) - 8.0f, 0.0f);  // ~128 px wide
        lighting.params[3] = (m_useEnvironment && source.sky.enabled) ? 1.0f + blur : 0.0f;
    }
    lighting.shadowParams[0] = params.shadowSoftness;
    lighting.shadowParams[1] = static_cast<f32>(cascades.count);
    lighting.shadowParams[2] = params.shadowBias;
    lighting.shadowParams[3] = params.normalBias;
    for (u32 c = 0; c < kCascadesUBO; ++c) {
        const bool used = c < cascades.count;
        lighting.cascadeViewProj[c] = used ? cascades.viewProj[c] : Math::Mat4::Identity();
        lighting.cascadeSplits[c] = used ? cascades.splitFar[c] : 0.0f;
        lighting.cascadeTexel[c] = used ? cascades.texelWorldSize[c] : 0.0f;
    }
    // Sky light ambient comes from the captured atmosphere whenever the sky is
    // on (the HDR-environment thumbnail path keeps its own environment map).
    const bool skyLightOn = source.sky.enabled && !m_useEnvironment;
    lighting.skyLight[0] = skyLightOn ? 1.0f : 0.0f;
    lighting.skyLight[1] = static_cast<f32>(VulkanSkyLight::kMipCount - 1);
    // z = viewport view mode (deferred_lighting.frag); the composite pass
    // bypasses exposure / tone mapping / bloom for the visualizations.
    lighting.skyLight[2] = static_cast<f32>(static_cast<u32>(source.viewMode));
    // w = SSAO enabled (main viewport only; deferred_lighting.frag multiplies the
    // ambient AO by the SSAO target when set). Buffer visualizations skip it.
    const bool ssaoActive = (m_snapshotKey == 0) && source.postProcess.ssaoEnabled &&
                            (m_ssaoRenderPass != VK_NULL_HANDLE) && !BypassesPostProcess(source.viewMode);
    lighting.skyLight[3] = ssaoActive ? 1.0f : 0.0f;
    m_viewMode = source.viewMode;

    // Lumenite GI UBO + probe SSBO upload
    const LumeniteParams& lum = source.lumenite;
    const bool hardwareGI = m_lumeniteHardware && m_lumeniteHardware->IsActive();
    // 3 = hardware DDGI + per-pixel final gather (denoised, binding 20).
    const bool finalGather = hardwareGI && m_luminiteRays && m_nrd && m_denoiseInputs &&
                             m_luminiteRays->Width() == static_cast<u32>(m_gBuffer.width) &&
                             m_nrd->Width() == static_cast<u32>(m_gBuffer.width) &&
                             m_denoiseInputs->Width() == static_cast<u32>(m_gBuffer.width);
    lighting.lumenite0[0] = finalGather ? 3.0f : hardwareGI ? 2.0f : (lum.enabled ? 1.0f : 0.0f);
    // Each slot has passed its fence. Refresh the atlas views after volume replacement.
    std::array<VkDescriptorImageInfo, 3> probeTextures;
    probeTextures.fill({m_gBuffer.sampler, m_shadowArrayView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    if (hardwareGI) probeTextures = m_lumeniteHardware->ProbeTextures();
    VkWriteDescriptorSet probeWrites[3]{};
    for (u32 i = 0; i < probeTextures.size(); ++i) {
        auto& write = probeWrites[i];
        write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_lightingSets[m_frameSlot];
        write.dstBinding = 17+i;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &probeTextures[i];
    }
    vkUpdateDescriptorSets(m_device, 3, probeWrites, 0, nullptr);
    {
        VkDescriptorImageInfo gather{m_gBuffer.sampler, m_gBuffer.material.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        if (finalGather) gather = {m_gBuffer.sampler, m_nrd->DiffuseOutput().view, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = m_lightingSets[m_frameSlot];
        write.dstBinding = 20;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &gather;
        vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    }
    lighting.lumenite0[1] = lum.indirectIntensity;
    lighting.lumenite0[2] = lum.maxTraceDistance;
    lighting.lumenite0[3] = lum.emissiveContribution;
    SetVec3(lighting.lumenite1, lum.probeOrigin, lum.probeSpacing);
    lighting.lumenite2[0] = static_cast<f32>(lum.probeDimX);
    lighting.lumenite2[1] = static_cast<f32>(lum.probeDimY);
    lighting.lumenite2[2] = static_cast<f32>(lum.probeDimZ);
    lighting.lumenite2[3] = static_cast<f32>(lum.quality);
    constexpr u32 kReflectionsDisabledBit = 0x80000000u;
    lighting.lumenite3[0] = (lum.debugMode & kReflectionsDisabledBit) == 0 ? 1.0f : 0.0f;
    lighting.fogColorDensity[0] = source.fog.scatteringColor.x;
    lighting.fogColorDensity[1] = source.fog.scatteringColor.y;
    lighting.fogColorDensity[2] = source.fog.scatteringColor.z;
    lighting.fogColorDensity[3] = source.fog.density;
    lighting.fogLayer[0] = source.fog.height;
    lighting.fogLayer[1] = source.fog.falloff;
    lighting.fogLayer[2] = source.fog.anisotropy;
    lighting.fogLayer[3] = source.fog.maxDistance;
    lighting.volumeSampling[1] = lum.indirectDistance;
    lighting.volumeSampling[0] = static_cast<f32>(source.fog.steps);
    lighting.lumenite3[1] = lum.resolutionScale;
    lighting.lumenite3[2] = lum.temporalAccumulation ? 1.0f : 0.0f;
    lighting.lumenite3[3] = lum.spatialFiltering ? 1.0f : 0.0f;
    if ((!m_lumeniteHardware || !m_lumeniteHardware->IsActive()) &&
        lum.probeIrradiance && lum.probeCount > 0 && m_lumeniteProbeBuffers[m_frameSlot].mapped) {
        const u32 copyCount = std::min(lum.probeCount, kMaxLumeniteProbes);
        std::memcpy(m_lumeniteProbeBuffers[m_frameSlot].mapped, lum.probeIrradiance,
                    copyCount * sizeof(Math::Vec4));
    }
    // Fill the deferred light SSBO (all active lights) and mirror the first
    // kMaxLights into the UBO array the forward/translucent pass still reads.
    GpuLight* gpuLights = static_cast<GpuLight*>(m_lightBuffers[m_frameSlot].mapped);
    for (u32 i = 0; i < activeLightCount; ++i) {
        const SceneLight& src = source.lights[i];
        GpuLight dst{};
        SetVec3(dst.posType, src.position, static_cast<f32>(src.type));
        SetVec3(dst.dirRange, Math::Normalize(src.direction), src.range);
        SetVec3(dst.color, src.color, src.intensity);
        dst.spot[0] = src.cosInner;
        dst.spot[1] = src.cosOuter;
        dst.spot[2] = std::max(src.falloffExponent, 0.0f);
        // Area shape fields drive LTC-style area shading; the Low tier (and any
        // tier with area lights disabled) zeroes them so lights stay punctual.
        const f32 areaScale = m_quality.ltcAreaLights ? 1.0f : 0.0f;
        dst.spot[3] = std::max(src.sourceRadius, 0.0f) * areaScale;
        dst.area[0] = std::max(src.sourceLength, 0.0f) * areaScale;
        dst.area[1] = std::max(src.rectWidth, 0.0f) * areaScale;
        dst.area[2] = std::max(src.rectHeight, 0.0f) * areaScale;
        dst.area[3] = src.oneSided ? 1.0f : 0.0f;  // flags: x bit = one-sided
        SetVec3(dst.extra, Math::Normalize(src.tubeAxis), 0.0f);  // tube length axis
        gpuLights[i] = dst;
        if (i < kMaxLights) lighting.lights[i] = dst;
    }
    std::memcpy(m_lightingUBOs[m_frameSlot].mapped, &lighting, sizeof(lighting));
    {
        // Scene textures (material_frame.glsl order): scene-colour copy,
        // depth, G-buffer A/B/C, shading-model data, Post Process Input 0.
        m_materialLayout->SetSceneTextures(m_frameSlot,
                                           {m_gBuffer.sceneColor.view, m_gBuffer.depth.view, m_gBuffer.albedo.view, m_gBuffer.normal.view,
                                            m_gBuffer.material.view, m_gBuffer.custom.view, m_gBuffer.ppInput.view},
                                           m_gBuffer.sampler);
        VulkanMaterialLayout::Lighting l;
        l.ubo = m_lightingUBOs[m_frameSlot].buffer;
        l.uboSize = sizeof(LightingUBO);
        l.shadowMap = m_shadowArrayView;
        l.shadowSampler = m_shadowSampler;
        l.environment = m_environmentView;
        l.environmentSampler = m_environmentSampler;
        l.skyCube = m_skyLight->FilteredCubeView();
        l.skySampler = m_skyLight->Sampler();
        l.skyLayout = VulkanSkyLight::kCubeLayout;
        l.skySH = m_skyLight->SHBuffer();
        l.skySHSize = m_skyLight->SHBufferSize();
        m_materialLayout->SetLighting(m_frameSlot, l);
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(m_commandBuffer, &beginInfo) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to begin command buffer");
        return;
    }
    // Sky light capture (compute; records nothing unless the sky changed).
    // Always called so the first frame initializes the cubes before lighting
    // samples them.
    m_gpuTimer->BeginFrame(m_commandBuffer, m_frameSlot);
    if (m_fluidPipelines[0] && (source.fluidDomainCount || !m_fluidDomains.empty())) {
        static bool reportedFluidDispatch = false;
        if (!reportedFluidDispatch) {
            LUMA_LOG_INFO("VulkanDeferredRenderer", "Fluid viewport dispatch: {} domains, compute {}",
                          source.fluidDomainCount, m_fluidPipelines[0] ? "ready" : "unavailable");
            reportedFluidDispatch = true;
        }
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Fluid GPU Simulation");
        RecordFluidSimulation(source, scene.deltaTime);
    }
    // GPU particle simulation (SimulationTarget::GPU emitters): compute spawn /
    // update / collision / compact before the color pass begins.
    if (m_gpuParticleSim && source.gpuEmitterCount > 0) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "GPU Particle Simulation");
        SimulateGpuParticles(source, scene.deltaTime);
    }
    // All viewport targets, the adapted exposure, and the UI sampling the previous
    // output share one graphics queue. Order their reuse without a CPU fence.
    VkMemoryBarrier reuse{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    reuse.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    reuse.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &reuse, 0, nullptr, 0, nullptr);
    {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Sky Light Capture");
        m_skyLight->Record(m_commandBuffer, lighting.atmo, scene.cameraPosition);
    }
    auto barrier = [&](VkImage image, VkImageAspectFlags aspect, VkImageLayout oldLayout, VkImageLayout newLayout, VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldLayout; b.newLayout = newLayout; b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = image; b.subresourceRange = {aspect, 0, 1, 0, 1}; b.srcAccessMask = srcAccess; b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    {
        const VkImageLayout oldColorLayout = m_gBufferInitialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        const VkAccessFlags oldColorAccess = m_gBufferInitialized ? VK_ACCESS_SHADER_READ_BIT : 0;
        const VkPipelineStageFlags oldColorStage = m_gBufferInitialized ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        barrier(m_gBuffer.albedo.image, VK_IMAGE_ASPECT_COLOR_BIT, oldColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, oldColorAccess, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, oldColorStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(m_gBuffer.normal.image, VK_IMAGE_ASPECT_COLOR_BIT, oldColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, oldColorAccess, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, oldColorStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(m_gBuffer.material.image, VK_IMAGE_ASPECT_COLOR_BIT, oldColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, oldColorAccess, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, oldColorStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(m_gBuffer.emissive.image, VK_IMAGE_ASPECT_COLOR_BIT, oldColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, oldColorAccess, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, oldColorStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(m_gBuffer.custom.image, VK_IMAGE_ASPECT_COLOR_BIT, oldColorLayout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, oldColorAccess, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, oldColorStage, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        if (!m_gBufferInitialized) {
            // Copies material shaders may sample before anything was copied
            // into them: give them a defined, readable layout once.
            for (VkImage image : {m_gBuffer.sceneColor.image, m_gBuffer.ppInput.image}) {
                barrier(image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            }
        }
    }
    barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
            m_gBufferInitialized ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            m_gBufferInitialized ? VK_ACCESS_SHADER_READ_BIT : 0,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            m_gBufferInitialized ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);
    VkClearValue clears[6]{}; clears[0].color = {{0, 0, 0, 1}}; clears[1].color = {{0.5f, 0.5f, 1, 1}}; clears[2].color = {{0, 0.5f, 1, 0}}; clears[3].color = {{0, 0, 0, 0}}; clears[4].color = {{0, 0, 0, 0}}; clears[5].depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; rp.renderPass = m_gBuffer.renderPass; rp.framebuffer = m_gBuffer.framebuffer; rp.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}; rp.clearValueCount = 6; rp.pClearValues = clears;
    const u32 gbufferScope = m_gpuTimer->Begin(m_commandBuffer, "G-Buffer");
    vkCmdBeginRenderPass(m_commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport viewport{0, 0, static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height), 0, 1}; VkRect2D scissor{{0, 0}, {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}}; vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport); vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    BindMaterialSets(m_mainViewOffset);
    BuildDrawList(source, GpuPass::GBuffer, m_opaqueDraws);
    for (const auto& item : m_opaqueDraws) {
        DrawSection(source.instances[item.instance], m_instanceObjects[item.instance], GpuPass::GBuffer,
                    item.mesh, item.section, item.handle, *item.material, item.pipeline, item.lod);
    }
    vkCmdEndRenderPass(m_commandBuffer);
    m_gpuTimer->End(m_commandBuffer, gbufferScope);
    barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    // The lighting pass clears the light buffer: its previous contents (last
    // frame's, or none on the first frame) are discarded.
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    // Sun cascade depth passes (always recorded so every layer is cleared and
    // in SHADER_READ_ONLY before the lighting pass samples it).
    {
        // Unchanged cascades and casters: reuse last frame's shadow maps.
        const u64 shadowKey = ShadowCacheKey(source, cascades, sunShadows);
        if (m_shadowCacheValid && m_shadowImageInitialized && shadowKey == m_shadowCacheKey) {
            ++m_shadowCacheHits;
        } else {
            GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Sun Shadows");
            RecordSunShadows(source, cascades, sunShadows);
            m_shadowCacheKey = shadowKey;
            m_shadowCacheValid = shadowKey != 0;
        }
    }
    m_shadowImageInitialized = true;
    // SSAO (main viewport only): fills m_ssaoTarget from depth+normals before the
    // lighting pass samples it (binding 11). Off -> target stays 1.0 (no change).
    if (m_snapshotKey == 0 && source.postProcess.ssaoEnabled && m_ssaoRenderPass != VK_NULL_HANDLE &&
        !BypassesPostProcess(source.viewMode)) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "SSAO");
        RecordSsao(scene);
    }
    if (m_denoiseInputs && m_lumeniteHardware && m_lumeniteHardware->IsActive()) {
        // GBuffer normals are SHADER_READ_ONLY and depth DEPTH_STENCIL_READ_ONLY
        // after the pass; make their writes visible to compute.
        VkMemoryBarrier gbufferWrites{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        gbufferWrites.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        gbufferWrites.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(m_commandBuffer,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &gbufferWrites, 0, nullptr, 0, nullptr);
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Luminite Denoise Inputs");
        m_denoiseInputs->Record(m_commandBuffer, Math::Inverse(scene.projectionMatrix));
    }
    if (m_lumeniteHardware && m_lumeniteHardware->IsActive()) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Lumenite Hardware DDGI");
        if (!m_lumeniteHardware->Record(m_commandBuffer, m_frameSlot,
                                        m_lumeniteProbeBuffers[m_frameSlot], source)) {
            LUMA_LOG_WARN("Lumenite", "Hardware DDGI dispatch failed; retaining the last valid probes");
        }
    }
    if (finalGather) {
        // Final gather reads the GBuffer (written by the geometry pass) and the
        // DDGI cache (blended by compute above) from ray tracing shaders.
        VkMemoryBarrier toRays{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        toRays.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        toRays.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(m_commandBuffer,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                 VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                             VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR, 0, 1, &toRays, 0, nullptr, 0, nullptr);
        {
            GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Luminite Final Gather");
            m_luminiteRays->RecordFinalGather(
                m_commandBuffer, m_lumeniteHardware->RaySet(),
                {Math::Inverse(scene.viewProjectionMatrix), scene.cameraPosition, m_luminiteFrame});
        }
        // NRD reads the noisy gather (ray tracing) and the guide buffers (compute).
        VkMemoryBarrier toDenoise{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        toDenoise.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        toDenoise.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(m_commandBuffer,
                             VK_PIPELINE_STAGE_RAY_TRACING_SHADER_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &toDenoise, 0, nullptr, 0, nullptr);
        const auto input = [](const auto& t) { return NrdIntegration::Texture{t.image, t.view, t.format}; };
        NrdIntegration::Inputs inputs;
        inputs.motion = input(m_denoiseInputs->Motion());
        inputs.normalRoughness = input(m_denoiseInputs->NormalRoughness());
        inputs.viewZ = input(m_denoiseInputs->ViewZ());
        inputs.diffuseRadianceHitDist = input(m_luminiteRays->FinalGather());
        NrdIntegration::Frame frame;
        frame.view = scene.viewMatrix;
        frame.projection = scene.projectionMatrix;
        frame.frameIndex = m_luminiteFrame;
        bool denoised = false;
        {
            GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Luminite NRD Diffuse");
            denoised = m_nrd->Denoise(m_commandBuffer, m_frameSlot, frame, inputs);
        }
        if (!denoised) {
            // The lighting UBO already selects the denoised gather; clear it so
            // this frame composites no indirect diffuse rather than stale data.
            LUMA_LOG_WARN("Luminite", "NRD denoise failed; final gather cleared for this frame");
            VkImageMemoryBarrier clearBarrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            clearBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            clearBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            clearBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            clearBarrier.srcQueueFamilyIndex = clearBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            clearBarrier.image = m_nrd->DiffuseOutput().image;
            clearBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &clearBarrier);
            const VkClearColorValue zero{};
            vkCmdClearColorImage(m_commandBuffer, m_nrd->DiffuseOutput().image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1,
                                 &clearBarrier.subresourceRange);
        }
        VkMemoryBarrier toLighting{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        toLighting.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        toLighting.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &toLighting, 0, nullptr, 0, nullptr);
        ++m_luminiteFrame;
    }
    {
        // Clustered light culling (compute) before the lighting pass.
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "ClusterCull");
        RecordClusterCull(scene);
    }
    const u32 lightingScope = m_gpuTimer->Begin(m_commandBuffer, "Lighting");
    VkClearValue lightClear{}; lightClear.color = {{0, 0, 0, 1}}; VkRenderPassBeginInfo lightRp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; lightRp.renderPass = m_gBuffer.lightingRenderPass; lightRp.framebuffer = m_gBuffer.lightingFramebuffer; lightRp.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}; lightRp.clearValueCount = 1; lightRp.pClearValues = &lightClear; vkCmdBeginRenderPass(m_commandBuffer, &lightRp, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport); vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor); const bool rayReflect = hardwareGI && m_lumeniteHardware->reflectionPipeline && lighting.lumenite3[0] > 0;
    const VkDescriptorSet sets[] = {m_lightingSets[m_frameSlot], rayReflect ? m_lumeniteHardware->RaySet() : VK_NULL_HANDLE};
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, rayReflect ? m_lumeniteHardware->reflectionPipeline : m_lightingPipeline);
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, rayReflect ? m_lumeniteHardware->reflectionLayout : m_lightingLayout, 0, rayReflect ? 2 : 1, sets, 0, nullptr);
     vkCmdDraw(m_commandBuffer, 3, 1, 0, 0); vkCmdEndRenderPass(m_commandBuffer);
    m_gpuTimer->End(m_commandBuffer, lightingScope);
    ++m_stats.drawCalls;
    if (source.ocean.enabled || (source.shallowWater && source.shallowWaterCount > 0)) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Water");
        RecordOcean(source, scene);
    }
    if (m_gridPass && source.grid.enabled) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Grid");
        barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_ACCESS_SHADER_READ_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_ACCESS_SHADER_READ_BIT,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);

        VkRenderingAttachmentInfo gridColor{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        gridColor.imageView = m_gBuffer.lightAccum.view;
        gridColor.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        gridColor.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        gridColor.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo gridDepth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        gridDepth.imageView = m_gBuffer.depth.view;
        gridDepth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        gridDepth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        gridDepth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo gridRendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        gridRendering.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
        gridRendering.layerCount = 1;
        gridRendering.colorAttachmentCount = 1;
        gridRendering.pColorAttachments = &gridColor;
        gridRendering.pDepthAttachment = &gridDepth;
        vkCmdBeginRendering(m_commandBuffer, &gridRendering);
        vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
        m_gridPass->Record(m_commandBuffer, source.grid, scene.viewMatrix,
                           scene.viewProjectionMatrix, m_frameSlot);
        vkCmdEndRendering(m_commandBuffer);
        barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }

    // --- Translucency: forward-lit, sorted, over the opaque scene (+ grid).
    {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Translucency");
        RecordTranslucency(source, scene.cameraPosition);
    }
    if (source.fluidDomains && source.fluidDomainCount > 0 && m_fluidSurfacePipeline) {
        auto transition = [&](VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                              VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                              VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.oldLayout = oldLayout;
            barrier.newLayout = newLayout;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            barrier.srcAccessMask = srcAccess;
            barrier.dstAccessMask = dstAccess;
            vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        };
        transition(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                   VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT);
        transition(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy copy{};
        copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.dstSubresource = copy.srcSubresource;
        copy.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height), 1};
        vkCmdCopyImage(m_commandBuffer, m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        transition(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        transition(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                   VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    m_lumexHazeCount = 0;
    if ((source.particles && source.particleCount > 0 && m_lumexPipeline != VK_NULL_HANDLE) ||
        (source.meshParticles && source.meshParticleCount > 0 && m_lumexMeshPipeline != VK_NULL_HANDLE) ||
        (source.segmentParticles && source.segmentParticleCount > 0 && m_lumexRibbonPipeline != VK_NULL_HANDLE) ||
        (source.gpuEmitterCount > 0 && m_gpuParticleSim && m_lumexPipeline != VK_NULL_HANDLE)) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "LumeX Particles");
        RecordLumeXParticles(source, scene.viewMatrix, scene.viewProjectionMatrix);
    }
    if (source.fluidDomains && source.fluidDomainCount > 0 && FluidComputeAvailable()) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "Fluid Surface");
        RecordFluidSurface(source, scene.viewMatrix, scene.projectionMatrix, scene.viewProjectionMatrix);
    }
    if (source.volumetricParticles && source.volumetricParticleCount > 0 && source.volumetricSettings.enabled) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "LumeX Volumetric");
        RecordLumeXVolumetric(source, scene.viewMatrix, scene.viewProjectionMatrix);
    }
    if (m_lumexHazeCount > 0) {
        GpuScope gpu(m_gpuTimer.get(), m_commandBuffer, "LumeX Heat Haze");
        RecordLumeXHeatHaze();
    }
    // Temporal AA (main viewport only): resolve the jittered HDR scene against
    // reprojected history and copy the stabilized result back into lightAccum,
    // so the post chain below is unchanged. Off unless m_quality.taa.
    if (m_snapshotKey == 0 && m_quality.taa && m_taaRenderPass != VK_NULL_HANDLE) {
        RecordTaa(scene);
    }
    const u32 postScope = m_gpuTimer->Begin(m_commandBuffer, "Post Process");
    // --- Post-process materials placed before tone mapping (HDR scene).
    RecordPostProcessMaterials(source.postProcess, GpuPostProcessLocation::BeforeTonemapping,
                               m_gBuffer.lightAccum.image, m_gBuffer.lightAccum.view);

    // --- HDR post: bloom + exposure + tone map (composite), then FXAA on the
    // display-encoded result. Without the composite (resource failure) FXAA
    // falls back to the raw HDR buffer, which displays clamped/untonemapped.
    if (m_bloomEnabled && m_bloomCompositeFBO) {
        // Meter the final HDR scene (after lighting + grid) for auto exposure.
        if (m_quality.autoExposure && source.postProcess.autoExposure) {
            m_eyeAdaptation->Record(m_commandBuffer, static_cast<u32>(m_gBuffer.width),
                                    static_cast<u32>(m_gBuffer.height),
                                    source.postProcess, scene.deltaTime);
        }
        PostProcessParams post = source.postProcess;
        post.bloomEnabled &= m_quality.bloom;
        post.autoExposure &= m_quality.autoExposure;
        RecordBloom(post);
        // --- Post-process materials placed after tone mapping (display image).
        RecordPostProcessMaterials(source.postProcess, GpuPostProcessLocation::AfterTonemapping,
                                   m_bloomCompositeOutput.image, m_bloomCompositeOutput.view);
    } else {
        RecordPostProcessMaterials(source.postProcess, GpuPostProcessLocation::AfterTonemapping,
                                   m_gBuffer.lightAccum.image, m_gBuffer.lightAccum.view);
    }

    m_gpuTimer->End(m_commandBuffer, postScope);
    if (m_fxaaRenderPass && m_fxaaPipeline) {
        if (m_quality.fxaa) {
            const u32 fxaaScope = m_gpuTimer->Begin(m_commandBuffer, "FXAA");
            VkClearValue fxaaClear{}; fxaaClear.color = {{0, 0, 0, 1}};
            VkRenderPassBeginInfo fxaaRp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            fxaaRp.renderPass = m_fxaaRenderPass;
            fxaaRp.framebuffer = m_fxaaFramebuffer;
            fxaaRp.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
            fxaaRp.clearValueCount = 1;
            fxaaRp.pClearValues = &fxaaClear;
            vkCmdBeginRenderPass(m_commandBuffer, &fxaaRp, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
            vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fxaaPipeline);
            vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fxaaLayout, 0, 1, &m_fxaaSet, 0, nullptr);
            Math::Vec2 res{static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height)};
            vkCmdPushConstants(m_commandBuffer, m_fxaaLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(res), &res);
            vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
            vkCmdEndRenderPass(m_commandBuffer);
            m_gpuTimer->End(m_commandBuffer, fxaaScope);
        }
        const Attachment& output = DisplayAttachment();
        const u32 editorScope = m_gpuTimer->Begin(m_commandBuffer, "Editor Overlays");

        // Editor decorations on the final, display-encoded image: the
        // selection outline (Unreal-style), then the gizmo lines on top (no
        // depth test, so handles stay visible through geometry).
        bool anySelected = false;
        for (u32 i = 0; i < source.instanceCount; ++i) {
            anySelected = anySelected || (m_visible[i] && source.instances[i].selected && ResolveMesh(source.instances[i]));
        }
        const bool outline = m_selectionPass && m_selectionPass->Valid() && anySelected;
        const bool overlay = m_overlayPass && m_overlayPass->Valid() && source.overlayLines &&
                             source.overlayLineVertexCount >= 2;
        const bool depthLines = m_depthLinePass && m_depthLinePass->Valid() && source.lines &&
                                source.lineVertexCount >= 2;
        const bool overlaySurfaces = m_overlaySurfacePass && m_overlaySurfacePass->Valid() &&
                                     source.overlaySurfaces && source.overlaySurfaceVertexCount >= 3;
        if (outline) {
            m_selectionPass->RecordMask(m_commandBuffer, [&](VkCommandBuffer) {
                BindMaterialSets(m_mainViewOffset);
                for (u32 i = 0; i < source.instanceCount; ++i) {
                    if (!m_visible[i] || !source.instances[i].selected) continue;
                    DrawMaterialSections(source.instances[i], m_instanceObjects[i], GpuPass::SelectionMask);
                }
            });
        }
        if (outline || overlay || depthLines || overlaySurfaces) {
            VkImageMemoryBarrier toColor{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            toColor.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            toColor.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            toColor.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            toColor.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            toColor.srcQueueFamilyIndex = toColor.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toColor.image = output.image;
            toColor.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr,
                                 0, nullptr, 1, &toColor);
            VkRenderingAttachmentInfo finalColor{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            finalColor.imageView = output.view;
            finalColor.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            finalColor.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            finalColor.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo finalRendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
            finalRendering.renderArea.extent = {static_cast<u32>(m_gBuffer.width),
                                                static_cast<u32>(m_gBuffer.height)};
            finalRendering.layerCount = 1;
            finalRendering.colorAttachmentCount = 1;
            finalRendering.pColorAttachments = &finalColor;
            if (depthLines || overlaySurfaces) {
                // World lines tested (not written) against the scene depth, in
                // their own scope: its pipelines carry a depth format.
                VkRenderingAttachmentInfo sceneDepth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
                sceneDepth.imageView = m_gBuffer.depth.view;
                sceneDepth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
                sceneDepth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
                sceneDepth.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
                VkRenderingInfo depthRendering = finalRendering;
                depthRendering.pDepthAttachment = &sceneDepth;
                vkCmdBeginRendering(m_commandBuffer, &depthRendering);
                if (depthLines) {
                    m_depthLinePass->Record(m_commandBuffer, source.lines, source.lineVertexCount,
                                            scene.viewProjectionMatrix, static_cast<u32>(m_gBuffer.width),
                                            static_cast<u32>(m_gBuffer.height), 1.5f, m_frameSlot);
                }
                if (overlaySurfaces) {
                    m_overlaySurfacePass->Record(m_commandBuffer, source.overlaySurfaces,
                                                  source.overlaySurfaceVertexCount,
                                                  scene.viewProjectionMatrix,
                                                  static_cast<u32>(m_gBuffer.width),
                                                  static_cast<u32>(m_gBuffer.height), m_frameSlot);
                }
                vkCmdEndRendering(m_commandBuffer);
            }
            vkCmdBeginRendering(m_commandBuffer, &finalRendering);
            if (outline) m_selectionPass->RecordOutline(m_commandBuffer);
            if (overlay) {
                m_overlayPass->Record(m_commandBuffer, source.overlayLines,
                                      source.overlayLineVertexCount, scene.viewProjectionMatrix,
                                      static_cast<u32>(m_gBuffer.width),
                                      static_cast<u32>(m_gBuffer.height), 1.5f, m_frameSlot);
            }
            vkCmdEndRendering(m_commandBuffer);
            VkImageMemoryBarrier toRead = toColor;
            toRead.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            toRead.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            vkCmdPipelineBarrier(m_commandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                                 nullptr, 1, &toRead);
        }
        m_gpuTimer->End(m_commandBuffer, editorScope);
    }

    RecordSnapshot();
    m_gpuTimer->EndFrame(m_commandBuffer);
    m_stats.instances = source.instanceCount;
    Profiling::Global().Counters() += m_stats;
    if (vkEndCommandBuffer(m_commandBuffer) != VK_SUCCESS) return;
    {
        LUMA_PROFILE_SCOPE("Submit");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &m_commandBuffer;
        VK_CHECK(vkResetFences(m_device, 1, &m_fences[m_frameSlot]));
        VK_CHECK(vkQueueSubmit(m_graphicsQueue, 1, &submit, m_fences[m_frameSlot]));
    }
    m_gBufferInitialized = true;
}

bool VulkanDeferredRenderer::ReadFinalImage(std::vector<u8>& outRgba, u32& outWidth,
                                            u32& outHeight) {
    if (!m_initialized || !m_gBufferInitialized || DisplayAttachment().image == VK_NULL_HANDLE) {
        return false;
    }
    vkWaitForFences(m_device, 1, &m_fences[m_frameSlot], VK_TRUE, std::numeric_limits<u64>::max());
    const u32 width = static_cast<u32>(m_gBuffer.width);
    const u32 height = static_cast<u32>(m_gBuffer.height);
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(width) * height * 8;  // RGBA16F
    GpuBuffer staging = CreateBuffer(m_physicalDevice, m_device, bytes,
                                     VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                     true);
    if (!staging.mapped) {
        DestroyBuffer(m_device, staging);
        return false;
    }
    VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_commandPool);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = DisplayAttachment().image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {width, height, 1};
    vkCmdCopyImageToBuffer(cmd, DisplayAttachment().image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           staging.buffer, 1, &region);
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    EndOneTimeCommands(m_device, m_commandPool, m_graphicsQueue, cmd);

    // The image holds display-encoded values in [0, 1].
    const u16* half = static_cast<const u16*>(staging.mapped);
    outRgba.resize(static_cast<usize>(width) * height * 4);
    for (usize i = 0; i < outRgba.size(); ++i) {
        const f32 v = i % 4 == 3 ? 1.0f : std::clamp(HalfToFloat(half[i]), 0.0f, 1.0f);
        outRgba[i] = static_cast<u8>(v * 255.0f + 0.5f);
    }
    DestroyBuffer(m_device, staging);
    outWidth = width;
    outHeight = height;
    return true;
}

const VulkanDeferredRenderer::Attachment* VulkanDeferredRenderer::GetLightAccumulationBuffer() const {
    return &m_gBuffer.lightAccum;
}

// --- Bloom Resources -----------------------------------------------------------

bool VulkanDeferredRenderer::CreateBloomResources() {
    // Create bloom sampler
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.maxLod = 1.0f;
    if (vkCreateSampler(m_device, &samplerInfo, nullptr, &m_bloomSampler) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom sampler");
        return false;
    }

    // Create bloom render pass (single color attachment, sampled input)
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = kLightFormat;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;

    // In: earlier passes' color writes / shader reads must finish before this
    // pass writes. Out: this pass's color writes must be visible to the next
    // pass, which samples them in its fragment shader.
    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT |
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &colorAttachment;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 2;
    rpInfo.pDependencies = deps;
    if (vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_bloomRenderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom render pass");
        return false;
    }
    // Upsample variant: LOAD the target (it holds that mip's downsample) so the
    // additively blended upsample accumulates onto it. Differs only in load op
    // and initial layout, so it is render-pass compatible with the one above
    // (same pipelines and framebuffers work with both).
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (vkCreateRenderPass(m_device, &rpInfo, nullptr, &m_bloomUpRenderPass) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom upsample render pass");
        return false;
    }
    m_bloomChainPrimed = false;  // new mips: run the chain at least once

    // Create descriptor set layout for bloom (single sampled texture)
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &binding;
    if (vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &m_bloomSetLayout) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom descriptor set layout");
        return false;
    }

    // Create bloom pipeline layout (push constant: texelSize, threshold, intensity, filterRadius)
    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(f32) * 5; // texelSize(2) + threshold + intensity + filterRadius
    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &m_bloomSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushRange;
    if (vkCreatePipelineLayout(m_device, &pipelineLayoutInfo, nullptr, &m_bloomDownsampleLayout) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom downsample pipeline layout");
        return false;
    }
    // Reuse same layout for upsample and composite
    if (vkCreatePipelineLayout(m_device, &pipelineLayoutInfo, nullptr, &m_bloomUpsampleLayout) != VK_SUCCESS) return false;

    // Composite layout: scene + bloom + eye-adaptation exposure buffer
    VkDescriptorSetLayoutBinding compositeBindings[3]{};
    compositeBindings[0].binding = 0;
    compositeBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    compositeBindings[0].descriptorCount = 1;
    compositeBindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    compositeBindings[1].binding = 1;
    compositeBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    compositeBindings[1].descriptorCount = 1;
    compositeBindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    compositeBindings[2].binding = 2;
    compositeBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    compositeBindings[2].descriptorCount = 1;
    compositeBindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo compositeLayoutInfo{};
    compositeLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    compositeLayoutInfo.bindingCount = 3;
    compositeLayoutInfo.pBindings = compositeBindings;
    if (vkCreateDescriptorSetLayout(m_device, &compositeLayoutInfo, nullptr,
                                   &m_bloomCompositeSetLayout) != VK_SUCCESS) {
        return false;
    }
    VkPushConstantRange compositePush{};
    compositePush.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    compositePush.offset = 0;
    compositePush.size = sizeof(f32) * 17; // bloom/exposure/tonemap (8) + color grading (9)
    VkPipelineLayoutCreateInfo compositeLayoutInfo2{};
    compositeLayoutInfo2.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    compositeLayoutInfo2.setLayoutCount = 1;
    compositeLayoutInfo2.pSetLayouts = &m_bloomCompositeSetLayout;
    compositeLayoutInfo2.pushConstantRangeCount = 1;
    compositeLayoutInfo2.pPushConstantRanges = &compositePush;
    if (vkCreatePipelineLayout(m_device, &compositeLayoutInfo2, nullptr, &m_bloomCompositeLayout) != VK_SUCCESS) return false;

    // Create bloom pipelines
    // `additive`: blend ONE+ONE onto the target (upsample accumulation).
    auto createBloomPipeline = [&](VkPipelineLayout layout, const std::string& fragShader,
                                   VkPipeline& pipeline, bool additive) -> bool {
        // glslc emits "<name>.frag.spv" (see the shader list in CMakeLists).
        VkShaderModule vertModule = LoadShaderModule(m_device, m_shaderDir + "/deferred_lighting.vert.spv");
        VkShaderModule fragModule = LoadShaderModule(m_device, m_shaderDir + "/" + fragShader + ".frag.spv");
        if (!vertModule || !fragModule) {
            if (vertModule) vkDestroyShaderModule(m_device, vertModule, nullptr);
            if (fragModule) vkDestroyShaderModule(m_device, fragModule, nullptr);
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to load bloom shader: {}", fragShader);
            return false;
        }
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertModule;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragModule;
        stages[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vertInput{};
        vertInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blendAttachment{};
        blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        blendAttachment.blendEnable = additive ? VK_TRUE : VK_FALSE;
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo colorBlending{};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlending.attachmentCount = 1;
        colorBlending.pAttachments = &blendAttachment;
        VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = 2;
        dynamicState.pDynamicStates = dynamicStates;
        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = &vertInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = layout;
        pipelineInfo.renderPass = m_bloomRenderPass;
        bool ok = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline) == VK_SUCCESS;
        vkDestroyShaderModule(m_device, vertModule, nullptr);
        vkDestroyShaderModule(m_device, fragModule, nullptr);
        return ok;
    };

    if (!createBloomPipeline(m_bloomDownsampleLayout, "bloom_downsample", m_bloomDownsamplePipeline, false)) return false;
    if (!createBloomPipeline(m_bloomUpsampleLayout, "bloom_upsample", m_bloomUpsamplePipeline, true)) return false;
    if (!createBloomPipeline(m_bloomCompositeLayout, "bloom_composite", m_bloomCompositePipeline, false)) return false;

    return CreateBloomTargets();
}

bool VulkanDeferredRenderer::CreateBloomTargets() {
    // Calculate mip chain sizes (half each level, min 1x1)
    i32 mipW = m_gBuffer.width / 2;
    i32 mipH = m_gBuffer.height / 2;
    for (u32 i = 0; i < kBloomMips; ++i) {
        mipW = std::max(mipW, 1);
        mipH = std::max(mipH, 1);
        m_bloomMips[i].width = mipW;
        m_bloomMips[i].height = mipH;

        // Each mip's image must be exactly its own size: the passes sample it
        // across UV 0..1, so a larger image would expose stale texels.
        if (!CreateAttachment(kLightFormat,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                              &m_bloomMips[i].color, mipW, mipH)) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom mip {} texture", i);
            return false;
        }

        // Create framebuffer
        VkFramebufferCreateInfo fboInfo{};
        fboInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fboInfo.renderPass = m_bloomRenderPass;
        fboInfo.attachmentCount = 1;
        fboInfo.pAttachments = &m_bloomMips[i].color.view;
        fboInfo.width = static_cast<u32>(mipW);
        fboInfo.height = static_cast<u32>(mipH);
        fboInfo.layers = 1;
        if (vkCreateFramebuffer(m_device, &fboInfo, nullptr, &m_bloomMips[i].downFBO) != VK_SUCCESS) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom mip {} framebuffer", i);
            return false;
        }
        // Upsample FBO reads from this mip's color as input, writes to next higher mip
        // (for the upsample pass, the FBO of the *next* mip is used; this is allocated below)

        mipW /= 2;
        mipH /= 2;
    }

    // Create upsample FBOs (writes to the same mip level, uses the downsampled version as input)
    for (u32 i = kBloomMips - 1; i > 0; --i) {
        // Upsample writes to mip[i-1] (the higher-res level)
        // We reuse mip[i-1]'s downFBO since it targets the same attachment
        m_bloomMips[i].upFBO = m_bloomMips[i - 1].downFBO;
    }
    if (kBloomMips > 0) {
        m_bloomMips[0].upFBO = m_bloomMips[0].downFBO; // Final upsample writes back to mip 0
    }

    // Create descriptor pool
    u32 descriptorCount = kBloomMips * 2 + 1; // sets: down + up per mip + composite
    // One sampler per down/up set, plus two for the composite (scene + bloom),
    // plus the composite's eye-adaptation exposure buffer.
    VkDescriptorPoolSize poolSizes[2] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kBloomMips * 2 + 2},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = descriptorCount;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    if (vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &m_bloomPool) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom descriptor pool");
        return false;
    }

    // Allocate descriptor sets for each mip
    std::vector<VkDescriptorSetLayout> layouts(descriptorCount, m_bloomSetLayout);
    // Last one uses composite layout
    layouts.back() = m_bloomCompositeSetLayout;
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = m_bloomPool;
    allocInfo.descriptorSetCount = descriptorCount;
    allocInfo.pSetLayouts = layouts.data();
    std::vector<VkDescriptorSet> descSets(descriptorCount);
    if (vkAllocateDescriptorSets(m_device, &allocInfo, descSets.data()) != VK_SUCCESS) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to allocate bloom descriptor sets");
        return false;
    }

    // Assign descriptor sets to mips
    for (u32 i = 0; i < kBloomMips; ++i) {
        m_bloomMips[i].downSet = descSets[i];
        m_bloomMips[i].upSet = descSets[kBloomMips + i];
    }
    m_bloomCompositeSet = descSets[kBloomMips * 2];

    // Update descriptor sets
    auto updateDescriptor = [&](VkDescriptorSet set, VkImageView imageView) {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfo.imageView = imageView;
        imageInfo.sampler = m_bloomSampler;
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;
        vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    };

    // Downsample descriptors: read from source (lightAccum for first mip, previous mip for rest)
    updateDescriptor(m_bloomMips[0].downSet, m_gBuffer.lightAccum.view);
    for (u32 i = 1; i < kBloomMips; ++i) {
        updateDescriptor(m_bloomMips[i].downSet, m_bloomMips[i - 1].color.view);
    }

    // Upsample descriptors: read from current mip (which was just downsampled)
    for (u32 i = kBloomMips - 1; i > 0; --i) {
        updateDescriptor(m_bloomMips[i].upSet, m_bloomMips[i].color.view);
    }
    if (kBloomMips > 0) {
        updateDescriptor(m_bloomMips[0].upSet, m_bloomMips[0].color.view);
    }

    // Composite descriptor: scene + bloom
    {
        VkDescriptorImageInfo sceneInfo{};
        sceneInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        sceneInfo.imageView = m_gBuffer.lightAccum.view;
        sceneInfo.sampler = m_bloomSampler;
        VkDescriptorImageInfo bloomInfo{};
        bloomInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        bloomInfo.imageView = m_bloomMips[0].color.view; // Use mip 0 for final bloom
        bloomInfo.sampler = m_bloomSampler;
        VkDescriptorBufferInfo exposureInfo{m_eyeAdaptation->ExposureBuffer(), 0,
                                            m_eyeAdaptation->ExposureBufferSize()};
        VkWriteDescriptorSet writes[3]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = m_bloomCompositeSet;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].pImageInfo = &sceneInfo;
        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = m_bloomCompositeSet;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &bloomInfo;
        writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[2].dstSet = m_bloomCompositeSet;
        writes[2].dstBinding = 2;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[2].pBufferInfo = &exposureInfo;
        vkUpdateDescriptorSets(m_device, 3, writes, 0, nullptr);
    }

    // Create composite output texture
    if (!CreateAttachment(kLightFormat,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          &m_bloomCompositeOutput)) {
        LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom composite output");
        return false;
    }
    {
        VkFramebufferCreateInfo fboInfo{};
        fboInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fboInfo.renderPass = m_bloomRenderPass;
        fboInfo.attachmentCount = 1;
        fboInfo.pAttachments = &m_bloomCompositeOutput.view;
        fboInfo.width = static_cast<u32>(m_gBuffer.width);
        fboInfo.height = static_cast<u32>(m_gBuffer.height);
        fboInfo.layers = 1;
        if (vkCreateFramebuffer(m_device, &fboInfo, nullptr, &m_bloomCompositeFBO) != VK_SUCCESS) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "Failed to create bloom composite framebuffer");
            return false;
        }
    }

    m_bloomEnabled = true;
    LUMA_LOG_INFO("VulkanDeferredRenderer", "Bloom initialized ({} mips, {}x{} final)",
                  kBloomMips, m_gBuffer.width, m_gBuffer.height);
    return true;
}

void VulkanDeferredRenderer::RecordBloom(const PostProcessParams& pp) {
    if (!m_bloomEnabled || !m_bloomCompositeFBO || !m_commandBuffer) return;

    auto beginBloomPass = [&](VkRenderPass pass, VkFramebuffer fbo, i32 width, i32 height) {
        VkClearValue clear{};
        clear.color = {{0, 0, 0, 1}};
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = pass;
        rp.framebuffer = fbo;
        rp.renderArea.extent = {static_cast<u32>(width), static_cast<u32>(height)};
        rp.clearValueCount = 1;
        rp.pClearValues = &clear;
        vkCmdBeginRenderPass(m_commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp{0, 0, static_cast<f32>(width), static_cast<f32>(height), 0, 1};
        VkRect2D sc{{0, 0}, {static_cast<u32>(width), static_cast<u32>(height)}};
        vkCmdSetViewport(m_commandBuffer, 0, 1, &vp);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &sc);
    };

    // Push layouts match bloom_downsample/upsample/composite.frag.
    struct DownPush {
        f32 texelSize[2];
        f32 threshold;
        f32 knee;
        f32 prefilter;
    };
    struct UpPush {
        f32 texelSize[2];
        f32 unused0;
        f32 unused1;
        f32 filterRadius;
    };
    struct CompositePush {
        f32 bloomTint[4];  // rgb tint, w intensity
        f32 exposure;      // manual exposure, or compensation when auto
        f32 toneMapper;
        f32 autoExposure;  // 1 = also multiply by the eye adaptation exposure
        f32 pad;
        // Color grading (mirrors bloom_composite.frag Params / ColorGrade.cpp).
        f32 gradeEnabled;
        f32 gradeSaturation;
        f32 gradeContrast;
        f32 gradeGamma;
        f32 gradeTintR;
        f32 gradeTintG;
        f32 gradeTintB;
        f32 gradeTemperature;
        f32 gradeTintStrength;
    };

    // The down/up chain only needs to run when bloom contributes, but must run
    // at least once after (re)creation so mip 0 is valid for the composite.
    const bool runChain = pp.bloomEnabled || !m_bloomChainPrimed;
    if (runChain) {
        // Downsample: mip 0 reads the HDR scene (thresholded + Karis-averaged),
        // each later mip reads the previous one.
        for (u32 i = 0; i < kBloomMips; ++i) {
            beginBloomPass(m_bloomRenderPass, m_bloomMips[i].downFBO,
                           m_bloomMips[i].width, m_bloomMips[i].height);
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_bloomDownsamplePipeline);
            vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    m_bloomDownsampleLayout, 0, 1,
                                    &m_bloomMips[i].downSet, 0, nullptr);
            const i32 srcW = (i == 0) ? m_gBuffer.width : m_bloomMips[i - 1].width;
            const i32 srcH = (i == 0) ? m_gBuffer.height : m_bloomMips[i - 1].height;
            DownPush push{};
            push.texelSize[0] = 1.0f / static_cast<f32>(std::max(srcW, 1));
            push.texelSize[1] = 1.0f / static_cast<f32>(std::max(srcH, 1));
            push.threshold = std::max(pp.bloomThreshold, 0.0f);
            push.knee = std::clamp(pp.bloomSoftThreshold, 0.0f, 1.0f);
            push.prefilter = (i == 0) ? 1.0f : 0.0f;
            vkCmdPushConstants(m_commandBuffer, m_bloomDownsampleLayout,
                               VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
            vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
            vkCmdEndRenderPass(m_commandBuffer);
        }

        // Upsample from the smallest mip back toward mip 0, additively blending
        // each blurred level onto the next-larger mip (LOAD pass keeps that
        // mip's own downsample), so every scale contributes to the final glow.
        for (u32 i = kBloomMips - 1; i > 0; --i) {
            beginBloomPass(m_bloomUpRenderPass, m_bloomMips[i].upFBO,
                           m_bloomMips[i - 1].width, m_bloomMips[i - 1].height);
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_bloomUpsamplePipeline);
            vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    m_bloomUpsampleLayout, 0, 1,
                                    &m_bloomMips[i].upSet, 0, nullptr);
            UpPush push{};
            push.texelSize[0] = 1.0f / static_cast<f32>(std::max(m_bloomMips[i].width, 1));
            push.texelSize[1] = 1.0f / static_cast<f32>(std::max(m_bloomMips[i].height, 1));
            push.filterRadius = 1.0f;
            vkCmdPushConstants(m_commandBuffer, m_bloomUpsampleLayout,
                               VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
            vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
            vkCmdEndRenderPass(m_commandBuffer);
        }
        m_bloomChainPrimed = true;
    }

    // Composite = final HDR -> display pass: bloom mix, exposure, tone map, sRGB.
    beginBloomPass(m_bloomRenderPass, m_bloomCompositeFBO, m_gBuffer.width, m_gBuffer.height);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      m_bloomCompositePipeline);
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            m_bloomCompositeLayout, 0, 1, &m_bloomCompositeSet,
                            0, nullptr);
    CompositePush composite{};
    composite.bloomTint[0] = pp.bloomTint.x;
    composite.bloomTint[1] = pp.bloomTint.y;
    composite.bloomTint[2] = pp.bloomTint.z;
    // Mip 0 accumulates every level (~kBloomMips x the thresholded energy), so
    // normalize: `bloomIntensity` stays a stable fraction of the scene glow.
    composite.bloomTint[3] = pp.bloomEnabled
        ? std::max(pp.bloomIntensity, 0.0f) / static_cast<f32>(kBloomMips)
        : 0.0f;
    // Auto: exposure = compensation x adapted scale (average -> 18% grey, +1 EV
    // like UE5); `pp.exposure` stays a user compensation on top. Manual: the
    // calibrated base exposure x `pp.exposure`.
    const bool autoExposure = pp.autoExposure && m_eyeAdaptation;
    composite.exposure = (autoExposure ? kAutoExposureCompensation : kBaseExposure) *
                         std::max(pp.exposure, 0.0f);
    composite.toneMapper = static_cast<f32>(static_cast<u32>(pp.toneMapper));
    composite.autoExposure = autoExposure ? 1.0f : 0.0f;
    composite.gradeEnabled = pp.gradingEnabled ? 1.0f : 0.0f;
    composite.gradeSaturation = pp.gradingSaturation;
    composite.gradeContrast = pp.gradingContrast;
    composite.gradeGamma = pp.gradingGamma;
    composite.gradeTintR = pp.gradingTint.x;
    composite.gradeTintG = pp.gradingTint.y;
    composite.gradeTintB = pp.gradingTint.z;
    composite.gradeTemperature = pp.gradingTemperature;
    composite.gradeTintStrength = pp.gradingTintStrength;
    if (BypassesPostProcess(m_viewMode)) {
        composite.bloomTint[3] = 0.0f;
        composite.pad = 1.0f;  // display the lighting output as-is
        composite.gradeEnabled = 0.0f;  // raw buffer visualizations skip grading
    }
    vkCmdPushConstants(m_commandBuffer, m_bloomCompositeLayout,
                       VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(composite),
                       &composite);
    vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
    vkCmdEndRenderPass(m_commandBuffer);
}

void VulkanDeferredRenderer::DestroyBloomTargets() {
    m_bloomChainPrimed = false;
    m_bloomEnabled = false;

    for (u32 i = 0; i < kBloomMips; ++i) {
        // Every upFBO aliases some mip's downFBO (mip 0's aliases its own), so
        // each mip destroys exactly its downFBO and never its upFBO.
        if (m_bloomMips[i].downFBO)
            vkDestroyFramebuffer(m_device, m_bloomMips[i].downFBO, nullptr);
        m_bloomMips[i].downFBO = VK_NULL_HANDLE;
        m_bloomMips[i].upFBO = VK_NULL_HANDLE;
        DestroyAttachment(m_bloomMips[i].color);
    }

    if (m_bloomCompositeFBO) vkDestroyFramebuffer(m_device, m_bloomCompositeFBO, nullptr);
    m_bloomCompositeFBO = VK_NULL_HANDLE;
    DestroyAttachment(m_bloomCompositeOutput);

    if (m_bloomPool) vkDestroyDescriptorPool(m_device, m_bloomPool, nullptr);
    m_bloomPool = VK_NULL_HANDLE;

}

void VulkanDeferredRenderer::DestroyBloomResources() {
    DestroyBloomTargets();
    if (m_bloomDownsamplePipeline) vkDestroyPipeline(m_device, m_bloomDownsamplePipeline, nullptr);
    if (m_bloomUpsamplePipeline) vkDestroyPipeline(m_device, m_bloomUpsamplePipeline, nullptr);
    if (m_bloomCompositePipeline) vkDestroyPipeline(m_device, m_bloomCompositePipeline, nullptr);
    m_bloomDownsamplePipeline = VK_NULL_HANDLE;
    m_bloomUpsamplePipeline = VK_NULL_HANDLE;
    m_bloomCompositePipeline = VK_NULL_HANDLE;

    if (m_bloomDownsampleLayout) vkDestroyPipelineLayout(m_device, m_bloomDownsampleLayout, nullptr);
    if (m_bloomUpsampleLayout) vkDestroyPipelineLayout(m_device, m_bloomUpsampleLayout, nullptr);
    if (m_bloomCompositeLayout) vkDestroyPipelineLayout(m_device, m_bloomCompositeLayout, nullptr);
    m_bloomDownsampleLayout = VK_NULL_HANDLE;
    m_bloomUpsampleLayout = VK_NULL_HANDLE;
    m_bloomCompositeLayout = VK_NULL_HANDLE;

    if (m_bloomSetLayout) vkDestroyDescriptorSetLayout(m_device, m_bloomSetLayout, nullptr);
    m_bloomSetLayout = VK_NULL_HANDLE;
    if (m_bloomCompositeSetLayout)
        vkDestroyDescriptorSetLayout(m_device, m_bloomCompositeSetLayout, nullptr);
    m_bloomCompositeSetLayout = VK_NULL_HANDLE;

    if (m_bloomRenderPass) vkDestroyRenderPass(m_device, m_bloomRenderPass, nullptr);
    m_bloomRenderPass = VK_NULL_HANDLE;
    if (m_bloomUpRenderPass) vkDestroyRenderPass(m_device, m_bloomUpRenderPass, nullptr);
    m_bloomUpRenderPass = VK_NULL_HANDLE;
    m_bloomChainPrimed = false;

    if (m_bloomSampler) vkDestroySampler(m_device, m_bloomSampler, nullptr);
    m_bloomSampler = VK_NULL_HANDLE;
}

namespace {
// Mirrors ParticleSpriteMaterial.glsl (std430).
struct SpriteMaterialGpu {
    u32 textures[4];  // colour image, normal image, sampler, flags
    Math::Vec4 params;
    Math::Vec4 params2;
};
static_assert(sizeof(SpriteMaterialGpu) == 48);
struct SpriteFrameGpu {
    Math::Mat4 invViewProj;
    Math::Vec4 cameraPos, sunDirIntensity, sunColor, skyZenith, skyHorizon, groundColor, viewport, counts;
};
static_assert(sizeof(SpriteFrameGpu) == 192);
constexpr u32 kSpriteNoTexture = 0xFFFFFFFFu;
constexpr u32 kSpriteFlagLit = 1u;
constexpr u32 kSpriteFlagFrameBlend = 2u;
constexpr u32 kSpriteFlagAdditive = 4u;
// Time base for animated sprite effects (heat-haze shimmer).
f32 SpriteEffectTime() {
    static const auto start = std::chrono::steady_clock::now();
    return std::fmod(std::chrono::duration<f32>(std::chrono::steady_clock::now() - start).count(), 3600.0f);
}
}  // namespace

bool VulkanDeferredRenderer::CreateLumeXResources() {
    struct GpuParticleCpu {
        Math::Vec4 positionAge;
        Math::Vec4 velocityLife;
        Math::Vec4 color;
        Math::Vec4 sizeRotSeed;
        Math::Vec4 custom0;
    };
    static_assert(sizeof(GpuParticleCpu) == 80);

    // 1. Soft radial glow sprite texture (64x64 RGBA8)
    constexpr u32 kTexDim = 64;
    std::vector<u8> pixels(kTexDim * kTexDim * 4u, 0u);
    for (u32 y = 0; y < kTexDim; ++y) {
        for (u32 x = 0; x < kTexDim; ++x) {
            const f32 u = (static_cast<f32>(x) + 0.5f) / static_cast<f32>(kTexDim) * 2.0f - 1.0f;
            const f32 v = (static_cast<f32>(y) + 0.5f) / static_cast<f32>(kTexDim) * 2.0f - 1.0f;
            const f32 r = std::sqrt(u * u + v * v);
            const f32 falloff = std::clamp(1.0f - r, 0.0f, 1.0f);
            const f32 alpha = falloff * falloff * (3.0f - 2.0f * falloff);
            const u8 a = static_cast<u8>(std::clamp(alpha * 255.0f, 0.0f, 255.0f));
            const usize idx = (static_cast<usize>(y) * kTexDim + x) * 4u;
            pixels[idx + 0] = 255;
            pixels[idx + 1] = 255;
            pixels[idx + 2] = 255;
            pixels[idx + 3] = a;
        }
    }

    VkImageCreateInfo imgInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imgInfo.extent = {kTexDim, kTexDim, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(m_device, &imgInfo, nullptr, &m_lumexSpriteImage) != VK_SUCCESS) return false;

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(m_device, m_lumexSpriteImage, &memReq);
    VkMemoryAllocateInfo allocInfo{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = FindMemoryType(m_physicalDevice, memReq.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(m_device, &allocInfo, nullptr, &m_lumexSpriteMemory) != VK_SUCCESS) return false;
    vkBindImageMemory(m_device, m_lumexSpriteImage, m_lumexSpriteMemory, 0);

    GpuBuffer staging = CreateBuffer(m_physicalDevice, m_device, pixels.size(),
                                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                     true);
    if (!staging.mapped) {
        DestroyBuffer(m_device, staging);
        return false;
    }
    std::memcpy(staging.mapped, pixels.data(), pixels.size());
    VkCommandBuffer cmd = BeginOneTimeCommands(m_device, m_commandPool);
    VkImageMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toTransfer.srcQueueFamilyIndex = toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.image = m_lumexSpriteImage;
    toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toTransfer);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {kTexDim, kTexDim, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, m_lumexSpriteImage,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    VkImageMemoryBarrier toSample{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    toSample.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toSample.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toSample.srcQueueFamilyIndex = toSample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toSample.image = m_lumexSpriteImage;
    toSample.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    toSample.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toSample.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toSample);
    EndOneTimeCommands(m_device, m_commandPool, m_graphicsQueue, cmd);
    DestroyBuffer(m_device, staging);

    VkImageViewCreateInfo viewInfo{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewInfo.image = m_lumexSpriteImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(m_device, &viewInfo, nullptr, &m_lumexSpriteView) != VK_SUCCESS) return false;

    VkSamplerCreateInfo sampInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(m_device, &sampInfo, nullptr, &m_lumexSpriteSampler) != VK_SUCCESS) return false;

    struct MeshGpuInstanceCpu {
        Math::Mat4 model;
        Math::Vec4 color;
        Math::Vec4 emissive;
        Math::Vec4 matParams;
    };
    static_assert(sizeof(MeshGpuInstanceCpu) == 112);

    // 2. Per-frame SSBOs
    const VkMemoryPropertyFlags hostFlags =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        m_lumexParticleBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device, sizeof(GpuParticleCpu) * kMaxLumeXParticles,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostFlags, true);
        m_lumexMeshBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device, sizeof(MeshGpuInstanceCpu) * kMaxLumeXParticles,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostFlags, true);
        m_lumexMeshIndirectBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device,
            sizeof(VkDrawIndexedIndirectCommand) * kMaxLumeXParticles,
            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, hostFlags, true);
        m_lumexAliveBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device, sizeof(u32) * kMaxLumeXParticles,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostFlags, true);
        m_lumexRibbonVertexBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device, sizeof(f32) * 9u * 6u * kMaxLumeXParticles,
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, hostFlags, true);
        m_lumexSpriteMaterialBuffers[s] = CreateBuffer(
            m_physicalDevice, m_device,
            sizeof(SpriteFrameGpu) + sizeof(SpriteMaterialGpu) * kMaxLumeXSpriteMaterials,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostFlags, true);
        if (!m_lumexSpriteMaterialBuffers[s].mapped) return false;
        if (!m_lumexParticleBuffers[s].mapped || !m_lumexMeshBuffers[s].mapped ||
            !m_lumexMeshIndirectBuffers[s].mapped || !m_lumexAliveBuffers[s].mapped ||
            !m_lumexRibbonVertexBuffers[s].mapped) return false;
        auto* alive = static_cast<u32*>(m_lumexAliveBuffers[s].mapped);
        for (u32 i = 0; i < kMaxLumeXParticles; ++i) alive[i] = i;
    }

    // 3. Descriptor set layout, pool, sets
    std::array<VkDescriptorSetLayoutBinding, 6> bindings{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    bindings[2] = {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    // 3: sprite material table, 4: scene depth (soft particles).
    bindings[3] = {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    bindings[4] = {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    // 5: lit scene copy (heat haze).
    bindings[5] = {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dsl.bindingCount = static_cast<u32>(bindings.size());
    dsl.pBindings = bindings.data();
    if (vkCreateDescriptorSetLayout(m_device, &dsl, nullptr, &m_lumexSetLayout) != VK_SUCCESS) return false;

    std::array<VkDescriptorPoolSize, 2> poolSizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kFrameSlots * 6},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFrameSlots * 8},
    }};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = kFrameSlots * 3;
    dp.poolSizeCount = static_cast<u32>(poolSizes.size());
    dp.pPoolSizes = poolSizes.data();
    if (vkCreateDescriptorPool(m_device, &dp, nullptr, &m_lumexPool) != VK_SUCCESS) return false;

    std::array<VkDescriptorSetLayout, kFrameSlots> layouts{m_lumexSetLayout, m_lumexSetLayout};
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = m_lumexPool;
    dsai.descriptorSetCount = kFrameSlots;
    dsai.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(m_device, &dsai, m_lumexSets.data()) != VK_SUCCESS) return false;
    if (vkAllocateDescriptorSets(m_device, &dsai, m_lumexMeshSets.data()) != VK_SUCCESS) return false;

    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorBufferInfo pInfo{m_lumexParticleBuffers[s].buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo aInfo{m_lumexAliveBuffers[s].buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo iInfo{m_lumexSpriteSampler, m_lumexSpriteView,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo mInfo{m_lumexSpriteMaterialBuffers[s].buffer, 0, VK_WHOLE_SIZE};
        // Binding 4 (scene depth) is rewritten every frame before the sprite
        // draw (the G-buffer is recreated on resize); start on a valid image.
        VkDescriptorImageInfo dInfo{m_lumexSpriteSampler, m_lumexSpriteView,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        std::array<VkWriteDescriptorSet, 6> writes{};
        writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 0, 0, 1,
                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &pInfo, nullptr};
        writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 1, 0, 1,
                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &aInfo, nullptr};
        writes[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 2, 0, 1,
                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &iInfo, nullptr, nullptr};
        writes[3] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 3, 0, 1,
                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &mInfo, nullptr};
        writes[4] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 4, 0, 1,
                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dInfo, nullptr, nullptr};
        writes[5] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[s], 5, 0, 1,
                     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &dInfo, nullptr, nullptr};
        vkUpdateDescriptorSets(m_device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
        VkDescriptorBufferInfo meshInfo{m_lumexMeshBuffers[s].buffer, 0, VK_WHOLE_SIZE};
        for (auto& w : writes) w.dstSet = m_lumexMeshSets[s];
        writes[0].pBufferInfo = &meshInfo;
        vkUpdateDescriptorSets(m_device, static_cast<u32>(writes.size()), writes.data(), 0, nullptr);
    }

    // 4. Pipeline layout + dynamic rendering graphics pipeline
    VkPushConstantRange pcRange{};
    pcRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pcRange.offset = 0;
    pcRange.size = sizeof(Math::Mat4) + sizeof(Math::Vec4) * 3;  // 112 bytes
    VkPipelineLayoutCreateInfo plInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    // Set 1: the bindless material texture table (sprite colour / normal maps).
    const std::array<VkDescriptorSetLayout, 2> lumexSetLayouts{m_lumexSetLayout, m_textures->Layout()};
    plInfo.setLayoutCount = static_cast<u32>(lumexSetLayouts.size());
    plInfo.pSetLayouts = lumexSetLayouts.data();
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges = &pcRange;
    if (vkCreatePipelineLayout(m_device, &plInfo, nullptr, &m_lumexLayout) != VK_SUCCESS) return false;

    VkShaderModule vertMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleSprite.vert.spv");
    VkShaderModule fragMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleSprite.frag.spv");
    if (!vertMod || !fragMod) {
        if (vertMod) vkDestroyShaderModule(m_device, vertMod, nullptr);
        if (fragMod) vkDestroyShaderModule(m_device, fragMod, nullptr);
        return false;
    }

    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                 VK_SHADER_STAGE_VERTEX_BIT, vertMod, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                 VK_SHADER_STAGE_FRAGMENT_BIT, fragMod, "main", nullptr};

    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_FALSE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    // Sprites (and heat haze) output premultiplied colour: (rgb * a, a) covers,
    // (rgb * a, 0) adds light. One pipeline, one sorted draw for both blend modes.
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;

    std::array<VkDynamicState, 2> dynStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = static_cast<u32>(dynStates.size());
    dyn.pDynamicStates = dynStates.data();

    VkFormat colorFormat = kLightFormat;
    VkPipelineRenderingCreateInfo dynRen{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    dynRen.colorAttachmentCount = 1;
    dynRen.pColorAttachmentFormats = &colorFormat;
    dynRen.depthAttachmentFormat = kDepthFormat;

    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &dynRen;
    gp.stageCount = static_cast<u32>(stages.size());
    gp.pStages = stages.data();
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = m_lumexLayout;

    const VkResult res = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr, &m_lumexPipeline);
    vkDestroyShaderModule(m_device, fragMod, nullptr);
    if (res != VK_SUCCESS) {
        vkDestroyShaderModule(m_device, vertMod, nullptr);
        return false;
    }
    // Heat haze: same vertex stage and state, refraction fragment stage.
    fragMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleHeatHaze.frag.spv");
    if (fragMod) {
        stages[1].module = fragMod;
        if (vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr, &m_lumexHazePipeline) != VK_SUCCESS) {
            m_lumexHazePipeline = VK_NULL_HANDLE;
            LUMA_LOG_WARN("VulkanDeferredRenderer", "Heat haze pipeline unavailable; haze sprites are skipped");
        }
        vkDestroyShaderModule(m_device, fragMod, nullptr);
    }
    vkDestroyShaderModule(m_device, vertMod, nullptr);

    vertMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleMesh.vert.spv");
    fragMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleMesh.frag.spv");
    if (!vertMod || !fragMod) {
        if (vertMod) vkDestroyShaderModule(m_device, vertMod, nullptr);
        if (fragMod) vkDestroyShaderModule(m_device, fragMod, nullptr);
        return false;
    }
    stages[0].module = vertMod;
    stages[1].module = fragMod;
    const VkVertexInputBindingDescription meshBinding{0, sizeof(MeshVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> meshAttrs{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, normal)},
        {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(MeshVertex, uv0)},
    }};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &meshBinding;
    vi.vertexAttributeDescriptionCount = static_cast<u32>(meshAttrs.size());
    vi.pVertexAttributeDescriptions = meshAttrs.data();
    ds.depthWriteEnable = VK_TRUE;
    blend.blendEnable = VK_FALSE;
    const VkResult meshRes = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr,
                                                       &m_lumexMeshPipeline);
    vkDestroyShaderModule(m_device, vertMod, nullptr);
    vkDestroyShaderModule(m_device, fragMod, nullptr);
    if (meshRes != VK_SUCCESS) return false;

    // 5. Ribbon / Trail / Beam pipeline
    VkDescriptorSetLayoutBinding ribBind{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                         VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo ribDsl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ribDsl.bindingCount = 1;
    ribDsl.pBindings = &ribBind;
    if (vkCreateDescriptorSetLayout(m_device, &ribDsl, nullptr, &m_lumexRibbonSetLayout) != VK_SUCCESS) return false;

    VkPushConstantRange ribPc{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Math::Mat4) + sizeof(Math::Vec4)};
    VkPipelineLayoutCreateInfo ribPl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    ribPl.setLayoutCount = 1;
    ribPl.pSetLayouts = &m_lumexRibbonSetLayout;
    ribPl.pushConstantRangeCount = 1;
    ribPl.pPushConstantRanges = &ribPc;
    if (vkCreatePipelineLayout(m_device, &ribPl, nullptr, &m_lumexRibbonLayout) != VK_SUCCESS) return false;

    std::array<VkDescriptorSetLayout, kFrameSlots> ribLayouts{m_lumexRibbonSetLayout, m_lumexRibbonSetLayout};
    VkDescriptorSetAllocateInfo ribDsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ribDsai.descriptorPool = m_lumexPool;
    ribDsai.descriptorSetCount = kFrameSlots;
    ribDsai.pSetLayouts = ribLayouts.data();
    if (vkAllocateDescriptorSets(m_device, &ribDsai, m_lumexRibbonSets.data()) != VK_SUCCESS) return false;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorImageInfo iInfo{m_lumexSpriteSampler, m_lumexSpriteView,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexRibbonSets[s], 0, 0, 1,
                               VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &iInfo, nullptr, nullptr};
        vkUpdateDescriptorSets(m_device, 1, &w, 0, nullptr);
    }

    vertMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleRibbon.vert.spv");
    fragMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleRibbon.frag.spv");
    if (!vertMod || !fragMod) {
        if (vertMod) vkDestroyShaderModule(m_device, vertMod, nullptr);
        if (fragMod) vkDestroyShaderModule(m_device, fragMod, nullptr);
        return false;
    }
    stages[0].module = vertMod;
    stages[1].module = fragMod;
    struct RibbonVertLayout { Math::Vec3 pos; Math::Vec2 uv; Math::Vec4 color; };
    const VkVertexInputBindingDescription ribBinding{0, sizeof(RibbonVertLayout), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array<VkVertexInputAttributeDescription, 3> ribAttrs{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(RibbonVertLayout, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(RibbonVertLayout, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(RibbonVertLayout, color)},
    }};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &ribBinding;
    vi.vertexAttributeDescriptionCount = static_cast<u32>(ribAttrs.size());
    vi.pVertexAttributeDescriptions = ribAttrs.data();
    ds.depthWriteEnable = VK_FALSE;
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;  // ribbons are straight alpha
    gp.layout = m_lumexRibbonLayout;
    const VkResult ribRes = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr,
                                                      &m_lumexRibbonPipeline);
    vkDestroyShaderModule(m_device, vertMod, nullptr);
    vkDestroyShaderModule(m_device, fragMod, nullptr);

    // GPU particle simulation (optional: failure just disables GPU-target emitters,
    // which fall back to the CPU path). Its own small descriptor pool for the
    // per-frame sprite draws is reset each frame.
    m_gpuParticleSim = std::make_unique<GpuParticleSim>();
    if (!m_gpuParticleSim->Initialize(m_physicalDevice, m_device, m_shaderDir)) {
        LUMA_LOG_WARN("VulkanDeferredRenderer", "GPU particle simulation unavailable");
        m_gpuParticleSim.reset();
    } else {
        // Each per-frame sprite set (m_lumexSetLayout) consumes 3 storage buffers
        // (render buffer, identity alive list, material table) AND 3 combined image
        // samplers (sprite texture, G-buffer depth, scene colour). The pool must
        // declare BOTH types or vkAllocateDescriptorSets fails with
        // VK_ERROR_OUT_OF_POOL_MEMORY and GPU emitters silently never draw.
        const VkDescriptorPoolSize dps[2] = {
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, GpuParticleSim::kMaxDomains * 8u},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, GpuParticleSim::kMaxDomains * 8u},
        };
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = GpuParticleSim::kMaxDomains * 2u;
        dpi.poolSizeCount = 2;
        dpi.pPoolSizes = dps;
        vkCreateDescriptorPool(m_device, &dpi, nullptr, &m_gpuParticleDrawPool);
    }

    return ribRes == VK_SUCCESS;
}

void VulkanDeferredRenderer::DestroyLumeXResources() {
    if (m_gpuParticleSim) { m_gpuParticleSim->Shutdown(); m_gpuParticleSim.reset(); }
    if (m_gpuParticleDrawPool) {
        vkDestroyDescriptorPool(m_device, m_gpuParticleDrawPool, nullptr);
        m_gpuParticleDrawPool = VK_NULL_HANDLE;
    }
    DestroyLumeXVolumetricResources();
    if (m_lumexRibbonPipeline) vkDestroyPipeline(m_device, m_lumexRibbonPipeline, nullptr);
    m_lumexRibbonPipeline = VK_NULL_HANDLE;
    if (m_lumexHazePipeline) vkDestroyPipeline(m_device, m_lumexHazePipeline, nullptr);
    m_lumexHazePipeline = VK_NULL_HANDLE;
    if (m_lumexRibbonLayout) vkDestroyPipelineLayout(m_device, m_lumexRibbonLayout, nullptr);
    m_lumexRibbonLayout = VK_NULL_HANDLE;
    if (m_lumexRibbonSetLayout) vkDestroyDescriptorSetLayout(m_device, m_lumexRibbonSetLayout, nullptr);
    m_lumexRibbonSetLayout = VK_NULL_HANDLE;
    if (m_lumexMeshPipeline) vkDestroyPipeline(m_device, m_lumexMeshPipeline, nullptr);
    m_lumexMeshPipeline = VK_NULL_HANDLE;
    if (m_lumexPipeline) vkDestroyPipeline(m_device, m_lumexPipeline, nullptr);
    m_lumexPipeline = VK_NULL_HANDLE;
    if (m_lumexLayout) vkDestroyPipelineLayout(m_device, m_lumexLayout, nullptr);
    m_lumexLayout = VK_NULL_HANDLE;
    if (m_lumexPool) vkDestroyDescriptorPool(m_device, m_lumexPool, nullptr);
    m_lumexPool = VK_NULL_HANDLE;
    if (m_lumexSetLayout) vkDestroyDescriptorSetLayout(m_device, m_lumexSetLayout, nullptr);
    m_lumexSetLayout = VK_NULL_HANDLE;
    for (auto& b : m_lumexParticleBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    for (auto& b : m_lumexMeshBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    for (auto& b : m_lumexMeshIndirectBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    for (auto& b : m_lumexSpriteMaterialBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    for (auto& b : m_lumexAliveBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    for (auto& b : m_lumexRibbonVertexBuffers) {
        if (b.buffer) DestroyBuffer(m_device, b);
    }
    if (m_lumexSpriteSampler) vkDestroySampler(m_device, m_lumexSpriteSampler, nullptr);
    m_lumexSpriteSampler = VK_NULL_HANDLE;
    if (m_lumexSpriteView) vkDestroyImageView(m_device, m_lumexSpriteView, nullptr);
    m_lumexSpriteView = VK_NULL_HANDLE;
    if (m_lumexSpriteImage) vkDestroyImage(m_device, m_lumexSpriteImage, nullptr);
    m_lumexSpriteImage = VK_NULL_HANDLE;
    if (m_lumexSpriteMemory) vkFreeMemory(m_device, m_lumexSpriteMemory, nullptr);
    m_lumexSpriteMemory = VK_NULL_HANDLE;
}

// Open ocean (Vulkan/Ocean/VulkanOcean): spectrum + FFT on the GPU, then the
// surface drawn over the lit opaque scene (lightAccum), depth tested and
// written so translucency, particles and fluid sort against it.
void VulkanDeferredRenderer::RecordOcean(const SceneView& source, const Renderer2::DeferredSceneView& scene) {
    if (source.ocean.enabled && !m_ocean && !m_oceanFailed) {
        m_ocean = std::make_unique<VulkanOcean>(m_physicalDevice, m_device, m_shaderDir, m_lightingSetLayout,
                                                kLightFormat, kDepthFormat, kFrameSlots);
        if (!m_ocean->IsValid()) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "GPU ocean unavailable; Ocean water body not drawn");
            m_ocean.reset();
            m_oceanFailed = true;
        }
    }
    const bool wantShallow = source.shallowWater && source.shallowWaterCount > 0;
    if (wantShallow && !m_shallowWater && !m_shallowWaterFailed) {
        m_shallowWater = std::make_unique<VulkanShallowWater>(m_physicalDevice, m_device, m_shaderDir,
                                                              m_lightingSetLayout, kLightFormat, kDepthFormat,
                                                              kFrameSlots);
        if (!m_shallowWater->IsValid()) {
            LUMA_LOG_ERROR("VulkanDeferredRenderer", "GPU shallow water unavailable; Shallow Water regions not drawn");
            m_shallowWater.reset();
            m_shallowWaterFailed = true;
        }
    }
    const bool ocean = source.ocean.enabled && m_ocean;
    const bool shallow = wantShallow && m_shallowWater;
    if (!ocean && !shallow) return;
    if (ocean) m_ocean->Simulate(m_commandBuffer, m_frameSlot, source.ocean);
    if (shallow) m_shallowWater->Simulate(m_commandBuffer, m_frameSlot, source.shallowWater, source.shallowWaterCount);

    auto imageBarrier = [&](VkImage image, VkImageAspectFlags aspect, VkImageLayout oldLayout, VkImageLayout newLayout,
                            VkAccessFlags srcAccess, VkAccessFlags dstAccess, VkPipelineStageFlags srcStage,
                            VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldLayout;
        b.newLayout = newLayout;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {aspect, 0, 1, 0, 1};
        b.srcAccessMask = srcAccess;
        b.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    constexpr VkPipelineStageFlags kDepthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    // See-through water: copy the lit opaque scene (refraction) and its depth
    // (water thickness along the view ray) before the surface covers them.
    {
        const VkExtent3D size{static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height), 1};
        imageBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        imageBarrier(m_gBuffer.sceneColor.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        imageBarrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | kDepthStages, VK_PIPELINE_STAGE_TRANSFER_BIT);
        imageBarrier(m_gBuffer.depthCopy.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy copy{};
        copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.dstSubresource = copy.srcSubresource;
        copy.extent = size;
        vkCmdCopyImage(m_commandBuffer, m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        copy.srcSubresource.aspectMask = copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        vkCmdCopyImage(m_commandBuffer, m_gBuffer.depth.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       m_gBuffer.depthCopy.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        imageBarrier(m_gBuffer.sceneColor.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        imageBarrier(m_gBuffer.depthCopy.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    imageBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    imageBarrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT,
                 VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT, kDepthStages);
    const VkExtent2D extent{static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = m_gBuffer.lightAccum.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = m_gBuffer.depth.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = extent;
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(m_commandBuffer, &rendering);
    const VkViewport viewport{0, 0, static_cast<f32>(extent.width), static_cast<f32>(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    if (ocean)
        m_ocean->Draw(m_commandBuffer, m_frameSlot, source.ocean, scene.viewProjectionMatrix, scene.cameraPosition,
                      m_lightingSets[m_frameSlot], m_gBuffer.sceneColor.view, m_gBuffer.depthCopy.view,
                      m_gBuffer.sampler);
    // Running water (shallow-water regions) after the ocean: both see the
    // same opaque-scene copies for refraction.
    if (shallow)
        m_shallowWater->Draw(m_commandBuffer, m_frameSlot, source.shallowWater, source.shallowWaterCount,
                             scene.viewProjectionMatrix, scene.cameraPosition, m_lightingSets[m_frameSlot],
                             m_gBuffer.sceneColor.view, m_gBuffer.depthCopy.view, m_gBuffer.sampler);
    vkCmdEndRendering(m_commandBuffer);
    ++m_stats.drawCalls;
    imageBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    imageBarrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, kDepthStages,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | kDepthStages);
}

bool VulkanDeferredRenderer::ReadShallowWater(u64 identity, std::vector<Math::Vec4>& state, u64& resetKey) {
    return m_shallowWater && m_shallowWater->ReadBack(identity, state, resetKey);
}

void VulkanDeferredRenderer::RecordFluidSurface(const SceneView& source, const Math::Mat4& viewMatrix,
                                                 const Math::Mat4& projectionMatrix,
                                                 const Math::Mat4& viewProjMatrix) {
    auto transition = [&](VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                          VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                          VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.srcAccessMask = srcAccess;
        barrier.dstAccessMask = dstAccess;
        vkCmdPipelineBarrier(m_commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    };
    const VkExtent2D extent{static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
    const VkViewport viewport{0, 0, static_cast<f32>(extent.width), static_cast<f32>(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    struct SpriteParams {
        Math::Mat4 viewProj;
        Math::Vec4 camRight, camUp, flipbookInfo;
        Math::Vec4 invProj;  // water composite: 1/P[0][0], 1/P[1][1], particle radius, px per unit at depth 1
    } params{};
    static_assert(sizeof(SpriteParams) == 128);
    constexpr VkShaderStageFlags kSurfaceStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    params.invProj = {1.0f / projectionMatrix.m[0], 1.0f / projectionMatrix.m[5], 0.0f,
                      0.5f * static_cast<f32>(extent.height) * std::abs(projectionMatrix.m[5])};
    params.viewProj = viewProjMatrix;
    params.camRight = {viewMatrix.m[0], viewMatrix.m[4], viewMatrix.m[8], 0};
    params.camUp = {viewMatrix.m[1], viewMatrix.m[5], viewMatrix.m[9], 0};
    params.flipbookInfo = {1, 1, 0.25f, -1};
    // Scene-depth linearisation for the water composite (FluidWater.frag).
    params.camRight.w = projectionMatrix.m[10];
    params.camUp.w = projectionMatrix.m[14];
    // The ellipsoid depth pass reuses the block with flipbookInfo = camera
    // world position (FluidEllipsoid.vert): camPos = -R^T t.
    SpriteParams ellipsoidParams = params;
    {
        const f32* m = viewMatrix.m;
        const f32 tx = m[12], ty = m[13], tz = m[14];
        ellipsoidParams.flipbookInfo = {-(m[0] * tx + m[1] * ty + m[2] * tz),
                                        -(m[4] * tx + m[5] * ty + m[6] * tz),
                                        -(m[8] * tx + m[9] * ty + m[10] * tz), 1.0f};
    }
    for (u32 i = 0; i < source.fluidDomainCount; ++i) {
        auto it = m_fluidDomains.find(source.fluidDomains[i].identity);
        if (it == m_fluidDomains.end() || !it->second.spriteSet || !it->second.count) continue;
        FluidGpuDomain& domain = it->second;
        params.invProj.z = source.fluidDomains[i].radius;
        transition(m_gBuffer.fluidDensity.image, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        VkRenderingAttachmentInfo density{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        density.imageView = m_gBuffer.fluidDensity.view;
        density.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        density.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        density.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        density.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
        transition(m_gBuffer.fluidDepth.image, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        VkRenderingAttachmentInfo sphereDepth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        sphereDepth.imageView = m_gBuffer.fluidDepth.view;
        sphereDepth.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        sphereDepth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        sphereDepth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        sphereDepth.clearValue.color = {{1.0e6f, 0.0f, 0.0f, 0.0f}};

        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depth.imageView = m_gBuffer.depth.view;
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo maskPass{VK_STRUCTURE_TYPE_RENDERING_INFO};
        maskPass.renderArea.extent = extent;
        maskPass.layerCount = 1;
        maskPass.colorAttachmentCount = 1;
        maskPass.pColorAttachments = &density;
        maskPass.pDepthAttachment = &depth;
        vkCmdBeginRendering(m_commandBuffer, &maskPass);
        vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fluidDensityPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                m_fluidSurfaceLayout, 0, 1, &domain.spriteSet, 0, nullptr);
        vkCmdPushConstants(m_commandBuffer, m_fluidSurfaceLayout, kSurfaceStages,
                           0, sizeof(params), &params);
        vkCmdDraw(m_commandBuffer, 6, domain.count, 0, 0);
        // Foam and spray weight into B (FluidFoam.vert/.frag).
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fluidFoamPipeline);
        vkCmdDraw(m_commandBuffer, 6, domain.count, 0, 0);
        vkCmdEndRendering(m_commandBuffer);
        m_stats.drawCalls += 2;
        maskPass.pColorAttachments = &sphereDepth;
        vkCmdBeginRendering(m_commandBuffer, &maskPass);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fluidDepthPipeline);
        ellipsoidParams.invProj = params.invProj;
        vkCmdPushConstants(m_commandBuffer, m_fluidSurfaceLayout, kSurfaceStages,
                           0, sizeof(ellipsoidParams), &ellipsoidParams);
        vkCmdDraw(m_commandBuffer, 6, domain.count, 0, 0);
        vkCmdEndRendering(m_commandBuffer);
        ++m_stats.drawCalls;
        transition(m_gBuffer.fluidDensity.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        if (m_fluidDepthSmoother) {
            // Narrow-range filter over the ellipsoid depth. Footprint = two
            // projected render radii (FluidAnisotropy.comp base radius); the
            // range parameters scale with the same radius.
            const f32 renderRadius = std::max(source.fluidDomains[i].radius,
                                              0.85f * source.fluidDomains[i].spacing);
            m_fluidDepthSmoother->Record(m_commandBuffer, m_gBuffer.fluidDepth.image,
                                         2.5f * renderRadius * params.invProj.w, renderRadius, 2);
        } else {
            transition(m_gBuffer.fluidDepth.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                       VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
        transition(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        color.imageView = m_gBuffer.lightAccum.view;
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo surfacePass{VK_STRUCTURE_TYPE_RENDERING_INFO};
        surfacePass.renderArea.extent = extent;
        surfacePass.layerCount = 1;
        surfacePass.colorAttachmentCount = 1;
        surfacePass.pColorAttachments = &color;
        vkCmdBeginRendering(m_commandBuffer, &surfacePass);
        vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_fluidSurfacePipeline);
        const VkDescriptorSet compositeSets[2] = {domain.spriteSet, m_lightingSets[m_frameSlot]};
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                m_fluidSurfaceLayout, 0, 2, compositeSets, 0, nullptr);
        vkCmdPushConstants(m_commandBuffer, m_fluidSurfaceLayout, kSurfaceStages,
                           0, sizeof(params), &params);
        vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
        vkCmdEndRendering(m_commandBuffer);
        ++m_stats.drawCalls;
        transition(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
}

void VulkanDeferredRenderer::SimulateGpuParticles(const SceneView& source, f32 deltaTime) {
    // Records the GPU particle compute passes. MUST be called before the color
    // render pass begins (compute cannot run inside a render pass), alongside
    // RecordFluidSimulation.
    if (!m_gpuParticleSim || source.gpuEmitterCount == 0 || source.gpuEmitters == nullptr) return;
    m_gpuParticleSim->Simulate(m_commandBuffer, source.gpuEmitters, source.gpuEmitterCount, deltaTime);
}

void VulkanDeferredRenderer::RecordGpuParticleSprites(const SceneView& source,
                                                      const Math::Mat4& viewMatrix,
                                                      const Math::Mat4& viewProjMatrix) {
    // Draws the GPU-simulated particles through the sprite pipeline, inside the
    // color pass, after the CPU sprites. Each GPU emitter's dense render buffer is
    // bound at the sprite set's particle slot (binding 0) with a shared identity
    // alive list (binding 1); the per-frame sprite texture (2), material table (3)
    // and G-buffer depth (4) / scene colour (5) match RecordLumeXParticles so soft
    // particles and lit/additive shading work identically.
    (void)source;
    if (!m_gpuParticleSim || m_lumexPipeline == VK_NULL_HANDLE ||
        m_gpuParticleDrawPool == VK_NULL_HANDLE)
        return;
    const auto& items = m_gpuParticleSim->DrawItems();
    if (items.empty()) return;
    vkResetDescriptorPool(m_device, m_gpuParticleDrawPool, 0);

    VkDescriptorImageInfo spriteTex{m_lumexSpriteSampler, m_lumexSpriteView,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo depthInfo{m_gBuffer.sampler, m_gBuffer.depth.view,
                                    VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo colorInfo{m_gBuffer.sampler, m_gBuffer.sceneColor.view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo matInfo{m_lumexSpriteMaterialBuffers[m_frameSlot].buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo identInfo{m_gpuParticleSim->IdentityAliveBuffer(), 0, VK_WHOLE_SIZE};

    struct SpriteViewParams {
        Math::Mat4 viewProj;
        Math::Vec4 camRight;
        Math::Vec4 camUp;
        Math::Vec4 flipbookInfo;
    } pc{};
    pc.viewProj = viewProjMatrix;
    pc.camRight = {viewMatrix.m[0], viewMatrix.m[4], viewMatrix.m[8], 0.0f};
    pc.camUp = {viewMatrix.m[1], viewMatrix.m[5], viewMatrix.m[9], 0.0f};
    pc.flipbookInfo = {1.0f, 1.0f, 0.25f, 0.0f};

    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexPipeline);
    vkCmdPushConstants(m_commandBuffer, m_lumexLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);

    for (const auto& item : items) {
        if (item.renderBuffer == VK_NULL_HANDLE || item.indirectBuffer == VK_NULL_HANDLE) continue;
        VkDescriptorSet set = VK_NULL_HANDLE;
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_gpuParticleDrawPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &m_lumexSetLayout;
        if (vkAllocateDescriptorSets(m_device, &ai, &set) != VK_SUCCESS) break;

        VkDescriptorBufferInfo renderInfo{item.renderBuffer, 0, VK_WHOLE_SIZE};
        const VkWriteDescriptorSet writes[6] = {
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 1,
             VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &renderInfo, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 1, 0, 1,
             VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &identInfo, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 2, 0, 1,
             VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &spriteTex, nullptr, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 3, 0, 1,
             VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &matInfo, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 4, 0, 1,
             VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &depthInfo, nullptr, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 5, 0, 1,
             VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &colorInfo, nullptr, nullptr}};
        vkUpdateDescriptorSets(m_device, 6, writes, 0, nullptr);

        const VkDescriptorSet sets[2] = {set, m_textures->Set()};
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexLayout, 0, 2,
                                sets, 0, nullptr);
        vkCmdDrawIndirect(m_commandBuffer, item.indirectBuffer, 0, 1, sizeof(VkDrawIndirectCommand));
        ++m_stats.drawCalls;
    }
}

void VulkanDeferredRenderer::RecordLumeXParticles(const SceneView& source, const Math::Mat4& viewMatrix,
                                                  const Math::Mat4& viewProjMatrix) {
    const u32 count = std::min(source.particleCount, kMaxLumeXParticles);
    const u32 meshCount = std::min(source.meshParticleCount, kMaxLumeXParticles);
    const u32 segCount = std::min(source.segmentParticleCount, kMaxLumeXParticles);
    if ((count == 0 && meshCount == 0 && segCount == 0 && source.fluidDomainCount == 0 &&
         source.gpuEmitterCount == 0) ||
        !m_lumexParticleBuffers[m_frameSlot].mapped ||
        !m_lumexMeshBuffers[m_frameSlot].mapped) return;

    struct GpuParticleCpu {
        Math::Vec4 positionAge;
        Math::Vec4 velocityLife;
        Math::Vec4 color;
        Math::Vec4 sizeRotSeed;
        Math::Vec4 custom0;
    };
    // Sprite shading table: entry 0 is the built-in look, entry i + 1 is
    // source.spriteMaterials[i].
    const u32 spriteMaterialCount =
        std::min(source.spriteMaterialCount, kMaxLumeXSpriteMaterials - 1u);
    Math::Vec3 cameraPos{0.0f, 0.0f, 0.0f};
    {
        const f32* vm = viewMatrix.m;
        for (u32 i = 0; i < 3; ++i) {
            (&cameraPos.x)[i] = -(vm[i * 4 + 0] * vm[12] + vm[i * 4 + 1] * vm[13] + vm[i * 4 + 2] * vm[14]);
        }
    }
    {
        auto* base = static_cast<u8*>(m_lumexSpriteMaterialBuffers[m_frameSlot].mapped);
        auto* frame = reinterpret_cast<SpriteFrameGpu*>(base);
        auto* table = reinterpret_cast<SpriteMaterialGpu*>(base + sizeof(SpriteFrameGpu));
        const LightingParams& lit = source.lighting;
        frame->invViewProj = Math::Inverse(viewProjMatrix);
        frame->cameraPos = {cameraPos.x, cameraPos.y, cameraPos.z, 1.0f};
        const Math::Vec3 sunDir = Math::Normalize(lit.sunDirection);
        frame->sunDirIntensity = {sunDir.x, sunDir.y, sunDir.z, lit.sunIntensity};
        frame->sunColor = {lit.sunColor.x, lit.sunColor.y, lit.sunColor.z, 1.0f};
        frame->skyZenith = {lit.skyZenith.x, lit.skyZenith.y, lit.skyZenith.z, lit.iblIntensity};
        frame->skyHorizon = {lit.skyHorizon.x, lit.skyHorizon.y, lit.skyHorizon.z, 0.0f};
        frame->groundColor = {lit.groundColor.x, lit.groundColor.y, lit.groundColor.z, 0.0f};
        const f32 w = static_cast<f32>(std::max(1u, static_cast<u32>(m_gBuffer.width)));
        const f32 h = static_cast<f32>(std::max(1u, static_cast<u32>(m_gBuffer.height)));
        frame->viewport = {w, h, 1.0f / w, 1.0f / h};
        frame->counts = {static_cast<f32>(spriteMaterialCount + 1u), SpriteEffectTime(), 0.0f, 0.0f};

        constexpr u32 kLinearClamp = GpuSamplerIndex(GpuSamplerFilter::Linear, GpuSamplerAddress::Clamp);
        table[0] = {{kSpriteNoTexture, kSpriteNoTexture, kLinearClamp, 0u},
                    {1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}};
        for (u32 i = 0; i < spriteMaterialCount; ++i) {
            const LumeXSpriteMaterial& sm = source.spriteMaterials[i];
            SpriteMaterialGpu& g = table[i + 1u];
            GpuTextureHandle color = sm.colorTexture;
            bool colorSRGB = sm.colorSRGB;
            if (color == kInvalidHandle && sm.material != kDefaultMaterialHandle) {
                color = m_materials->PrimaryTexture(sm.material);
                colorSRGB = true;
            }
            g.textures[0] = color != kInvalidHandle
                                ? m_textures->BindlessIndex(color, colorSRGB ? GpuTextureView::SRGB
                                                                             : GpuTextureView::Linear)
                                : kSpriteNoTexture;
            g.textures[1] = sm.normalTexture != kInvalidHandle
                                ? m_textures->BindlessIndex(sm.normalTexture, GpuTextureView::Linear)
                                : kSpriteNoTexture;
            g.textures[2] = kLinearClamp;
            g.textures[3] = (sm.lit ? kSpriteFlagLit : 0u) | (sm.frameBlend ? kSpriteFlagFrameBlend : 0u) |
                            (sm.additive ? kSpriteFlagAdditive : 0u);
            g.params = {sm.normalStrength, sm.translucency, sm.softFade, sm.erosion};
            g.params2 = {sm.emissiveStrength, sm.heatHaze, sm.heatHazeSpeed, 0.0f};
        }
    }

    // Translucent sprites blend in submission order: draw back to front.
    m_lumexSortScratch.resize(count);
    m_lumexSortKeys.resize(count);
    {
        const Math::Vec3 cam = cameraPos;
        for (u32 i = 0; i < count; ++i) {
            const Math::Vec3 d = source.particles[i].position - cam;
            m_lumexSortKeys[i] = Math::Dot(d, d);
            m_lumexSortScratch[i] = i;
        }
        std::stable_sort(m_lumexSortScratch.begin(), m_lumexSortScratch.end(),
                         [&](u32 a, u32 b) { return m_lumexSortKeys[a] > m_lumexSortKeys[b]; });
        // Heat-haze sprites go last (still back to front): the colour pass draws
        // [0, hazeFirst), RecordLumeXHeatHaze the rest after the volumetric pass.
        auto isHaze = [&](u32 i) {
            const u32 m = source.particles[i].spriteMaterial;
            return m < spriteMaterialCount && source.spriteMaterials[m].heatHaze > 0.0f;
        };
        const auto split = std::stable_partition(m_lumexSortScratch.begin(), m_lumexSortScratch.end(),
                                                 [&](u32 i) { return !isHaze(i); });
        m_lumexHazeFirst = static_cast<u32>(split - m_lumexSortScratch.begin());
        m_lumexHazeCount = m_lumexHazePipeline ? count - m_lumexHazeFirst : 0u;
    }

    auto* dst = static_cast<GpuParticleCpu*>(m_lumexParticleBuffers[m_frameSlot].mapped);
    for (u32 i = 0; i < count; ++i) {
        const auto& p = source.particles[m_lumexSortScratch[i]];
        const auto& mp = m_materials->ParticleParams(p.material);
        // velocityLife.w = sprite material table entry (0 = built-in look).
        const f32 materialEntry =
            p.spriteMaterial < spriteMaterialCount ? static_cast<f32>(p.spriteMaterial + 1u) : 0.0f;
        dst[i].positionAge = {p.position.x, p.position.y, p.position.z, p.normalizedAge};
        dst[i].velocityLife = {mp.emissive.x, mp.emissive.y, mp.emissive.z, materialEntry};
        dst[i].color = {p.color.x * mp.baseColor.x, p.color.y * mp.baseColor.y,
                        p.color.z * mp.baseColor.z, p.color.w * mp.baseColor.w};
        // sizeRotSeed.w carries the continuous flipbook sub-image index; the
        // sprite vertex shader floors it to select a sub-UV tile.
        dst[i].sizeRotSeed = {p.size.x, p.size.y, p.rotation, p.subImageIndex};
        dst[i].custom0 = {static_cast<f32>(std::max(1u, p.flipbookCols)),
                          static_cast<f32>(std::max(1u, p.flipbookRows)),
                          p.flipbookFps,
                          mp.emissive.w > 0.0f ? mp.emissive.w : 1.0f};
    }

    struct MeshGpuInstance {
        Math::Mat4 model;
        Math::Vec4 color;
        Math::Vec4 emissive;
        Math::Vec4 matParams;
    };
    static_assert(sizeof(MeshGpuInstance) == 112);
    std::vector<const LumeXMeshParticle*> meshRefs;
    meshRefs.reserve(meshCount);
    for (u32 i = 0; i < meshCount; ++i) meshRefs.push_back(&source.meshParticles[i]);
    std::sort(meshRefs.begin(), meshRefs.end(), [](const auto* a, const auto* b) {
        return std::tie(a->mesh, a->primitive, a->material) <
               std::tie(b->mesh, b->primitive, b->material);
    });
    auto* meshDst = static_cast<MeshGpuInstance*>(m_lumexMeshBuffers[m_frameSlot].mapped);
    for (u32 i = 0; i < meshCount; ++i) {
        const auto& mp = m_materials->ParticleParams(meshRefs[i]->material);
        meshDst[i] = {
            meshRefs[i]->model,
            meshRefs[i]->color,
            {mp.emissive.x, mp.emissive.y, mp.emissive.z, mp.emissive.w > 0.0f ? mp.emissive.w : 1.0f},
            {mp.roughness, mp.metallic, meshRefs[i]->receiveLighting ? 1.0f : 0.0f, 0.0f},
        };
    }

    auto barrier = [&](VkImage image, VkImageAspectFlags aspect, VkImageLayout oldL, VkImageLayout newL,
                       VkAccessFlags srcA, VkAccessFlags dstA,
                       VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldL;
        b.newLayout = newL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {aspect, 0, 1, 0, 1};
        b.srcAccessMask = srcA;
        b.dstAccessMask = dstA;
        vkCmdPipelineBarrier(m_commandBuffer, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };

    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);

    VkRenderingAttachmentInfo colorAtt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    colorAtt.imageView = m_gBuffer.lightAccum.view;
    colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depthAtt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depthAtt.imageView = m_gBuffer.depth.view;
    depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

    VkRenderingInfo ren{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ren.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
    ren.layerCount = 1;
    ren.colorAttachmentCount = 1;
    ren.pColorAttachments = &colorAtt;
    ren.pDepthAttachment = &depthAtt;

    vkCmdBeginRendering(m_commandBuffer, &ren);
    VkViewport viewport{0.0f, 0.0f, static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);

    if (meshCount > 0 && m_lumexMeshPipeline) {
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexMeshPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexLayout, 0, 1,
                                &m_lumexMeshSets[m_frameSlot], 0, nullptr);
        struct MeshViewParams {
            Math::Mat4 viewProj;
            Math::Vec4 materialTint;
            Math::Vec4 sunDirectionIntensity;
            Math::Vec4 ambient;
        } meshPc{};
        meshPc.viewProj = viewProjMatrix;
        meshPc.sunDirectionIntensity = {source.lighting.sunDirection.x,
                                        source.lighting.sunDirection.y,
                                        source.lighting.sunDirection.z,
                                        source.lighting.sunIntensity};
        meshPc.ambient = {source.lighting.skyHorizon.x * 0.3f,
                          source.lighting.skyHorizon.y * 0.3f,
                          source.lighting.skyHorizon.z * 0.3f, 0.0f};
        const VkDeviceSize offset = 0;
        auto* indirect = static_cast<VkDrawIndexedIndirectCommand*>(
            m_lumexMeshIndirectBuffers[m_frameSlot].mapped);
        u32 indirectCount = 0;
        for (u32 first = 0; first < meshCount;) {
            u32 end = first + 1;
            const auto& key = *meshRefs[first];
            while (end < meshCount && meshRefs[end]->mesh == key.mesh &&
                   meshRefs[end]->primitive == key.primitive &&
                   meshRefs[end]->material == key.material) ++end;
            const GpuMesh* mesh = key.mesh == kInvalidHandle
                                      ? m_meshes->Get(PrimitiveMesh(key.primitive))
                                      : m_meshes->Get(key.mesh);
            if (mesh) {
                const Math::Vec3 tint = m_materials->RayAlbedo(key.material);
                meshPc.materialTint = {tint.x, tint.y, tint.z, 1.0f};
                meshPc.ambient.w = static_cast<f32>(first);
                vkCmdPushConstants(m_commandBuffer, m_lumexLayout, VK_SHADER_STAGE_VERTEX_BIT,
                                   0, sizeof(meshPc), &meshPc);
                vkCmdBindVertexBuffers(m_commandBuffer, 0, 1, &mesh->vertices.buffer, &offset);
                vkCmdBindIndexBuffer(m_commandBuffer, mesh->indices.buffer, 0, VK_INDEX_TYPE_UINT32);
                for (const auto& section : mesh->sections) {
                    if (section.indexCount == 0) continue;
                    if (indirectCount < kMaxLumeXParticles) {
                        indirect[indirectCount] = {section.indexCount, end - first,
                                                   section.indexOffset, 0, 0};
                        vkCmdDrawIndexedIndirect(m_commandBuffer,
                            m_lumexMeshIndirectBuffers[m_frameSlot].buffer,
                            sizeof(VkDrawIndexedIndirectCommand) * indirectCount,
                            1, sizeof(VkDrawIndexedIndirectCommand));
                        ++indirectCount;
                    } else {
                        vkCmdDrawIndexed(m_commandBuffer, section.indexCount, end - first,
                                         section.indexOffset, 0, 0);
                    }
                    ++m_stats.drawCalls;
                    m_stats.triangles += section.indexCount / 3 * (end - first);
                }
            }
            first = end;
        }
    }

    // Sprites and ribbons never write depth: draw them in a second pass with
    // the depth buffer read-only so sprites can also sample it (soft particles).
    vkCmdEndRendering(m_commandBuffer);
    barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    vkCmdBeginRendering(m_commandBuffer, &ren);
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);

    if (count > 0 && m_lumexPipeline) {
        {
            VkDescriptorImageInfo depthInfo{m_gBuffer.sampler, m_gBuffer.depth.view,
                                            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo colorInfo{m_gBuffer.sampler, m_gBuffer.sceneColor.view,
                                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkWriteDescriptorSet w[2] = {
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[m_frameSlot], 4, 0, 1,
                 VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &depthInfo, nullptr, nullptr},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, m_lumexSets[m_frameSlot], 5, 0, 1,
                 VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &colorInfo, nullptr, nullptr}};
            vkUpdateDescriptorSets(m_device, 2, w, 0, nullptr);
        }
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexPipeline);
        const VkDescriptorSet spriteSets[2] = {m_lumexSets[m_frameSlot], m_textures->Set()};
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexLayout, 0, 2,
                                spriteSets, 0, nullptr);

    struct SpriteViewParams {
        Math::Mat4 viewProj;
        Math::Vec4 camRight;
        Math::Vec4 camUp;
        Math::Vec4 flipbookInfo;
    } pc{};
    pc.viewProj = viewProjMatrix;
    pc.camRight = {viewMatrix.m[0], viewMatrix.m[4], viewMatrix.m[8], 0.0f};
    pc.camUp = {viewMatrix.m[1], viewMatrix.m[5], viewMatrix.m[9], 0.0f};
    pc.flipbookInfo = {1.0f, 1.0f, 0.25f, 0.0f};
    vkCmdPushConstants(m_commandBuffer, m_lumexLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
    m_lumexHazeViewProj = pc.viewProj;
    m_lumexHazeCamRight = pc.camRight;
    m_lumexHazeCamUp = pc.camUp;
    if (m_lumexHazeFirst > 0) {
        vkCmdDraw(m_commandBuffer, 6, m_lumexHazeFirst, 0, 0);
        ++m_stats.drawCalls;
    }
    }

    // GPU-simulated particles draw here too (inside the active sprite render pass),
    // after the CPU sprites, through the same pipeline.
    if (source.gpuEmitterCount > 0 && m_gpuParticleSim) {
        RecordGpuParticleSprites(source, viewMatrix, viewProjMatrix);
    }

    if (segCount > 0 && m_lumexRibbonPipeline && m_lumexRibbonVertexBuffers[m_frameSlot].mapped) {
        struct RibbonVert { Math::Vec3 pos; Math::Vec2 uv; Math::Vec4 color; };
        auto* vdst = static_cast<RibbonVert*>(m_lumexRibbonVertexBuffers[m_frameSlot].mapped);
        u32 vCount = 0;
        const Math::Vec3 camForward{viewMatrix.m[2], viewMatrix.m[6], viewMatrix.m[10]};
        for (u32 i = 0; i < segCount; ++i) {
            const auto& seg = source.segmentParticles[i];
            const Math::Vec3 axis = seg.end - seg.start;
            const f32 len2 = Math::Dot(axis, axis);
            if (len2 < 1e-8f) continue;
            Math::Vec3 side = Math::Cross(axis, camForward);
            const f32 sideLen2 = Math::Dot(side, side);
            side = sideLen2 > 1e-8f ? side * (seg.width * 0.5f / std::sqrt(sideLen2))
                                    : Math::Vec3{seg.width * 0.5f, 0.0f, 0.0f};
            const Math::Vec3 a0 = seg.start - side;
            const Math::Vec3 a1 = seg.start + side;
            const Math::Vec3 b0 = seg.end - side;
            const Math::Vec3 b1 = seg.end + side;
            vdst[vCount++] = {a0, {seg.uStart, 0.0f}, seg.color};
            vdst[vCount++] = {a1, {seg.uStart, 1.0f}, seg.color};
            vdst[vCount++] = {b1, {seg.uEnd, 1.0f}, seg.color};
            vdst[vCount++] = {a0, {seg.uStart, 0.0f}, seg.color};
            vdst[vCount++] = {b1, {seg.uEnd, 1.0f}, seg.color};
            vdst[vCount++] = {b0, {seg.uEnd, 0.0f}, seg.color};
        }
        if (vCount > 0) {
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexRibbonPipeline);
            vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexRibbonLayout, 0, 1,
                                    &m_lumexRibbonSets[m_frameSlot], 0, nullptr);
            struct RibbonPc { Math::Mat4 viewProj; Math::Vec4 tint; } rpc{viewProjMatrix, {1, 1, 1, 1}};
            vkCmdPushConstants(m_commandBuffer, m_lumexRibbonLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(rpc), &rpc);
            const VkDeviceSize vOffset = 0;
            vkCmdBindVertexBuffers(m_commandBuffer, 0, 1, &m_lumexRibbonVertexBuffers[m_frameSlot].buffer, &vOffset);
            vkCmdDraw(m_commandBuffer, vCount, 1, 0, 0);
            ++m_stats.drawCalls;
        }
    }
    vkCmdEndRendering(m_commandBuffer);

    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    // Depth is already DEPTH_STENCIL_READ_ONLY_OPTIMAL (the sprite pass);
    // make its attachment reads visible to later shader reads.
    barrier(m_gBuffer.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

void VulkanDeferredRenderer::RecordLumeXHeatHaze() {
    // Heat haze refracts everything drawn so far (opaque scene, sprites,
    // volumetric fire/smoke): copy lightAccum to sceneColor, then draw the
    // haze sprites back into lightAccum sampling the copy through a noise offset.
    auto barrier = [&](VkImage image, VkImageLayout oldL, VkImageLayout newL, VkAccessFlags srcA,
                       VkAccessFlags dstA, VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldL;
        b.newLayout = newL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcA;
        b.dstAccessMask = dstA;
        vkCmdPipelineBarrier(m_commandBuffer, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    barrier(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkImageCopy copy{};
    copy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.dstSubresource = copy.srcSubresource;
    copy.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height), 1};
    vkCmdCopyImage(m_commandBuffer, m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(m_gBuffer.sceneColor.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    VkRenderingAttachmentInfo colorAtt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    colorAtt.imageView = m_gBuffer.lightAccum.view;
    colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    // Depth (read-only since the sprite pass) occludes haze behind geometry.
    VkRenderingAttachmentInfo depthAtt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depthAtt.imageView = m_gBuffer.depth.view;
    depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ren{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ren.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
    ren.layerCount = 1;
    ren.colorAttachmentCount = 1;
    ren.pColorAttachments = &colorAtt;
    ren.pDepthAttachment = &depthAtt;
    vkCmdBeginRendering(m_commandBuffer, &ren);
    const VkViewport viewport{0.0f, 0.0f, static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height),
                              0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}};
    vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
    vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexHazePipeline);
    const VkDescriptorSet sets[2] = {m_lumexSets[m_frameSlot], m_textures->Set()};
    vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexLayout, 0, 2, sets, 0,
                            nullptr);
    struct SpriteViewParams {
        Math::Mat4 viewProj;
        Math::Vec4 camRight, camUp, flipbookInfo;
    } pc{m_lumexHazeViewProj, m_lumexHazeCamRight, m_lumexHazeCamUp, {1.0f, 1.0f, 0.25f, 0.0f}};
    vkCmdPushConstants(m_commandBuffer, m_lumexLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(m_commandBuffer, 6, m_lumexHazeCount, 0, m_lumexHazeFirst);
    ++m_stats.drawCalls;
    vkCmdEndRendering(m_commandBuffer);
    barrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

bool VulkanDeferredRenderer::CreateLumeXVolumetricResources(u32 gridRes, u32 halfW, u32 halfH) {
    if (m_lumexVolGridRes == gridRes && m_lumexVolHalfW == halfW && m_lumexVolHalfH == halfH &&
        m_lumexVolCompPipeline != VK_NULL_HANDLE) {
        return true;
    }
    if (m_lumexVolGridRes != 0) vkDeviceWaitIdle(m_device);
    DestroyLumeXVolumetricResources();

    m_lumexVolGridRes = gridRes;
    m_lumexVolHalfW = halfW;
    m_lumexVolHalfH = halfH;
    m_lumexVolSlotHistoryValid.fill(false);
    m_lumexVolSlotUsed.fill(false);

    auto createImg = [&](VkImageType type, VkFormat fmt, VkExtent3D ext, VkImageUsageFlags usage,
                         VkImage& img, VkDeviceMemory& mem, VkImageView& view, VkImageViewType vtype) -> bool {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = type;
        ii.format = fmt;
        ii.extent = ext;
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(m_device, &ii, nullptr, &img) != VK_SUCCESS) return false;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(m_device, img, &req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = FindMemoryType(m_physicalDevice, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(m_device, &ai, nullptr, &mem) != VK_SUCCESS) return false;
        vkBindImageMemory(m_device, img, mem, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img;
        vi.viewType = vtype;
        vi.format = fmt;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        return vkCreateImageView(m_device, &vi, nullptr, &view) == VK_SUCCESS;
    };

    const u32 occRes = std::max(1u, gridRes / 4u);
    if (!createImg(VK_IMAGE_TYPE_3D, VK_FORMAT_R16G16B16A16_SFLOAT, {gridRes, gridRes, gridRes},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                   m_lumexVolDensityImage, m_lumexVolDensityMemory, m_lumexVolDensityView, VK_IMAGE_VIEW_TYPE_3D)) return false;
    if (!createImg(VK_IMAGE_TYPE_3D, VK_FORMAT_R16G16B16A16_SFLOAT, {gridRes, gridRes, gridRes},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                   m_lumexVolEmitImage, m_lumexVolEmitMemory, m_lumexVolEmitView, VK_IMAGE_VIEW_TYPE_3D)) return false;
    if (!createImg(VK_IMAGE_TYPE_3D, VK_FORMAT_R32_UINT, {occRes, occRes, occRes},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                   m_lumexVolOccImage, m_lumexVolOccMemory, m_lumexVolOccView, VK_IMAGE_VIEW_TYPE_3D)) return false;
    if (!createImg(VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, {halfW, halfH, 1},
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                   m_lumexVolHalfImage, m_lumexVolHalfMemory, m_lumexVolHalfView, VK_IMAGE_VIEW_TYPE_2D)) return false;
    for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
        if (!createImg(VK_IMAGE_TYPE_2D, VK_FORMAT_R16G16B16A16_SFLOAT, {halfW, halfH, 1},
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       m_lumexVolHistoryImage[v], m_lumexVolHistoryMemory[v], m_lumexVolHistoryView[v],
                       VK_IMAGE_VIEW_TYPE_2D)) return false;
    }

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(m_device, &si, nullptr, &m_lumexVolSampler) != VK_SUCCESS) return false;

    struct VolGpuParticleCpu {
        Math::Vec4 posRadius;
        Math::Vec4 anisoDensity;
        Math::Vec4 color;
        Math::Vec4 emitTempAgeMode;
        Math::Vec4 noiseParams;
    };
    struct RaymarchUBOCpu {
        Math::Mat4 invViewProj;
        Math::Mat4 prevViewProj;
        Math::Vec4 cameraPosNear;
        Math::Vec4 boundsMin;
        Math::Vec4 boundsMax;
        Math::Vec4 sunDirIntensity;
        Math::Vec4 skyAmbientScatter;
        Math::Vec4 absorbStepsTemp;
        u32 outDims[4];
    };
    const VkMemoryPropertyFlags hostFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        m_lumexVolParticleBuffers[s] = CreateBuffer(m_physicalDevice, m_device,
            sizeof(VolGpuParticleCpu) * kMaxLumeXVolParticles, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, hostFlags, true);
        if (!m_lumexVolParticleBuffers[s].mapped) return false;
        // One raymarch UBO per volume: all volumes of a frame are recorded
        // before the GPU runs, so they cannot share one mapped block.
        for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
            m_lumexVolRayUBOs[s][v] = CreateBuffer(m_physicalDevice, m_device,
                sizeof(RaymarchUBOCpu), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, hostFlags, true);
            if (!m_lumexVolRayUBOs[s][v].mapped) return false;
        }
    }

    auto makeDsl = [&](std::initializer_list<VkDescriptorSetLayoutBinding> b, VkDescriptorSetLayout& out) {
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount = static_cast<u32>(b.size());
        ci.pBindings = b.begin();
        return vkCreateDescriptorSetLayout(m_device, &ci, nullptr, &out) == VK_SUCCESS;
    };
    if (!makeDsl({{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}}, m_lumexVolBinSetLayout)) return false;
    if (!makeDsl({{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}}, m_lumexVolAccumSetLayout)) return false;
    if (!makeDsl({{0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}}, m_lumexVolLightSetLayout)) return false;
    if (!makeDsl({{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                  {6, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}}, m_lumexVolRaySetLayout)) return false;
    if (!makeDsl({{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}}, m_lumexVolCompSetLayout)) return false;

    // Per frame: bin + accum + light + composite sets, plus one raymarch set
    // per volume (2 storage images, 4 samplers, 1 UBO each).
    std::array<VkDescriptorPoolSize, 4> poolSizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kFrameSlots * 4},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kFrameSlots * (6 + 2 * kMaxLumeXVolumes)},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFrameSlots * (2 + 4 * kMaxLumeXVolumes)},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFrameSlots * kMaxLumeXVolumes},
    }};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = kFrameSlots * (4 + kMaxLumeXVolumes);
    dp.poolSizeCount = static_cast<u32>(poolSizes.size());
    dp.pPoolSizes = poolSizes.data();
    if (vkCreateDescriptorPool(m_device, &dp, nullptr, &m_lumexVolPool) != VK_SUCCESS) return false;

    auto allocSets = [&](VkDescriptorSetLayout dsl, std::array<VkDescriptorSet, kFrameSlots>& sets) {
        std::array<VkDescriptorSetLayout, kFrameSlots> ls{dsl, dsl};
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_lumexVolPool;
        ai.descriptorSetCount = kFrameSlots;
        ai.pSetLayouts = ls.data();
        return vkAllocateDescriptorSets(m_device, &ai, sets.data()) == VK_SUCCESS;
    };
    if (!allocSets(m_lumexVolBinSetLayout, m_lumexVolBinSets) ||
        !allocSets(m_lumexVolAccumSetLayout, m_lumexVolAccumSets) ||
        !allocSets(m_lumexVolLightSetLayout, m_lumexVolLightSets) ||
        !allocSets(m_lumexVolCompSetLayout, m_lumexVolCompSets)) return false;
    for (u32 s = 0; s < kFrameSlots; ++s) {
        std::array<VkDescriptorSetLayout, kMaxLumeXVolumes> ls;
        ls.fill(m_lumexVolRaySetLayout);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = m_lumexVolPool;
        ai.descriptorSetCount = kMaxLumeXVolumes;
        ai.pSetLayouts = ls.data();
        if (vkAllocateDescriptorSets(m_device, &ai, m_lumexVolRaySets[s].data()) != VK_SUCCESS) return false;
    }

    for (u32 s = 0; s < kFrameSlots; ++s) {
        VkDescriptorBufferInfo pBuf{m_lumexVolParticleBuffers[s].buffer, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo occImg{VK_NULL_HANDLE, m_lumexVolOccView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo densImg{VK_NULL_HANDLE, m_lumexVolDensityView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo emitImg{VK_NULL_HANDLE, m_lumexVolEmitView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo halfImgW{VK_NULL_HANDLE, m_lumexVolHalfView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorImageInfo densSamp{m_lumexVolSampler, m_lumexVolDensityView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo emitSamp{m_lumexVolSampler, m_lumexVolEmitView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo depthSamp{m_lumexVolSampler, m_gBuffer.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo halfSamp{m_lumexVolSampler, m_lumexVolHalfView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

        std::vector<VkWriteDescriptorSet> w;
        auto addBuf = [&](VkDescriptorSet set, u32 bind, VkDescriptorType t, const VkDescriptorBufferInfo* bi) {
            w.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, bind, 0, 1, t, nullptr, bi, nullptr});
        };
        auto addImg = [&](VkDescriptorSet set, u32 bind, VkDescriptorType t, const VkDescriptorImageInfo* ii) {
            w.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, bind, 0, 1, t, ii, nullptr, nullptr});
        };
        addBuf(m_lumexVolBinSets[s], 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &pBuf);
        addImg(m_lumexVolBinSets[s], 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &occImg);

        addBuf(m_lumexVolAccumSets[s], 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &pBuf);
        addImg(m_lumexVolAccumSets[s], 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &occImg);
        addImg(m_lumexVolAccumSets[s], 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &densImg);
        addImg(m_lumexVolAccumSets[s], 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &emitImg);

        addImg(m_lumexVolLightSets[s], 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &occImg);
        addImg(m_lumexVolLightSets[s], 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &densSamp);
        addImg(m_lumexVolLightSets[s], 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &emitImg);

        std::array<VkDescriptorBufferInfo, kMaxLumeXVolumes> uBufs{};
        std::array<VkDescriptorImageInfo, kMaxLumeXVolumes> histSamps{};
        for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
            uBufs[v] = {m_lumexVolRayUBOs[s][v].buffer, 0, VK_WHOLE_SIZE};
            histSamps[v] = {m_lumexVolSampler, m_lumexVolHistoryView[v], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkDescriptorSet raySet = m_lumexVolRaySets[s][v];
            addImg(raySet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &densSamp);
            addImg(raySet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &emitSamp);
            addImg(raySet, 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &occImg);
            addImg(raySet, 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &depthSamp);
            addImg(raySet, 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &histSamps[v]);
            addImg(raySet, 5, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &halfImgW);
            addBuf(raySet, 6, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &uBufs[v]);
        }

        addImg(m_lumexVolCompSets[s], 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &halfSamp);
        vkUpdateDescriptorSets(m_device, static_cast<u32>(w.size()), w.data(), 0, nullptr);
    }

    auto makeComp = [&](const char* spv, VkDescriptorSetLayout dsl, u32 pcSize,
                        VkPipelineLayout& outLayout, VkPipeline& outPipe) -> bool {
        VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT, 0, pcSize};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &dsl;
        if (pcSize > 0) {
            pl.pushConstantRangeCount = 1;
            pl.pPushConstantRanges = &pc;
        }
        if (vkCreatePipelineLayout(m_device, &pl, nullptr, &outLayout) != VK_SUCCESS) return false;
        VkShaderModule mod = LoadShaderModule(m_device, m_shaderDir + spv);
        if (!mod) return false;
        VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cp.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr};
        cp.layout = outLayout;
        const VkResult r = vkCreateComputePipelines(m_device, VK_NULL_HANDLE, 1, &cp, nullptr, &outPipe);
        vkDestroyShaderModule(m_device, mod, nullptr);
        return r == VK_SUCCESS;
    };

    if (!makeComp("/lumex/ParticleVolumeBin.comp.spv", m_lumexVolBinSetLayout, 64, m_lumexVolBinLayout, m_lumexVolBinPipeline)) return false;
    if (!makeComp("/lumex/ParticleVolumeAccum.comp.spv", m_lumexVolAccumSetLayout, 80, m_lumexVolAccumLayout, m_lumexVolAccumPipeline)) return false;
    if (!makeComp("/lumex/ParticleVolumeLight.comp.spv", m_lumexVolLightSetLayout, 64, m_lumexVolLightLayout, m_lumexVolLightPipeline)) return false;
    if (!makeComp("/lumex/ParticleVolumeRaymarch.comp.spv", m_lumexVolRaySetLayout, 0, m_lumexVolRayLayout, m_lumexVolRayPipeline)) return false;

    VkPipelineLayoutCreateInfo cpl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    cpl.setLayoutCount = 1;
    cpl.pSetLayouts = &m_lumexVolCompSetLayout;
    if (vkCreatePipelineLayout(m_device, &cpl, nullptr, &m_lumexVolCompLayout) != VK_SUCCESS) return false;

    VkShaderModule vMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleVolumeComposite.vert.spv");
    VkShaderModule fMod = LoadShaderModule(m_device, m_shaderDir + "/lumex/ParticleVolumeComposite.frag.spv");
    if (!vMod || !fMod) {
        if (vMod) vkDestroyShaderModule(m_device, vMod, nullptr);
        if (fMod) vkDestroyShaderModule(m_device, fMod, nullptr);
        return false;
    }
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vMod, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fMod, "main", nullptr},
    }};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &blend;
    std::array<VkDynamicState, 2> dynStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount = static_cast<u32>(dynStates.size());
    dyn.pDynamicStates = dynStates.data();
    VkFormat colorFormat = kLightFormat;
    VkPipelineRenderingCreateInfo dynRen{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    dynRen.colorAttachmentCount = 1;
    dynRen.pColorAttachmentFormats = &colorFormat;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &dynRen;
    gp.stageCount = 2;
    gp.pStages = stages.data();
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &dyn;
    gp.layout = m_lumexVolCompLayout;
    const VkResult compRes = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &gp, nullptr, &m_lumexVolCompPipeline);
    vkDestroyShaderModule(m_device, vMod, nullptr);
    vkDestroyShaderModule(m_device, fMod, nullptr);
    return compRes == VK_SUCCESS;
}

void VulkanDeferredRenderer::DestroyLumeXVolumetricResources() {
    auto killPipe = [&](VkPipeline& p) { if (p) vkDestroyPipeline(m_device, p, nullptr); p = VK_NULL_HANDLE; };
    auto killLayout = [&](VkPipelineLayout& l) { if (l) vkDestroyPipelineLayout(m_device, l, nullptr); l = VK_NULL_HANDLE; };
    auto killDsl = [&](VkDescriptorSetLayout& d) { if (d) vkDestroyDescriptorSetLayout(m_device, d, nullptr); d = VK_NULL_HANDLE; };
    auto killImg = [&](VkImage& i, VkDeviceMemory& m, VkImageView& v) {
        if (v) vkDestroyImageView(m_device, v, nullptr); v = VK_NULL_HANDLE;
        if (i) vkDestroyImage(m_device, i, nullptr); i = VK_NULL_HANDLE;
        if (m) vkFreeMemory(m_device, m, nullptr); m = VK_NULL_HANDLE;
    };
    killPipe(m_lumexVolCompPipeline);
    killPipe(m_lumexVolRayPipeline);
    killPipe(m_lumexVolLightPipeline);
    killPipe(m_lumexVolAccumPipeline);
    killPipe(m_lumexVolBinPipeline);
    killLayout(m_lumexVolCompLayout);
    killLayout(m_lumexVolRayLayout);
    killLayout(m_lumexVolLightLayout);
    killLayout(m_lumexVolAccumLayout);
    killLayout(m_lumexVolBinLayout);
    if (m_lumexVolPool) vkDestroyDescriptorPool(m_device, m_lumexVolPool, nullptr);
    m_lumexVolPool = VK_NULL_HANDLE;
    killDsl(m_lumexVolCompSetLayout);
    killDsl(m_lumexVolRaySetLayout);
    killDsl(m_lumexVolLightSetLayout);
    killDsl(m_lumexVolAccumSetLayout);
    killDsl(m_lumexVolBinSetLayout);
    for (auto& b : m_lumexVolParticleBuffers) if (b.buffer) DestroyBuffer(m_device, b);
    for (auto& slot : m_lumexVolRayUBOs)
        for (auto& b : slot) if (b.buffer) DestroyBuffer(m_device, b);
    if (m_lumexVolSampler) vkDestroySampler(m_device, m_lumexVolSampler, nullptr);
    m_lumexVolSampler = VK_NULL_HANDLE;
    killImg(m_lumexVolDensityImage, m_lumexVolDensityMemory, m_lumexVolDensityView);
    killImg(m_lumexVolEmitImage, m_lumexVolEmitMemory, m_lumexVolEmitView);
    killImg(m_lumexVolOccImage, m_lumexVolOccMemory, m_lumexVolOccView);
    killImg(m_lumexVolHalfImage, m_lumexVolHalfMemory, m_lumexVolHalfView);
    for (u32 v = 0; v < kMaxLumeXVolumes; ++v)
        killImg(m_lumexVolHistoryImage[v], m_lumexVolHistoryMemory[v], m_lumexVolHistoryView[v]);
    m_lumexVolGridRes = 0;
    m_lumexVolHalfW = 0;
    m_lumexVolHalfH = 0;
    m_lumexVolSlotHistoryValid.fill(false);
    m_lumexVolSlotUsed.fill(false);
}

void VulkanDeferredRenderer::RecordLumeXVolumetric(const SceneView& source, const Math::Mat4& viewMatrix,
                                                   const Math::Mat4& viewProjMatrix) {
    const u32 rawCount = std::min(source.volumetricParticleCount, kMaxLumeXVolParticles);
    if (rawCount == 0 || m_gBuffer.width <= 0 || m_gBuffer.height <= 0) return;

    const auto& vs = source.volumetricSettings;
    u32 gridRes = std::clamp(vs.volumeResolution, 16u, 96u);
    // Respect memory budget (2 * 3D RGBA16F = 16 bytes/voxel)
    while (gridRes > 16u && (static_cast<u64>(gridRes) * gridRes * gridRes * 16ull) >
                                static_cast<u64>(vs.memoryBudgetMB) * 1024ull * 1024ull) {
        gridRes -= 8u;
    }
    gridRes = std::max(16u, (gridRes / 4u) * 4u);

    const f32 resScale = std::clamp(vs.resolutionScale, 0.25f, 1.0f);
    const u32 halfW = std::max(1u, static_cast<u32>(std::lround(static_cast<f32>(m_gBuffer.width) * resScale)));
    const u32 halfH = std::max(1u, static_cast<u32>(std::lround(static_cast<f32>(m_gBuffer.height) * resScale)));
    if (!CreateLumeXVolumetricResources(gridRes, halfW, halfH)) return;

    struct VolGpuParticleCpu {
        Math::Vec4 posRadius;
        Math::Vec4 anisoDensity;
        Math::Vec4 color;
        Math::Vec4 emitTempAgeMode;
        Math::Vec4 noiseParams;
    };

    // Separate effects get separate grids: one grid around everything would
    // spread its voxels over the empty space between them.
    std::vector<Math::Vec3> centers(rawCount);
    std::vector<Math::Vec3> extents(rawCount);
    for (u32 i = 0; i < rawCount; ++i) {
        const auto& p = source.volumetricParticles[i];
        const f32 r = std::max(0.05f, p.radius);
        centers[i] = p.position;
        extents[i] = {r * std::max(0.1f, p.anisotropicScale.x), r * std::max(0.1f, p.anisotropicScale.y),
                      r * std::max(0.1f, p.anisotropicScale.z)};
    }
    constexpr f32 kClusterLinkDistance = 2.0f;
    const std::vector<VolumeCluster> clusters =
        BuildVolumeClusters(centers.data(), extents.data(), rawCount, kMaxLumeXVolumes, kClusterLinkDistance);
    if (clusters.empty()) return;

    // Upload particles grouped by cluster so each volume reads one contiguous range.
    auto* pdst = static_cast<VolGpuParticleCpu*>(m_lumexVolParticleBuffers[m_frameSlot].mapped);
    std::vector<u32> clusterFirst(clusters.size());
    u32 cursor = 0;
    for (usize c = 0; c < clusters.size(); ++c) {
        clusterFirst[c] = cursor;
        for (u32 src : clusters[c].particles) {
            const auto& p = source.volumetricParticles[src];
            const auto& mp = m_materials->ParticleParams(p.material);
            const f32 r = std::max(0.05f, p.radius);
            const f32 matDensity = mp.isVolumeDomain ? mp.density : 1.0f;
            const f32 matScat = mp.isVolumeDomain ? mp.scattering : 1.0f;
            const f32 matAbs = mp.isVolumeDomain ? mp.absorption : 1.0f;
            auto& d = pdst[cursor++];
            d.posRadius = {p.position.x, p.position.y, p.position.z, r};
            d.anisoDensity = {p.anisotropicScale.x, p.anisotropicScale.y, p.anisotropicScale.z, p.density * matDensity};
            d.color = {p.color.x * mp.baseColor.x, p.color.y * mp.baseColor.y, p.color.z * mp.baseColor.z, p.color.w * mp.baseColor.w};
            d.emitTempAgeMode = {p.emission * (mp.emissive.w > 0.0f ? 1.0f + mp.emissive.w * 0.25f : 1.0f),
                                 p.temperature, p.normalizedAge, static_cast<f32>(p.falloffMode)};
            d.noiseParams = {p.noiseStrength, p.noiseFrequency, vs.absorptionStrength * matAbs, vs.scatteringStrength * matScat};
        }
    }

    const Math::Mat4 invView = Math::Inverse(viewMatrix);
    const Math::Vec3 camPos{invView.m[12], invView.m[13], invView.m[14]};

    // Each cluster keeps the history slot of the nearest cluster from last
    // frame, so temporal accumulation reprojects the same effect.
    std::vector<u32> clusterSlot(clusters.size(), kMaxLumeXVolumes);
    std::array<bool, kMaxLumeXVolumes> slotTaken{};
    std::vector<Math::Vec3> clusterCenter(clusters.size());
    std::vector<f32> clusterSpan(clusters.size());
    for (usize c = 0; c < clusters.size(); ++c) {
        clusterCenter[c] = (clusters[c].boundsMin + clusters[c].boundsMax) * 0.5f;
        const Math::Vec3 sp = clusters[c].boundsMax - clusters[c].boundsMin;
        clusterSpan[c] = std::max({sp.x, sp.y, sp.z, 0.5f});
    }
    for (usize c = 0; c < clusters.size(); ++c) {
        f32 best = std::numeric_limits<f32>::max();
        for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
            if (!m_lumexVolSlotUsed[v] || slotTaken[v]) continue;
            const f32 dist = Math::Length(m_lumexVolSlotCenter[v] - clusterCenter[c]);
            if (dist < best && dist < 0.5f * std::max(clusterSpan[c], m_lumexVolSlotSpan[v])) {
                best = dist;
                clusterSlot[c] = v;
            }
        }
        if (clusterSlot[c] < kMaxLumeXVolumes) slotTaken[clusterSlot[c]] = true;
    }
    for (usize c = 0; c < clusters.size(); ++c) {
        if (clusterSlot[c] < kMaxLumeXVolumes) continue;
        for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
            if (slotTaken[v]) continue;
            clusterSlot[c] = v;
            slotTaken[v] = true;
            m_lumexVolSlotHistoryValid[v] = false;  // a different effect now owns it
            break;
        }
    }
    for (u32 v = 0; v < kMaxLumeXVolumes; ++v) {
        m_lumexVolSlotUsed[v] = slotTaken[v];
        if (!slotTaken[v]) m_lumexVolSlotHistoryValid[v] = false;
    }

    // Composite back to front: farthest volume first.
    std::vector<usize> order(clusters.size());
    std::iota(order.begin(), order.end(), usize{0});
    std::sort(order.begin(), order.end(), [&](usize a, usize b) {
        return Math::Length(clusterCenter[a] - camPos) > Math::Length(clusterCenter[b] - camPos);
    });

    auto imgBarrier = [&](VkImage img, VkImageLayout oldL, VkImageLayout newL,
                          VkAccessFlags srcA, VkAccessFlags dstA,
                          VkPipelineStageFlags srcS, VkPipelineStageFlags dstS) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = oldL;
        b.newLayout = newL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.srcAccessMask = srcA;
        b.dstAccessMask = dstA;
        vkCmdPipelineBarrier(m_commandBuffer, srcS, dstS, 0, 0, nullptr, 0, nullptr, 1, &b);
    };
    VkImageSubresourceRange occRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    for (usize oi = 0; oi < order.size(); ++oi) {
        const usize ci = order[oi];
        const VolumeCluster& cluster = clusters[ci];
        const u32 slot = clusterSlot[ci];
        const u32 first = clusterFirst[ci];
        const u32 count = static_cast<u32>(cluster.particles.size());

        // The grids and the half-res target are shared by all volumes: the
        // previous volume's reads/writes (raymarch, composite, history copy)
        // must finish before this one clears and rewrites them.
        VkMemoryBarrier reuse{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        reuse.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        reuse.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(m_commandBuffer,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                 VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &reuse, 0, nullptr, 0, nullptr);

        // Pad slightly and make cubic-friendly cell size
        const Math::Vec3 pad{0.25f, 0.25f, 0.25f};
        Math::Vec3 bmin = cluster.boundsMin - pad;
        Math::Vec3 bmax = cluster.boundsMax + pad;
        const Math::Vec3 span = bmax - bmin;
        const f32 maxSpan = std::max({span.x, span.y, span.z, 0.5f});
        const Math::Vec3 center = (bmin + bmax) * 0.5f;
        bmin = center - Math::Vec3{maxSpan * 0.5f, maxSpan * 0.5f, maxSpan * 0.5f};
        bmax = center + Math::Vec3{maxSpan * 0.5f, maxSpan * 0.5f, maxSpan * 0.5f};
        const f32 cellSize = maxSpan / static_cast<f32>(gridRes);
        const f32 invCellSize = 1.0f / std::max(cellSize, 1e-5f);
        m_lumexVolSlotCenter[slot] = clusterCenter[ci];
        m_lumexVolSlotSpan[slot] = clusterSpan[ci];

        // Distance-based LOD for raymarch steps
        const f32 distToVol = Math::Length(center - camPos);
        u32 steps = std::clamp(vs.rayMarchSteps, 12u, 128u);
        if (vs.distanceLod && distToVol > vs.lodDistance) {
            steps = std::max(12u, steps / 2u);
        }

        // 1. Clear occupancy grid
        imgBarrier(m_lumexVolOccImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkClearColorValue zeroClear{};
        vkCmdClearColorImage(m_commandBuffer, m_lumexVolOccImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zeroClear, 1, &occRange);
        imgBarrier(m_lumexVolOccImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        // 2. Bin this volume's particles into 4x4x4 macro-blocks
        struct BinPc { Math::Vec4 boundsMin; Math::Vec4 boundsMax; u32 gridDims[4]; u32 range[4]; } binPc{
            {bmin.x, bmin.y, bmin.z, invCellSize},
            {bmax.x, bmax.y, bmax.z, cellSize},
            {gridRes, gridRes, gridRes, count},
            {first, 0, 0, 0},
        };
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolBinPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolBinLayout, 0, 1, &m_lumexVolBinSets[m_frameSlot], 0, nullptr);
        vkCmdPushConstants(m_commandBuffer, m_lumexVolBinLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(binPc), &binPc);
        vkCmdDispatch(m_commandBuffer, (count + 63u) / 64u, 1, 1);

        imgBarrier(m_lumexVolOccImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgBarrier(m_lumexVolDensityImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                   0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgBarrier(m_lumexVolEmitImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                   0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        // 3. Sparse active-cell density + emission accumulation
        struct AccumPc {
            Math::Vec4 boundsMin;
            Math::Vec4 boundsMax;
            u32 gridDims[4];
            Math::Vec4 globalParams;
            u32 range[4];
        } accumPc{
            {bmin.x, bmin.y, bmin.z, invCellSize},
            {bmax.x, bmax.y, bmax.z, cellSize},
            {gridRes, gridRes, gridRes, count},
            {vs.scatteringStrength, vs.absorptionStrength, vs.emissionMultiplier, static_cast<f32>(m_lumexVolFrameIndex) * 0.0167f},
            {first, 0, 0, 0},
        };
        const u32 wg = gridRes / 4u;
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolAccumPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolAccumLayout, 0, 1, &m_lumexVolAccumSets[m_frameSlot], 0, nullptr);
        vkCmdPushConstants(m_commandBuffer, m_lumexVolAccumLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(accumPc), &accumPc);
        vkCmdDispatch(m_commandBuffer, wg, wg, wg);

        imgBarrier(m_lumexVolDensityImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgBarrier(m_lumexVolEmitImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        // 4. Volumetric shadowing pass
        const u32 shadowSteps = vs.shadowQuality == 0 ? 0u : (vs.shadowQuality == 1 ? 4u : (vs.shadowQuality == 2 ? 8u : 16u));
        if (shadowSteps > 0) {
            struct LightPc {
                Math::Vec4 boundsMin;
                Math::Vec4 boundsSize;
                Math::Vec4 sunDirSteps;
                u32 gridDims[4];
            } lightPc{
                {bmin.x, bmin.y, bmin.z, invCellSize},
                {maxSpan, maxSpan, maxSpan, vs.absorptionStrength},
                {source.lighting.sunDirection.x, source.lighting.sunDirection.y, source.lighting.sunDirection.z, static_cast<f32>(shadowSteps)},
                {gridRes, gridRes, gridRes, 0},
            };
            vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolLightPipeline);
            vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolLightLayout, 0, 1, &m_lumexVolLightSets[m_frameSlot], 0, nullptr);
            vkCmdPushConstants(m_commandBuffer, m_lumexVolLightLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(lightPc), &lightPc);
            vkCmdDispatch(m_commandBuffer, wg, wg, wg);
        }
        imgBarrier(m_lumexVolEmitImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        // 5. Reduced-resolution ray marching + temporal accumulation
        const bool historyValid = m_lumexVolSlotHistoryValid[slot];
        if (!historyValid) {
            imgBarrier(m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkClearColorValue histClear{{0.0f, 0.0f, 0.0f, 1.0f}};
            vkCmdClearColorImage(m_commandBuffer, m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &histClear, 1, &occRange);
            imgBarrier(m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        }

        struct RaymarchUBOCpu {
            Math::Mat4 invViewProj;
            Math::Mat4 prevViewProj;
            Math::Vec4 cameraPosNear;
            Math::Vec4 boundsMin;
            Math::Vec4 boundsMax;
            Math::Vec4 sunDirIntensity;
            Math::Vec4 skyAmbientScatter;
            Math::Vec4 absorbStepsTemp;
            u32 outDims[4];
        };
        auto* ubo = static_cast<RaymarchUBOCpu*>(m_lumexVolRayUBOs[m_frameSlot][slot].mapped);
        ubo->invViewProj = Math::Inverse(viewProjMatrix);
        ubo->prevViewProj = historyValid ? m_lumexVolPrevViewProj : viewProjMatrix;
        ubo->cameraPosNear = {camPos.x, camPos.y, camPos.z, source.nearZ};
        ubo->boundsMin = {bmin.x, bmin.y, bmin.z, vs.maxRayDistance};
        ubo->boundsMax = {bmax.x, bmax.y, bmax.z, vs.anisotropy};
        ubo->sunDirIntensity = {source.lighting.sunDirection.x, source.lighting.sunDirection.y,
                                source.lighting.sunDirection.z, source.lighting.sunIntensity};
        ubo->skyAmbientScatter = {source.lighting.skyHorizon.x * 0.55f + 0.12f,
                                  source.lighting.skyHorizon.y * 0.55f + 0.12f,
                                  source.lighting.skyHorizon.z * 0.55f + 0.14f, vs.scatteringStrength};
        ubo->absorbStepsTemp = {vs.absorptionStrength, static_cast<f32>(steps),
                                (vs.temporalAccumulation && historyValid) ? 0.8f : 0.0f,
                                static_cast<f32>(m_lumexVolFrameIndex)};
        ubo->outDims[0] = halfW;
        ubo->outDims[1] = halfH;
        ubo->outDims[2] = gridRes;
        ubo->outDims[3] = 0;

        imgBarrier(m_lumexVolHalfImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
                   0, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolRayPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, m_lumexVolRayLayout, 0, 1, &m_lumexVolRaySets[m_frameSlot][slot], 0, nullptr);
        vkCmdDispatch(m_commandBuffer, (halfW + 7u) / 8u, (halfH + 7u) / 8u, 1);

        // Save this volume's history for next frame
        imgBarrier(m_lumexVolHalfImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        imgBarrier(m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageCopy histCopy{};
        histCopy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        histCopy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        histCopy.extent = {halfW, halfH, 1};
        vkCmdCopyImage(m_commandBuffer, m_lumexVolHalfImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &histCopy);
        imgBarrier(m_lumexVolHistoryImage[slot], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        imgBarrier(m_lumexVolHalfImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        m_lumexVolSlotHistoryValid[slot] = true;

        // 6. Composite onto lightAccum (hardware Beer-Lambert blend: ONE, SRC_ALPHA);
        //    volumes are composited back to front.
        imgBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        VkRenderingAttachmentInfo colorAtt{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAtt.imageView = m_gBuffer.lightAccum.view;
        colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ren{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ren.renderArea.extent = {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)};
        ren.layerCount = 1;
        ren.colorAttachmentCount = 1;
        ren.pColorAttachments = &colorAtt;
        vkCmdBeginRendering(m_commandBuffer, &ren);
        VkViewport viewport{0.0f, 0.0f, static_cast<f32>(m_gBuffer.width), static_cast<f32>(m_gBuffer.height), 0.0f, 1.0f};
        VkRect2D scissor{{0, 0}, {static_cast<u32>(m_gBuffer.width), static_cast<u32>(m_gBuffer.height)}};
        vkCmdSetViewport(m_commandBuffer, 0, 1, &viewport);
        vkCmdSetScissor(m_commandBuffer, 0, 1, &scissor);
        vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexVolCompPipeline);
        vkCmdBindDescriptorSets(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_lumexVolCompLayout, 0, 1, &m_lumexVolCompSets[m_frameSlot], 0, nullptr);
        vkCmdDraw(m_commandBuffer, 3, 1, 0, 0);
        ++m_stats.drawCalls;
        vkCmdEndRendering(m_commandBuffer);

        imgBarrier(m_gBuffer.lightAccum.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }

    m_lumexVolPrevViewProj = viewProjMatrix;
    ++m_lumexVolFrameIndex;
}

} // namespace Rendering
} // namespace Luma

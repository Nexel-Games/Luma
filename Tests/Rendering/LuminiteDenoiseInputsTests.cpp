// Luminite denoiser inputs (NRD IN_VIEWZ / IN_NORMAL_ROUGHNESS / IN_MV):
// CPU mirrors of the packing math, and the GPU targets + compute pass on a real
// Vulkan device (validation on).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstring>
#include <vector>

#include "Luma/Math/Math.h"
#include "Vulkan/Denoise/LuminiteDenoiseInputs.h"
#include "Vulkan/VulkanMemory.h"
#include "VulkanTestFixture.h"

using Catch::Matchers::WithinAbs;
using Luma::Rendering::LuminiteDenoiseInputs;

TEST_CASE("PackNrdNormalRoughness matches NRD's R10G10B10A2 octahedral encoding",
          "[rendering][luminite][denoise]") {
    using Luma::Rendering::PackNrdNormalRoughness;
    // +Z maps to the octahedron centre; roughness is stored linearly in .z.
    auto p = PackNrdNormalRoughness({0, 0, 1}, 0.5f);
    CHECK_THAT(p.x, WithinAbs(0.5, 1e-6));
    CHECK_THAT(p.y, WithinAbs(0.5, 1e-6));
    CHECK_THAT(p.z, WithinAbs(0.5, 1e-6));
    CHECK_THAT(p.w, WithinAbs(0.0, 1e-6));
    // -Z folds to the corner (octahedral wrap).
    p = PackNrdNormalRoughness({0, 0, -1}, 1.0f);
    CHECK_THAT(p.x, WithinAbs(1.0, 1e-6));
    CHECK_THAT(p.y, WithinAbs(1.0, 1e-6));
    CHECK_THAT(p.z, WithinAbs(1.0, 1e-6));
    // +X on the equator.
    p = PackNrdNormalRoughness({1, 0, 0}, 0.25f);
    CHECK_THAT(p.x, WithinAbs(1.0, 1e-6));
    CHECK_THAT(p.y, WithinAbs(0.5, 1e-6));
    CHECK_THAT(p.z, WithinAbs(0.25, 1e-6));
    // Roughness is clamped to [0,1].
    CHECK_THAT(PackNrdNormalRoughness({0, 1, 0}, 3.0f).z, WithinAbs(1.0, 1e-6));
}

TEST_CASE("LinearViewZ recovers the view-space Z of a projected point",
          "[rendering][luminite][denoise]") {
    using Luma::Rendering::LinearViewZ;
    const Luma::Math::Mat4 proj = Luma::Math::Perspective(1.0f, 16.0f / 9.0f, 0.1f, 500.0f);
    const Luma::Math::Mat4 invProj = Luma::Math::Inverse(proj);
    for (float z : {-0.5f, -5.0f, -120.0f}) {
        // Project a view-space point and feed its device depth back.
        const float clipZ = proj.m[10] * z + proj.m[14];
        const float clipW = proj.m[11] * z + proj.m[15];
        const float depth = clipZ / clipW;
        CHECK_THAT(LinearViewZ(depth, {0.3f, 0.7f}, invProj), WithinAbs(z, std::abs(z) * 1e-4));
    }
    // Background (depth 1 = far plane cleared) is pushed past NRD's denoising
    // range so the denoisers skip it, keeping the view-space sign.
    const float sky = LinearViewZ(1.0f, {0.5f, 0.5f}, invProj);
    CHECK(sky <= -LuminiteDenoiseInputs::kSkyViewZ);
}

namespace {

struct SourceImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

SourceImage MakeImage(VulkanTestFixture& f, VkFormat format, VkImageUsageFlags usage,
                      VkImageAspectFlags aspect, Luma::u32 w, Luma::u32 h) {
    SourceImage s;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {w, h, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    REQUIRE(vkCreateImage(f.Logical(), &ii, nullptr, &s.image) == VK_SUCCESS);
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(f.Logical(), s.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = Luma::FindMemoryType(f.Physical(), req.memoryTypeBits,
                                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    REQUIRE(vkAllocateMemory(f.Logical(), &ai, nullptr, &s.memory) == VK_SUCCESS);
    vkBindImageMemory(f.Logical(), s.image, s.memory, 0);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = s.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = {aspect, 0, 1, 0, 1};
    REQUIRE(vkCreateImageView(f.Logical(), &vi, nullptr, &s.view) == VK_SUCCESS);
    return s;
}

void Destroy(VulkanTestFixture& f, SourceImage& s) {
    vkDestroyImageView(f.Logical(), s.view, nullptr);
    vkDestroyImage(f.Logical(), s.image, nullptr);
    vkFreeMemory(f.Logical(), s.memory, nullptr);
}

void Transition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                VkAccessFlags dstAccess, VkPipelineStageFlags srcStage,
                VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

}  // namespace

TEST_CASE("LuminiteDenoiseInputs creates targets at the viewport extent and recreates them on resize",
          "[rendering][luminite][denoise][vulkan]") {
    VulkanTestFixture f;
    LuminiteDenoiseInputs inputs(f.Physical(), f.Logical(), LUMA_SHADER_DIR);
    REQUIRE(inputs.IsValid());

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    VkSampler sampler = VK_NULL_HANDLE;
    REQUIRE(vkCreateSampler(f.Logical(), &si, nullptr, &sampler) == VK_SUCCESS);
    SourceImage depth = MakeImage(f, VK_FORMAT_D32_SFLOAT,
                                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                  VK_IMAGE_ASPECT_DEPTH_BIT, 128, 96);
    SourceImage normal = MakeImage(f, VK_FORMAT_R16G16B16A16_SFLOAT,
                                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                   VK_IMAGE_ASPECT_COLOR_BIT, 128, 96);
    const LuminiteDenoiseInputs::Sources sources{depth.view, normal.view, sampler};

    REQUIRE(inputs.Resize(64, 32, sources));
    CHECK(inputs.Width() == 64);
    CHECK(inputs.Height() == 32);
    for (const auto* t : {&inputs.ViewZ(), &inputs.NormalRoughness(), &inputs.Motion()}) {
        CHECK(t->image != VK_NULL_HANDLE);
        CHECK(t->view != VK_NULL_HANDLE);
    }
    CHECK(inputs.ViewZ().format == VK_FORMAT_R32_SFLOAT);
    CHECK(inputs.NormalRoughness().format == VK_FORMAT_A2B10G10R10_UNORM_PACK32);
    CHECK(inputs.Motion().format == VK_FORMAT_R16G16B16A16_SFLOAT);

    const VkImage firstViewZ = inputs.ViewZ().image;
    REQUIRE(inputs.Resize(128, 96, sources));
    CHECK(inputs.Width() == 128);
    CHECK(inputs.Height() == 96);
    CHECK(inputs.ViewZ().view != VK_NULL_HANDLE);
    CHECK(inputs.NormalRoughness().view != VK_NULL_HANDLE);
    CHECK(inputs.Motion().view != VK_NULL_HANDLE);
    (void)firstViewZ;

    // Same extent is a no-op (targets kept).
    const VkImage keep = inputs.ViewZ().image;
    REQUIRE(inputs.Resize(128, 96, sources));
    CHECK(inputs.ViewZ().image == keep);

    inputs.Release();
    CHECK(inputs.ViewZ().image == VK_NULL_HANDLE);
    CHECK(inputs.Width() == 0);

    Destroy(f, depth);
    Destroy(f, normal);
    vkDestroySampler(f.Logical(), sampler, nullptr);
    CHECK(f.ValidationErrors().empty());
}

TEST_CASE("LuminiteDenoiseInputs packs GBuffer depth and normals into NRD inputs on the GPU",
          "[rendering][luminite][denoise][vulkan]") {
    VulkanTestFixture f;
    LuminiteDenoiseInputs inputs(f.Physical(), f.Logical(), LUMA_SHADER_DIR);
    REQUIRE(inputs.IsValid());
    constexpr Luma::u32 W = 16, H = 8;

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    VkSampler sampler = VK_NULL_HANDLE;
    REQUIRE(vkCreateSampler(f.Logical(), &si, nullptr, &sampler) == VK_SUCCESS);
    SourceImage depth = MakeImage(f, VK_FORMAT_D32_SFLOAT,
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                  VK_IMAGE_ASPECT_DEPTH_BIT, W, H);
    SourceImage normal = MakeImage(f, VK_FORMAT_R16G16B16A16_SFLOAT,
                                   VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                   VK_IMAGE_ASPECT_COLOR_BIT, W, H);
    REQUIRE(inputs.Resize(W, H, {depth.view, normal.view, sampler}));

    const Luma::Math::Mat4 proj = Luma::Math::Perspective(1.0f, 2.0f, 0.1f, 500.0f);
    const float viewZ = -7.5f;
    const float depthValue = (proj.m[10] * viewZ + proj.m[14]) / (proj.m[11] * viewZ + proj.m[15]);

    Luma::GpuBuffer readZ = Luma::CreateBuffer(f.Physical(), f.Logical(), W * H * 4,
                                               VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    Luma::GpuBuffer readN = Luma::CreateBuffer(f.Physical(), f.Logical(), W * H * 4,
                                               VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    Luma::GpuBuffer readM = Luma::CreateBuffer(f.Physical(), f.Logical(), W * H * 8,
                                               VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                   VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);

    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = f.QueueFamily();
    VkCommandPool pool = VK_NULL_HANDLE;
    REQUIRE(vkCreateCommandPool(f.Logical(), &pi, nullptr, &pool) == VK_SUCCESS);
    VkCommandBuffer cmd = Luma::BeginOneTimeCommands(f.Logical(), pool);

    // GBuffer stand-ins: uniform depth, normal +Y (stored *0.5+0.5), roughness 0.75.
    Transition(cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    Transition(cmd, normal.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearDepthStencilValue dv{depthValue, 0};
    VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdClearDepthStencilImage(cmd, depth.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dr);
    VkClearColorValue nv{{0.5f, 1.0f, 0.5f, 0.75f}};
    VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cmd, normal.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &nv, 1, &cr);
    Transition(cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    Transition(cmd, normal.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    inputs.Record(cmd, Luma::Math::Inverse(proj));

    // Record leaves the targets in GENERAL, written by the compute stage.
    for (const auto* t : {&inputs.ViewZ(), &inputs.NormalRoughness(), &inputs.Motion()}) {
        Transition(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT);
    }
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {W, H, 1};
    vkCmdCopyImageToBuffer(cmd, inputs.ViewZ().image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readZ.buffer, 1, &copy);
    vkCmdCopyImageToBuffer(cmd, inputs.NormalRoughness().image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readN.buffer, 1, &copy);
    vkCmdCopyImageToBuffer(cmd, inputs.Motion().image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readM.buffer, 1, &copy);
    Luma::EndOneTimeCommands(f.Logical(), pool, f.Queue(), cmd);

    std::vector<float> z(W * H);
    std::memcpy(z.data(), readZ.mapped, z.size() * 4);
    CHECK_THAT(z[0], WithinAbs(viewZ, 1e-3));
    CHECK_THAT(z[W * H - 1], WithinAbs(viewZ, 1e-3));

    // A2B10G10R10: R in bits 0-9, G 10-19, B 20-29.
    Luma::u32 packed = 0;
    std::memcpy(&packed, static_cast<const char*>(readN.mapped) + 4 * (W + 3), 4);
    const auto expected = Luma::Rendering::PackNrdNormalRoughness({0, 1, 0}, 0.75f);
    CHECK_THAT((packed & 1023u) / 1023.0, WithinAbs(expected.x, 2.0 / 1023.0));
    CHECK_THAT(((packed >> 10) & 1023u) / 1023.0, WithinAbs(expected.y, 2.0 / 1023.0));
    CHECK_THAT(((packed >> 20) & 1023u) / 1023.0, WithinAbs(expected.z, 2.0 / 1023.0));

    // Static world: world-space motion is zero everywhere.
    std::vector<Luma::u16> m(W * H * 4);
    std::memcpy(m.data(), readM.mapped, m.size() * 2);
    bool allZero = true;
    for (Luma::u16 v : m) allZero &= (v & 0x7fffu) == 0;
    CHECK(allZero);

    vkDestroyCommandPool(f.Logical(), pool, nullptr);
    Luma::DestroyBuffer(f.Logical(), readZ);
    Luma::DestroyBuffer(f.Logical(), readN);
    Luma::DestroyBuffer(f.Logical(), readM);
    inputs.Release();
    Destroy(f, depth);
    Destroy(f, normal);
    vkDestroySampler(f.Logical(), sampler, nullptr);
    CHECK(f.ValidationErrors().empty());
}

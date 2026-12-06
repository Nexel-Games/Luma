// Luminite per-pixel final-gather GI: the NRD front-end radiance guard, the
// NRD camera conventions, the NRD (ReLAX diffuse) Vulkan executor on a real
// device, and the final-gather ray pass on hardware-RT devices.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include "Luma/Math/Math.h"
#include "Vulkan/Denoise/LuminiteDenoiseInputs.h"
#include "Vulkan/RayTracing/LuminiteRayPasses.h"
#include "Vulkan/RayTracing/VulkanLumeniteHardware.h"
#include "Vulkan/VulkanMemory.h"
#include "VulkanTestFixture.h"
#include "VulkanTestImages.h"

#if defined(LUMA_WITH_RT_SDKS)
#include "Vulkan/Denoise/NrdIntegration.h"
#endif

using Catch::Matchers::WithinAbs;
using Luma::Rendering::LuminiteRayPasses;
using Luma::Rendering::PackRelaxRadianceHitDist;

namespace {
Luma::Math::Vec4 Mul(const Luma::Math::Mat4& a, const Luma::Math::Vec4& v) {
    const float in[4] = {v.x, v.y, v.z, v.w};
    float out[4] = {};
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 4; ++k) out[row] += a.m[k * 4 + row] * in[k];
    return {out[0], out[1], out[2], out[3]};
}
}  // namespace

TEST_CASE("PackRelaxRadianceHitDist turns NaN/Inf radiance and hit distance into finite values",
          "[rendering][luminite][finalgather]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    // Valid input passes through unchanged.
    auto v = PackRelaxRadianceHitDist({0.25f, 1.5f, 3.0f}, 4.0f);
    CHECK(v.x == 0.25f);
    CHECK(v.y == 1.5f);
    CHECK(v.z == 3.0f);
    CHECK(v.w == 4.0f);

    // Any non-finite radiance component zeroes the whole radiance (an empty
    // scene or degenerate hit must never poison the temporal history).
    v = PackRelaxRadianceHitDist({nan, 1.0f, 1.0f}, 2.0f);
    CHECK(v.x == 0.0f);
    CHECK(v.y == 0.0f);
    CHECK(v.z == 0.0f);
    CHECK(v.w == 2.0f);
    v = PackRelaxRadianceHitDist({1.0f, inf, 1.0f}, nan);
    CHECK(v.y == 0.0f);
    CHECK(v.w == 0.0f);
    v = PackRelaxRadianceHitDist({1.0f, 1.0f, -inf}, inf);
    CHECK(v.z == 0.0f);
    CHECK(v.w == 0.0f);

    // Finite values are clamped into the FP16 range NRD stores.
    v = PackRelaxRadianceHitDist({-1.0f, 1.0e6f, 0.5f}, 1.0e9f);
    CHECK(v.x == 0.0f);
    CHECK(v.y == 65504.0f);
    CHECK(v.z == 0.5f);
    CHECK(v.w == 65504.0f);
    for (float c : {v.x, v.y, v.z, v.w}) CHECK(std::isfinite(c));
}

TEST_CASE("NrdViewToClip removes the Vulkan Y flip so NRD sees clip-space +Y up",
          "[rendering][luminite][finalgather]") {
    using Luma::Rendering::NrdViewToClip;
    const Luma::Math::Mat4 proj = Luma::Math::Perspective(1.0f, 16.0f / 9.0f, 0.1f, 500.0f);
    const Luma::Math::Mat4 nrd = NrdViewToClip(proj);
    // A point above the view axis lands in the top half of NRD's (D3D-style) clip space.
    const Luma::Math::Vec4 p = Mul(nrd, {0.0f, 1.0f, -5.0f, 1.0f});
    CHECK(p.y / p.w > 0.0f);
    const Luma::Math::Vec4 q = Mul(proj, {0.0f, 1.0f, -5.0f, 1.0f});
    CHECK_THAT(p.y, WithinAbs(-q.y, 1e-6));
    // Depth and x are untouched.
    CHECK_THAT(p.x, WithinAbs(q.x, 1e-6));
    CHECK_THAT(p.z, WithinAbs(q.z, 1e-6));
    CHECK_THAT(p.w, WithinAbs(q.w, 1e-6));
}

#if defined(LUMA_WITH_RT_SDKS)
TEST_CASE("NrdIntegration ReLAX diffuse preserves a constant signal on the GPU",
          "[rendering][luminite][finalgather][nrd][vulkan]") {
    using namespace LumaTestImages;
    using Luma::Rendering::LuminiteDenoiseInputs;
    using Luma::Rendering::NrdIntegration;
    VulkanTestFixture f;
    constexpr Luma::u32 W = 64, H = 48;

    NrdIntegration nrd(f.Physical(), f.Logical(), {NrdIntegration::Denoiser::RelaxDiffuse});
    REQUIRE(nrd.IsValid());
    REQUIRE(nrd.Resize(W, H));
    CHECK(nrd.Width() == W);
    CHECK(nrd.Height() == H);
    REQUIRE(nrd.DiffuseOutput().view != VK_NULL_HANDLE);

    LuminiteDenoiseInputs inputs(f.Physical(), f.Logical(), LUMA_SHADER_DIR);
    REQUIRE(inputs.IsValid());
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    VkSampler sampler = VK_NULL_HANDLE;
    REQUIRE(vkCreateSampler(f.Logical(), &si, nullptr, &sampler) == VK_SUCCESS);
    Image depth = Make(f, VK_FORMAT_D32_SFLOAT,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                           VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                       VK_IMAGE_ASPECT_DEPTH_BIT, W, H);
    Image normal = Make(f, VK_FORMAT_R16G16B16A16_SFLOAT,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, W, H);
    Image noisy = Make(f, VK_FORMAT_R16G16B16A16_SFLOAT,
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                           VK_IMAGE_USAGE_STORAGE_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, W, H);
    REQUIRE(inputs.Resize(W, H, {depth.view, normal.view, sampler}));

    // A wall facing the camera at view Z -7.5 (world = view space).
    const Luma::Math::Mat4 proj = Luma::Math::Perspective(1.0f, 4.0f / 3.0f, 0.1f, 500.0f);
    const Luma::Math::Mat4 view = Luma::Math::Mat4::Identity();
    const float viewZ = -7.5f;
    const float depthValue = (proj.m[10] * viewZ + proj.m[14]) / (proj.m[11] * viewZ + proj.m[15]);

    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = f.QueueFamily();
    VkCommandPool pool = VK_NULL_HANDLE;
    REQUIRE(vkCreateCommandPool(f.Logical(), &pi, nullptr, &pool) == VK_SUCCESS);

    VkCommandBuffer cmd = Luma::BeginOneTimeCommands(f.Logical(), pool);
    Transition(cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    Transition(cmd, normal.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    Transition(cmd, noisy.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearDepthStencilValue dv{depthValue, 0};
    VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdClearDepthStencilImage(cmd, depth.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dr);
    VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkClearColorValue nv{{0.5f, 0.5f, 1.0f, 1.0f}};  // normal +Z (toward the camera), roughness 1
    vkCmdClearColorImage(cmd, normal.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &nv, 1, &cr);
    VkClearColorValue signal{{0.25f, 0.5f, 0.75f, 2.0f}};  // radiance + hit distance
    vkCmdClearColorImage(cmd, noisy.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &signal, 1, &cr);
    Transition(cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    Transition(cmd, normal.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    Transition(cmd, noisy.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_TRANSFER_WRITE_BIT,
               VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    Luma::EndOneTimeCommands(f.Logical(), pool, f.Queue(), cmd);

    const auto target = [](const LuminiteDenoiseInputs::Target& t) {
        return NrdIntegration::Texture{t.image, t.view, t.format};
    };
    NrdIntegration::Inputs in;
    in.motion = target(inputs.Motion());
    in.normalRoughness = target(inputs.NormalRoughness());
    in.viewZ = target(inputs.ViewZ());
    in.diffuseRadianceHitDist = {noisy.image, noisy.view, VK_FORMAT_R16G16B16A16_SFLOAT};

    // Several frames so the temporal history is exercised (frame 0 clears it).
    for (Luma::u32 frame = 0; frame < 6; ++frame) {
        cmd = Luma::BeginOneTimeCommands(f.Logical(), pool);
        inputs.Record(cmd, Luma::Math::Inverse(proj));
        VkMemoryBarrier toCompute{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        toCompute.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        toCompute.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &toCompute, 0, nullptr, 0, nullptr);
        NrdIntegration::Frame settings;
        settings.view = view;
        settings.projection = proj;
        settings.frameIndex = frame;
        settings.resetHistory = frame == 0;
        REQUIRE(nrd.Denoise(cmd, frame % 2u, settings, in));
        Luma::EndOneTimeCommands(f.Logical(), pool, f.Queue(), cmd);
    }

    Luma::GpuBuffer read = Luma::CreateBuffer(f.Physical(), f.Logical(), W * H * 8,
                                              VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, true);
    cmd = Luma::BeginOneTimeCommands(f.Logical(), pool);
    // Denoise leaves the output in GENERAL, written by the compute stage.
    VkMemoryBarrier toTransfer{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    toTransfer.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 1, &toTransfer, 0, nullptr, 0, nullptr);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {W, H, 1};
    vkCmdCopyImageToBuffer(cmd, nrd.DiffuseOutput().image, VK_IMAGE_LAYOUT_GENERAL, read.buffer, 1, &copy);
    Luma::EndOneTimeCommands(f.Logical(), pool, f.Queue(), cmd);

    std::vector<Luma::u16> texels(W * H * 4);
    std::memcpy(texels.data(), read.mapped, texels.size() * 2);
    int bad = 0;
    double sum[3] = {};
    for (Luma::u32 i = 0; i < W * H; ++i) {
        for (int c = 0; c < 3; ++c) {
            const float value = HalfToFloat(texels[i * 4 + c]);
            if (!std::isfinite(value)) ++bad;
            sum[c] += value;
        }
    }
    CHECK(bad == 0);
    // Denoising a constant signal over a flat surface must return the constant.
    CHECK_THAT(sum[0] / (W * H), WithinAbs(0.25, 0.25 * 0.03));
    CHECK_THAT(sum[1] / (W * H), WithinAbs(0.5, 0.5 * 0.03));
    CHECK_THAT(sum[2] / (W * H), WithinAbs(0.75, 0.75 * 0.03));
    const Luma::u32 centre = (H / 2 * W + W / 2) * 4;
    CHECK_THAT(HalfToFloat(texels[centre + 1]), WithinAbs(0.5, 0.5 * 0.03));

    // Resize recreates the pools and the output at the new extent.
    REQUIRE(nrd.Resize(32, 16));
    CHECK(nrd.Width() == 32);
    CHECK(nrd.DiffuseOutput().view != VK_NULL_HANDLE);
    nrd.Release();
    CHECK(nrd.DiffuseOutput().image == VK_NULL_HANDLE);

    vkDestroyCommandPool(f.Logical(), pool, nullptr);
    Luma::DestroyBuffer(f.Logical(), read);
    inputs.Release();
    Destroy(f, depth);
    Destroy(f, normal);
    Destroy(f, noisy);
    vkDestroySampler(f.Logical(), sampler, nullptr);
    CHECK(f.ValidationErrors().empty());
    // NRD's storage images must be typeless: a declared format that differs
    // from the view's makes every access undefined.
    CHECK(f.ValidationWarnings("doesn't match the VkImageView").empty());
}
#endif

TEST_CASE("LuminiteRayPasses builds the final-gather pipeline and target on hardware-RT devices",
          "[rendering][luminite][finalgather][vulkan]") {
    VulkanTestFixture f;
    if (!f.device->SupportsHardwareRayTracing()) {
        SKIP("Device has no Vulkan hardware ray tracing");
    }
    Luma::Rendering::VulkanLumeniteHardware hardware(f.Physical(), f.Logical(), f.Queue(),
                                                     f.QueueFamily(), LUMA_SHADER_DIR);
    REQUIRE(hardware.IsAvailable());
    LuminiteRayPasses passes(f.Physical(), f.Logical(), LUMA_SHADER_DIR, hardware.RayLayout());
    REQUIRE(passes.IsValid());

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    VkSampler sampler = VK_NULL_HANDLE;
    REQUIRE(vkCreateSampler(f.Logical(), &si, nullptr, &sampler) == VK_SUCCESS);
    using namespace LumaTestImages;
    Image depth = Make(f, VK_FORMAT_D32_SFLOAT,
                       VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                       VK_IMAGE_ASPECT_DEPTH_BIT, 40, 30);
    Image normal = Make(f, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, 40, 30);
    REQUIRE(passes.Resize(40, 30, {depth.view, normal.view, sampler}));
    CHECK(passes.Width() == 40);
    CHECK(passes.Height() == 30);
    CHECK(passes.FinalGather().view != VK_NULL_HANDLE);
    CHECK(passes.FinalGather().format == VK_FORMAT_R16G16B16A16_SFLOAT);
    passes.Release();
    CHECK(passes.FinalGather().image == VK_NULL_HANDLE);

    Destroy(f, depth);
    Destroy(f, normal);
    vkDestroySampler(f.Logical(), sampler, nullptr);
    CHECK(f.ValidationErrors().empty());
}

#include "Vulkan/VulkanRenderer.h"

#include <limits>
#include <vector>
#include <memory>

#include "Luma/Platform/Window.h"
#include "Luma/RHI/VulkanRenderer.h"
#include "Luma/Profiling/Profiler.h"
#include "Vulkan/Profiling/VulkanGpuTimer.h"
#include "Vulkan/RuntimePaths.h"
#include "Vulkan/VulkanMemory.h"

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_STATIC  // the extern copy is luma_tinyexr's (one per program)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Luma {
namespace {

// Records a color-image layout transition into `cmd`.
void TransitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout,
                     VkImageLayout newLayout, VkAccessFlags srcAccess,
                     VkAccessFlags dstAccess, VkPipelineStageFlags srcStage,
                     VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1,
                         &barrier);
}

}  // namespace

std::unique_ptr<Renderer> CreateVulkanRenderer(Window& window,
                                               const RendererConfig& config) {
    return std::make_unique<VulkanRenderer>(window, config);
}

VulkanRenderer::VulkanRenderer(Window& window, const RendererConfig& config)
    : m_window(window), m_config(config) {
    bool wantValidation = config.enableValidation;
#if defined(LUMA_CONFIG_SHIPPING)
    wantValidation = false;
#endif

    m_instance = std::make_unique<VulkanInstance>(
        config.appName, window.RequiredVulkanInstanceExtensions(),
        wantValidation);

    m_surface = reinterpret_cast<VkSurfaceKHR>(
        window.CreateVulkanSurface(reinterpret_cast<void*>(m_instance->Handle())));
    LUMA_ASSERT(m_surface != VK_NULL_HANDLE, "failed to create Vulkan surface");

    // The project browser is UI-only and must not enable heavyweight optional
    // device features.  Scene-rendering editor/runtime instances negotiate RT.
    m_device = std::make_unique<VulkanDevice>(m_instance->Handle(), m_surface,
                                              config.enableSceneRendering);
    m_swapchain = std::make_unique<VulkanSwapchain>(
        *m_device, m_surface, window.Width(), window.Height(), config.presentMode);

    CreateCommandResources();
    CreateFrameSync();
    CreateRenderFinishedSemaphores();
    m_gpuTimer = std::make_unique<VulkanGpuTimer>(m_device->Physical(), m_device->Logical(),
                                                  *m_device->Queues().graphics, kFramesInFlight, "UI");

#if defined(LUMA_SHADER_DIR)
    // Resolve shader/content roots at runtime: exe-relative in a packaged game,
    // the build-tree paths in the editor and dev-tree standalone (RuntimePaths).
    const std::string& shaderRoot = RenderPaths::ShaderRoot();

    m_uiPass = std::make_unique<VulkanUIPass>(
        m_device->Physical(), m_device->Logical(), m_commandPool,
        m_device->GraphicsQueue(), m_swapchain->Format(), kFramesInFlight,
        shaderRoot);

    if (!config.enableSceneRendering) return;

    // Vulkan deferred renderer for the editor viewport. It renders into an
    // offscreen G-Buffer + light-accumulation image that is registered with
    // the UI pass so the viewport panel can display it.
    m_vulkanDeferredRenderer = std::make_unique<Rendering::VulkanDeferredRenderer>(
        m_device->Physical(), m_device->Logical(), m_device->GraphicsQueue(),
        m_device->Queues().graphics.value(), *m_uiPass, shaderRoot, false, "",
        config.maxAnisotropy, config.textureMipBias, m_device->SupportsHardwareRayTracing());

    if (!m_vulkanDeferredRenderer->Initialize(1920, 1080)) {
        LUMA_LOG_ERROR("Vulkan", "Failed to initialize Vulkan deferred renderer");
        m_vulkanDeferredRenderer.reset();
    } else {
        LUMA_LOG_INFO("Vulkan", "Vulkan deferred renderer initialized");
    }

    // Dedicated deferred renderer for the Material Editor's scene viewport.
    // It owns a separate G-buffer and UI texture handle so rendering the
    // material viewport does not overwrite the main editor viewport.
    m_vulkanMaterialDeferredRenderer =
        std::make_unique<Rendering::VulkanDeferredRenderer>(
            m_device->Physical(), m_device->Logical(),
            m_device->GraphicsQueue(), m_device->Queues().graphics.value(),
            *m_uiPass, shaderRoot, /*useEnvironment=*/true,
            RenderPaths::ContentRoot() + "/skybox/DayEnvironmentHDRI089_4K_HDR.exr",
            config.maxAnisotropy, config.textureMipBias,
            m_device->SupportsHardwareRayTracing());
    // The material preview shows the HDRI (blurred) as its backdrop and lights
    // with it (Unreal's preview scene).

    m_vulkanMaterialDeferredRenderer->SetProfileName("Preview");
    if (!m_vulkanMaterialDeferredRenderer->Initialize(512, 320)) {
        LUMA_LOG_ERROR("Vulkan",
                       "Failed to initialize material deferred renderer");
        m_vulkanMaterialDeferredRenderer.reset();
    } else {
        LUMA_LOG_INFO("Vulkan", "Material deferred renderer initialized");
    }
#endif

    LUMA_LOG_INFO("Vulkan", "renderer ready");
}

VulkanRenderer::~VulkanRenderer() {
    if (m_device) vkDeviceWaitIdle(m_device->Logical());
    VkDevice device = m_device ? m_device->Logical() : VK_NULL_HANDLE;


    // Destroy Vulkan deferred renderers before the UI pass/device because
    // their output textures are registered with the UI descriptor cache.
    m_vulkanMaterialDeferredRenderer.reset();
    m_vulkanDeferredRenderer.reset();

    m_uiPass.reset();     // uses the device; destroy before it
    m_gpuTimer.reset();
    
    DestroyRenderFinishedSemaphores();
    for (auto& sem : m_imageAvailable) {
        if (sem) vkDestroySemaphore(device, sem, nullptr);
    }
    for (auto& fence : m_inFlight) {
        if (fence) vkDestroyFence(device, fence, nullptr);
    }
    if (m_commandPool) vkDestroyCommandPool(device, m_commandPool, nullptr);

    m_swapchain.reset();
    if (m_surface) vkDestroySurfaceKHR(m_instance->Handle(), m_surface, nullptr);
    m_device.reset();
    m_instance.reset();
}

void VulkanRenderer::CreateCommandResources() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = *m_device->Queues().graphics;
    VK_CHECK(vkCreateCommandPool(m_device->Logical(), &poolInfo, nullptr,
                                 &m_commandPool));

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = kFramesInFlight;
    VK_CHECK(vkAllocateCommandBuffers(m_device->Logical(), &allocInfo,
                                      m_commandBuffers.data()));
}

void VulkanRenderer::CreateFrameSync() {
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (u32 i = 0; i < kFramesInFlight; ++i) {
        VK_CHECK(vkCreateSemaphore(m_device->Logical(), &semInfo, nullptr,
                                   &m_imageAvailable[i]));
        VK_CHECK(vkCreateFence(m_device->Logical(), &fenceInfo, nullptr,
                               &m_inFlight[i]));
    }
}

void VulkanRenderer::CreateRenderFinishedSemaphores() {
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    m_renderFinished.resize(m_swapchain->ImageCount());
    for (auto& sem : m_renderFinished) {
        VK_CHECK(vkCreateSemaphore(m_device->Logical(), &semInfo, nullptr,
                                   &sem));
    }
}

void VulkanRenderer::DestroyRenderFinishedSemaphores() {
    for (auto& sem : m_renderFinished) {
        if (sem) vkDestroySemaphore(m_device->Logical(), sem, nullptr);
    }
    m_renderFinished.clear();
}

void VulkanRenderer::OnResize(u32 width, u32 height) {
    (void)width;
    (void)height;
    m_resizePending = true;
}

void VulkanRenderer::SetPresentMode(PresentMode mode) {
    if (mode == m_swapchain->RequestedPresentMode()) return;
    m_swapchain->SetRequestedPresentMode(mode);
    m_resizePending = true;  // rebuilt at the start of the next frame
}

void VulkanRenderer::RecreateSwapchain() {
    u32 width = m_window.Width();
    u32 height = m_window.Height();
    if (width == 0 || height == 0) return;  // minimized; try again later

    vkDeviceWaitIdle(m_device->Logical());
    m_swapchain->Recreate(width, height);
    DestroyRenderFinishedSemaphores();
    CreateRenderFinishedSemaphores();
    m_resizePending = false;
}

bool VulkanRenderer::AcquireOrRecreate() {
    if (m_resizePending) RecreateSwapchain();
    if (m_window.Width() == 0 || m_window.Height() == 0) return false;

    VkResult result = vkAcquireNextImageKHR(
        m_device->Logical(), m_swapchain->Handle(),
        std::numeric_limits<u64>::max(), m_imageAvailable[m_frame],
        VK_NULL_HANDLE, &m_imageIndex);

    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        RecreateSwapchain();
        return false;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        LUMA_LOG_ERROR("Vulkan", "acquire failed: {}", VkResultString(result));
        return false;
    }
    return true;
}

bool VulkanRenderer::BeginFrame() {
    LUMA_PROFILE_SCOPE("Frame Begin (fence + acquire)");
    vkWaitForFences(m_device->Logical(), 1, &m_inFlight[m_frame], VK_TRUE,
                    std::numeric_limits<u64>::max());

    if (!AcquireOrRecreate()) return false;

    vkResetFences(m_device->Logical(), 1, &m_inFlight[m_frame]);

    VkCommandBuffer cmd = m_commandBuffers[m_frame];
    vkResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &begin));
    // The frame's fence was waited above: this slot's previous timings are ready.
    m_gpuTimer->BeginFrame(cmd, m_frame);

    VkImage image = m_swapchain->Image(m_imageIndex);
    TransitionImage(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    VkClearValue clear{};
    clear.color = {{m_clearColor.r, m_clearColor.g, m_clearColor.b,
                    m_clearColor.a}};

    VkRenderingAttachmentInfo colorAttachment{};
    colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAttachment.imageView = m_swapchain->ImageView(m_imageIndex);
    colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.clearValue = clear;

    VkRenderingInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea.offset = {0, 0};
    rendering.renderArea.extent = m_swapchain->Extent();
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &colorAttachment;

    // Open the rendering pass and leave it open so DrawUI (and later, world
    // rendering) can record into it before EndFrame closes and presents.
    vkCmdBeginRendering(cmd, &rendering);
    m_frameActive = true;
    return true;
}

void VulkanRenderer::DrawUI(const UIDrawData& data) {
    if (!m_frameActive || !m_uiPass) return;
    GpuScope scope(m_gpuTimer.get(), m_commandBuffers[m_frame], "Slate UI");
    m_uiPass->Record(m_commandBuffers[m_frame], m_frame, data);
    Profiling::Global().Counters().drawCalls += data.commandCount;
}

TextureHandle VulkanRenderer::RenderSceneSnapshot(const Renderer2::DeferredSceneView& view,
                                                  u64 key) {
    if (!m_vulkanDeferredRenderer) return 0;
    m_vulkanDeferredRenderer->SetViewportDimensions(static_cast<i32>(view.width),
                                                    static_cast<i32>(view.height));
    m_vulkanDeferredRenderer->SetSnapshotTarget(key);
    m_vulkanDeferredRenderer->RenderScene(view);
    m_vulkanDeferredRenderer->SetSnapshotTarget(0);
    return m_vulkanDeferredRenderer->SnapshotTexture(key);
}

TextureHandle VulkanRenderer::CreateTexture(u32 width, u32 height,
                                            const void* rgba8Pixels) {
    return m_uiPass ? m_uiPass->CreateTexture(width, height, rgba8Pixels) : 0;
}

void VulkanRenderer::DestroyTexture(TextureHandle texture) {
    if (m_uiPass) m_uiPass->DestroyTexture(texture);
}

TextureHandle VulkanRenderer::RegisterExternalTexture(void* imageView) {
    VkImageView view = static_cast<VkImageView>(imageView);
    return m_uiPass ? m_uiPass->RegisterExternalTexture(view) : 0;
}

void VulkanRenderer::UpdateExternalTexture(TextureHandle handle, void* imageView) {
    VkImageView view = static_cast<VkImageView>(imageView);
    if (m_uiPass) m_uiPass->UpdateExternalTexture(handle, view);
}

void VulkanRenderer::EndFrame() {
    if (!m_frameActive) return;
    m_frameActive = false;

    VkCommandBuffer cmd = m_commandBuffers[m_frame];
    vkCmdEndRendering(cmd);

    VkImage image = m_swapchain->Image(m_imageIndex);
    VkExtent2D extent = m_swapchain->Extent();
    const bool capturing = !m_capturePath.empty();
    GpuBuffer captureBuffer{};

    if (capturing) {
        TransitionImage(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT);
        captureBuffer = CreateBuffer(
            m_device->Physical(), m_device->Logical(),
            VkDeviceSize(extent.width) * extent.height * 4,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, image,
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               captureBuffer.buffer, 1, &region);
        TransitionImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_ACCESS_TRANSFER_READ_BIT, 0,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    } else {
        TransitionImage(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }
    m_gpuTimer->EndFrame(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));

    VkSemaphore waitSem = m_imageAvailable[m_frame];
    VkSemaphore signalSem = m_renderFinished[m_imageIndex];
    VkPipelineStageFlags waitStage =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &waitSem;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &m_commandBuffers[m_frame];
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &signalSem;
    VK_CHECK(vkQueueSubmit(m_device->GraphicsQueue(), 1, &submit,
                           m_inFlight[m_frame]));

    VkSwapchainKHR swapchain = m_swapchain->Handle();
    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &signalSem;
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain;
    present.pImageIndices = &m_imageIndex;

    VkResult result;
    {
        LUMA_PROFILE_SCOPE("Present");
        result = vkQueuePresentKHR(m_device->PresentQueue(), &present);
    }
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR ||
        m_resizePending) {
        RecreateSwapchain();
    } else if (result != VK_SUCCESS) {
        LUMA_LOG_ERROR("Vulkan", "present failed: {}", VkResultString(result));
    }

    if (capturing) {
        // Wait for the copy to finish, then write the PNG (swapchain is BGRA).
        vkWaitForFences(m_device->Logical(), 1, &m_inFlight[m_frame], VK_TRUE,
                        std::numeric_limits<u64>::max());
        const u8* src = static_cast<const u8*>(captureBuffer.mapped);
        const usize pixels = usize(extent.width) * extent.height;
        std::vector<u8> rgba(pixels * 4);
        for (usize i = 0; i < pixels; ++i) {
            rgba[i * 4 + 0] = src[i * 4 + 2];
            rgba[i * 4 + 1] = src[i * 4 + 1];
            rgba[i * 4 + 2] = src[i * 4 + 0];
            rgba[i * 4 + 3] = src[i * 4 + 3];
        }
        stbi_write_png(m_capturePath.c_str(), int(extent.width),
                       int(extent.height), 4, rgba.data(),
                       int(extent.width) * 4);
        LUMA_LOG_INFO("Vulkan", "captured frame -> {}", m_capturePath);
        DestroyBuffer(m_device->Logical(), captureBuffer);
        m_capturePath.clear();
    }

    m_frame = (m_frame + 1) % kFramesInFlight;
}

void VulkanRenderer::WaitIdle() {
    if (m_device) vkDeviceWaitIdle(m_device->Logical());
}

}  // namespace Luma

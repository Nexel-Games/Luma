#include "Vulkan/VulkanDevice.h"

#include <cstring>
#include <cstdlib>
#include <iterator>
#include <set>
#include <vector>

namespace Luma {
namespace {

const char* kRequiredDeviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};

// All of these extensions and their matching feature bits are required before
// the renderer can build acceleration structures or submit a ray tracing
// pipeline.  They are intentionally treated as an all-or-nothing optional
// capability: enabling only part of the set is not useful and would turn a
// graceful Lumenite fallback into a device-creation failure.
const char* kRayTracingDeviceExtensions[] = {
    VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
    VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
    VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME,
    VK_KHR_RAY_QUERY_EXTENSION_NAME,
    VK_KHR_SPIRV_1_4_EXTENSION_NAME,
    VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME,
};

QueueFamilyIndices FindQueueFamilies(VkPhysicalDevice device,
                                     VkSurfaceKHR surface) {
    QueueFamilyIndices indices;
    u32 count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

    for (u32 i = 0; i < count; ++i) {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.graphics = i;
        }
        VkBool32 presentSupport = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface,
                                             &presentSupport);
        if (presentSupport) indices.present = i;
        if (indices.Complete()) break;
    }
    return indices;
}

bool HasExtension(const std::vector<VkExtensionProperties>& available, const char* name) {
    for (const auto& ext : available) {
        if (std::strcmp(ext.extensionName, name) == 0) return true;
    }
    return false;
}

std::vector<VkExtensionProperties> EnumerateExtensions(VkPhysicalDevice device) {
    u32 count = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> available(count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count,
                                         available.data());
    return available;
}

bool SupportsRequiredExtensions(VkPhysicalDevice device) {
    const auto available = EnumerateExtensions(device);
    for (const char* required : kRequiredDeviceExtensions) {
        if (!HasExtension(available, required)) return false;
    }
    return true;
}

bool SupportsRayTracing(VkPhysicalDevice device) {
    const auto available = EnumerateExtensions(device);
    for (const char* required : kRayTracingDeviceExtensions) {
        if (!HasExtension(available, required)) return false;
    }

    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rayTracing{};
    rayTracing.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{};
    acceleration.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    VkPhysicalDeviceRayQueryFeaturesKHR query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    rayTracing.pNext = &query;
    acceleration.pNext = &rayTracing;
    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.pNext = &acceleration;
    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &features12;
    vkGetPhysicalDeviceFeatures2(device, &features);
    // Typeless storage image access: NRD's SPIR-V (Luminite denoising) reads
    // and writes RWTexture2D<float4> without a declared format.
    return features.features.shaderStorageImageExtendedFormats == VK_TRUE &&
           features.features.shaderStorageImageReadWithoutFormat == VK_TRUE &&
           features.features.shaderStorageImageWriteWithoutFormat == VK_TRUE &&
           query.rayQuery == VK_TRUE && features.features.shaderInt64 == VK_TRUE &&
           features12.bufferDeviceAddress == VK_TRUE &&
           features12.scalarBlockLayout == VK_TRUE &&
           acceleration.accelerationStructure == VK_TRUE &&
           rayTracing.rayTracingPipeline == VK_TRUE;
}

bool SupportsDynamicRendering(VkPhysicalDevice device) {
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &features13;
    vkGetPhysicalDeviceFeatures2(device, &features2);
    return features13.dynamicRendering == VK_TRUE;
}

// Material system requirements: bindless texture arrays (descriptor
// indexing, core in Vulkan 1.2) and anisotropic filtering. Returns the name of
// the first missing feature, or nullptr when everything is supported.
const char* MissingMaterialFeature(VkPhysicalDevice device) {
    VkPhysicalDeviceVulkan12Features f12{};
    f12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &f12;
    vkGetPhysicalDeviceFeatures2(device, &features2);
    if (!features2.features.samplerAnisotropy) return "samplerAnisotropy";
    if (!f12.runtimeDescriptorArray) return "runtimeDescriptorArray";
    if (!f12.descriptorBindingPartiallyBound) return "descriptorBindingPartiallyBound";
    if (!f12.descriptorBindingVariableDescriptorCount)
        return "descriptorBindingVariableDescriptorCount";
    if (!f12.shaderSampledImageArrayNonUniformIndexing)
        return "shaderSampledImageArrayNonUniformIndexing";
    if (!f12.descriptorBindingSampledImageUpdateAfterBind)
        return "descriptorBindingSampledImageUpdateAfterBind";
    return nullptr;
}

int ScoreDevice(VkPhysicalDevice device, VkSurfaceKHR surface) {
    if (!FindQueueFamilies(device, surface).Complete()) return -1;
    if (!SupportsRequiredExtensions(device)) return -1;
    if (!SupportsDynamicRendering(device)) return -1;
    if (const char* missing = MissingMaterialFeature(device)) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);
        LUMA_LOG_ERROR("Vulkan", "GPU '{}' rejected: missing required feature {}",
                       props.deviceName, missing);
        return -1;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(device, &props);
    int score = 0;
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) score += 1000;
    score += static_cast<int>(props.limits.maxImageDimension2D);
    // Prefer a hardware RT-capable GPU when all other suitability checks tie,
    // while retaining non-RT devices as valid fallback devices.
    if (SupportsRayTracing(device)) score += 100;
    return score;
}

}  // namespace

VulkanDevice::VulkanDevice(VkInstance instance, VkSurfaceKHR surface)
    : VulkanDevice(instance, surface, true) {}

VulkanDevice::VulkanDevice(VkInstance instance, VkSurfaceKHR surface,
                           bool requestHardwareRayTracing)
    : m_surface(surface) {
    u32 count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    LUMA_ASSERT(count > 0, "no Vulkan physical devices found");
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());

    int best = -1;
    for (VkPhysicalDevice device : devices) {
        int score = ScoreDevice(device, surface);
        if (score > best) {
            best = score;
            m_physical = device;
        }
    }
    LUMA_ASSERT(m_physical != VK_NULL_HANDLE, "no suitable GPU found");

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(m_physical, &props);
    std::memcpy(m_deviceName.data(), props.deviceName, m_deviceName.size());
    const char* disableRt = std::getenv("LUMA_DISABLE_HW_RT");
    m_hardwareRayTracingSupported = requestHardwareRayTracing &&
        !(disableRt && std::strcmp(disableRt, "1") == 0) && SupportsRayTracing(m_physical);
    LUMA_LOG_INFO("Vulkan", "selected GPU: {} (driver {})", props.deviceName,
                  props.driverVersion);

    m_indices = FindQueueFamilies(m_physical, surface);

    std::set<u32> uniqueFamilies = {*m_indices.graphics, *m_indices.present};
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    float priority = 1.0f;
    for (u32 family : uniqueFamilies) {
        VkDeviceQueueCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = family;
        info.queueCount = 1;
        info.pQueuePriorities = &priority;
        queueInfos.push_back(info);
    }

    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;
    // glslc lowers `discard` (grid/sky shaders) to OpDemoteToHelperInvocation.
    features13.shaderDemoteToHelperInvocation = VK_TRUE;

    // Bindless material textures (one sampler2D[] indexed per material).
    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.pNext = &features13;
    features12.runtimeDescriptorArray = VK_TRUE;
    features12.descriptorBindingPartiallyBound = VK_TRUE;
    features12.descriptorBindingVariableDescriptorCount = VK_TRUE;
    features12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    features12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &features12;
    features2.features.samplerAnisotropy = VK_TRUE;

    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rayTracing{};
    VkPhysicalDeviceAccelerationStructureFeaturesKHR acceleration{};
    VkPhysicalDeviceRayQueryFeaturesKHR query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    std::vector<const char*> enabledExtensions(
        std::begin(kRequiredDeviceExtensions), std::end(kRequiredDeviceExtensions));
    if (m_hardwareRayTracingSupported) {
        features2.features.shaderInt64 = VK_TRUE;
        features2.features.shaderStorageImageExtendedFormats = VK_TRUE;
        features2.features.shaderStorageImageReadWithoutFormat = VK_TRUE;
        features2.features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
        enabledExtensions.insert(enabledExtensions.end(), std::begin(kRayTracingDeviceExtensions),
                                 std::end(kRayTracingDeviceExtensions));
        rayTracing.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
        rayTracing.rayTracingPipeline = VK_TRUE;
        query.rayQuery = VK_TRUE;
        rayTracing.pNext = &query;
        acceleration.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
        acceleration.accelerationStructure = VK_TRUE;
        acceleration.pNext = &rayTracing;
        // Buffer device address is a Vulkan 1.2 core feature.  Request it on
        // the existing Vulkan12 aggregate instead of adding the promoted
        // VkPhysicalDeviceBufferDeviceAddressFeatures struct to the same
        // pNext chain (the duplicate feature struct is invalid and some
        // drivers corrupt state while processing it).
        features12.bufferDeviceAddress = VK_TRUE;
        features12.scalarBlockLayout = VK_TRUE;
        features13.pNext = &acceleration;
    }

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.pNext = &features2;
    createInfo.queueCreateInfoCount = static_cast<u32>(queueInfos.size());
    createInfo.pQueueCreateInfos = queueInfos.data();
    createInfo.enabledExtensionCount = static_cast<u32>(enabledExtensions.size());
    createInfo.ppEnabledExtensionNames = enabledExtensions.data();

    VK_CHECK(vkCreateDevice(m_physical, &createInfo, nullptr, &m_device));

    vkGetDeviceQueue(m_device, *m_indices.graphics, 0, &m_graphicsQueue);
    vkGetDeviceQueue(m_device, *m_indices.present, 0, &m_presentQueue);
    LUMA_LOG_INFO("Vulkan", "logical device created (graphics={}, present={})",
                  *m_indices.graphics, *m_indices.present);
    LUMA_LOG_INFO("Vulkan", "hardware ray tracing: {}", m_hardwareRayTracingSupported ? "available" : "unavailable; Lumenite will use its fallback backend");
}

VulkanDevice::~VulkanDevice() {
    if (m_device) vkDestroyDevice(m_device, nullptr);
}

}  // namespace Luma

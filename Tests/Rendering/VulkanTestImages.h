#pragma once

// Small helpers for GPU tests that build device-local images by hand
// (used with VulkanTestFixture).
#include <catch2/catch_test_macros.hpp>

#include <cstring>

#include "Vulkan/VulkanMemory.h"
#include "VulkanTestFixture.h"

namespace LumaTestImages {

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

inline Image Make(VulkanTestFixture& f, VkFormat format, VkImageUsageFlags usage,
                  VkImageAspectFlags aspect, Luma::u32 w, Luma::u32 h) {
    Image s;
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

inline void Destroy(VulkanTestFixture& f, Image& s) {
    vkDestroyImageView(f.Logical(), s.view, nullptr);
    vkDestroyImage(f.Logical(), s.image, nullptr);
    vkFreeMemory(f.Logical(), s.memory, nullptr);
    s = {};
}

inline void Transition(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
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

// IEEE half -> float (readback of *16_SFLOAT targets).
inline float HalfToFloat(Luma::u16 h) {
    const Luma::u32 sign = (h & 0x8000u) << 16;
    Luma::u32 exponent = (h >> 10) & 0x1fu;
    Luma::u32 mantissa = h & 0x3ffu;
    Luma::u32 bits;
    if (exponent == 0) {
        if (mantissa == 0) {
            bits = sign;
        } else {  // subnormal
            exponent = 127 - 15 + 1;
            while ((mantissa & 0x400u) == 0) { mantissa <<= 1; --exponent; }
            bits = sign | (exponent << 23) | ((mantissa & 0x3ffu) << 13);
        }
    } else if (exponent == 31) {
        bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
        bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
    }
    float out;
    std::memcpy(&out, &bits, 4);
    return out;
}

}  // namespace LumaTestImages

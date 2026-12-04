#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include <vulkan/vulkan.h>

#include "Luma/Core/Types.h"

namespace Luma {

// A small post-process graph native to the Vulkan backend. Nodes declare the
// named HDR resources they read and write; the graph resolves a deterministic
// execution order (writers before readers) and plans the read-after-write image
// layout transitions, then records the passes into a command buffer inserting
// those barriers. It deliberately does NOT depend on the (removed) command-list
// RHI; it operates on the real renderer's Vulkan primitives.
//
// ResolveOrder() and PlanBarriers() are pure (no VkDevice) and unit-tested.

// Declares a transient render target the graph manages.
struct PostFxResourceDesc {
    std::string name;
    VkFormat format = VK_FORMAT_UNDEFINED;
    u32 width = 0;
    u32 height = 0;
};

// Runtime binding of resource names to live image views, supplied at execution.
class PostFxResources {
public:
    void Bind(const std::string& name, VkImageView view) { m_views[name] = view; }
    VkImageView View(const std::string& name) const {
        auto it = m_views.find(name);
        return it == m_views.end() ? VK_NULL_HANDLE : it->second;
    }
    bool Has(const std::string& name) const { return m_views.count(name) != 0; }

private:
    std::unordered_map<std::string, VkImageView> m_views;
};

using PostFxExec = std::function<void(VkCommandBuffer, PostFxResources&)>;

struct PostFxPassDesc {
    std::string name;
    std::vector<std::string> reads;
    std::vector<std::string> writes;
    PostFxExec exec;
};

// A planned layout transition for a resource, emitted just before the pass at
// `passIndex` (an index into the resolved order) first reads it after a write.
struct PostFxBarrier {
    std::string resource;
    VkImageLayout from = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageLayout to = VK_IMAGE_LAYOUT_UNDEFINED;
    u32 passIndex = 0;
};

class PostProcessGraph {
public:
    void RegisterResource(const PostFxResourceDesc& desc);
    void AddPass(std::string name, std::vector<std::string> reads,
                 std::vector<std::string> writes, PostFxExec exec);

    // Deterministic topological order (writers before readers). On a cycle,
    // returns empty and sets Error().
    std::vector<std::string> ResolveOrder() const;

    // Read-after-write layout transitions in resolved order. A resource first
    // written (COLOR_ATTACHMENT_OPTIMAL) then read becomes SHADER_READ_ONLY.
    std::vector<PostFxBarrier> PlanBarriers() const;

    const std::vector<PostFxResourceDesc>& Resources() const { return m_resources; }
    const PostFxPassDesc* FindPass(const std::string& name) const;

    bool HasError() const { return !m_error.empty(); }
    const std::string& Error() const { return m_error; }

private:
    std::vector<PostFxResourceDesc> m_resources;
    std::vector<PostFxPassDesc> m_passes;
    mutable std::string m_error;
};

}  // namespace Luma

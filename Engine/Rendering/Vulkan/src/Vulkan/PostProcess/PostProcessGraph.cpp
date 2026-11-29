#include "Vulkan/PostProcess/PostProcessGraph.h"

#include <unordered_map>
#include <unordered_set>

namespace Luma {

void PostProcessGraph::RegisterResource(const PostFxResourceDesc& desc) {
    m_resources.push_back(desc);
}

void PostProcessGraph::AddPass(std::string name, std::vector<std::string> reads,
                               std::vector<std::string> writes, PostFxExec exec) {
    m_passes.push_back({std::move(name), std::move(reads), std::move(writes), std::move(exec)});
}

const PostFxPassDesc* PostProcessGraph::FindPass(const std::string& name) const {
    for (const auto& p : m_passes) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

std::vector<std::string> PostProcessGraph::ResolveOrder() const {
    m_error.clear();

    const size_t n = m_passes.size();
    // Map a resource name to the index of the pass that writes it (last writer).
    std::unordered_map<std::string, size_t> writer;
    for (size_t i = 0; i < n; ++i) {
        for (const auto& w : m_passes[i].writes) writer[w] = i;
    }

    // Edge writer(resource) -> reader(resource). Build adjacency + in-degrees.
    std::vector<std::vector<size_t>> adj(n);
    std::vector<int> indeg(n, 0);
    for (size_t i = 0; i < n; ++i) {
        std::unordered_set<size_t> preds;  // dedupe multiple reads of one writer
        for (const auto& r : m_passes[i].reads) {
            auto it = writer.find(r);
            if (it != writer.end() && it->second != i) preds.insert(it->second);
        }
        for (size_t p : preds) {
            adj[p].push_back(i);
            ++indeg[i];
        }
    }

    // Kahn's algorithm; ties broken by original insertion order for determinism.
    std::vector<std::string> order;
    order.reserve(n);
    std::vector<bool> done(n, false);
    for (size_t produced = 0; produced < n; ++produced) {
        size_t pick = n;
        for (size_t i = 0; i < n; ++i) {
            if (!done[i] && indeg[i] == 0) { pick = i; break; }
        }
        if (pick == n) {
            m_error = "PostProcessGraph: cycle detected in pass dependencies";
            return {};
        }
        done[pick] = true;
        order.push_back(m_passes[pick].name);
        for (size_t s : adj[pick]) --indeg[s];
    }
    return order;
}

std::vector<PostFxBarrier> PostProcessGraph::PlanBarriers() const {
    std::vector<PostFxBarrier> barriers;
    const auto order = ResolveOrder();
    if (HasError()) return barriers;

    // Track each resource's current layout as passes execute in order.
    std::unordered_map<std::string, VkImageLayout> layout;

    for (size_t idx = 0; idx < order.size(); ++idx) {
        const PostFxPassDesc* pass = FindPass(order[idx]);
        if (!pass) continue;

        // A read of a resource previously written as a color attachment needs a
        // transition to shader-read before this pass samples it.
        for (const auto& r : pass->reads) {
            auto it = layout.find(r);
            if (it != layout.end() && it->second == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
                barriers.push_back({r, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                    static_cast<u32>(idx)});
                it->second = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }
        }
        // Writing a resource leaves it as a color attachment.
        for (const auto& w : pass->writes) {
            layout[w] = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
    }
    return barriers;
}

}  // namespace Luma

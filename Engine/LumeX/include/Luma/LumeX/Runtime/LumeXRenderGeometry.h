#pragma once

#include <algorithm>
#include <map>
#include <vector>

#include "Luma/LumeX/Runtime/LumeXService.h"

namespace Luma::LumeX {

struct RenderParticleSegment {
    Math::Vec3 start;
    Math::Vec3 end;
    Math::Vec4 color;
    f32 width = 0.1f;
};

// Build geometry from the live simulation snapshot. A ribbon joins particles
// within one emitter in birth order; trails use motion from the last tick; a
// beam joins the emitter origin to each live endpoint.
inline void BuildRenderSegments(const std::vector<RenderParticleSprite>& particles,
                                std::vector<RenderParticleSegment>& out) {
    std::map<std::pair<u32, u32>, std::vector<const RenderParticleSprite*>> ribbons;
    for (const auto& p : particles) {
        if (p.renderer == RendererKind::Ribbon) {
            ribbons[{p.instanceIndex, p.emitterIndex}].push_back(&p);
        } else if (p.renderer == RendererKind::Trail || p.renderer == RendererKind::Beam) {
            const Math::Vec3 start = p.renderer == RendererKind::Trail
                                         ? p.previousPosition : p.emitterOrigin;
            const Math::Vec3 delta = p.position - start;
            if (Math::Dot(delta, delta) > 1e-8f)
                out.push_back({start, p.position, p.color, std::max(0.005f, p.size.x)});
        }
    }
    for (auto& [key, group] : ribbons) {
        std::stable_sort(group.begin(), group.end(), [](const auto* a, const auto* b) {
            return a->normalizedAge > b->normalizedAge;
        });
        for (usize i = 1; i < group.size(); ++i) {
            const auto& a = *group[i - 1];
            const auto& b = *group[i];
            out.push_back({a.position, b.position, b.color,
                           std::max(0.005f, (a.size.x + b.size.x) * 0.5f)});
        }
    }
}

}  // namespace Luma::LumeX

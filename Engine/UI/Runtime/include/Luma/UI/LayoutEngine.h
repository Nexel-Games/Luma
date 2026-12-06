#pragma once

#include <unordered_map>

#include "Luma/UI/UIRegistry.h"

namespace Luma::UI {

enum class CanvasScalePolicy : u8 { ConstantPixelSize, ScaleWithScreenSize };

struct LayoutContext {
    Math::Vec2 viewportSize{};
    Math::Vec2 referenceResolution{1920.0f, 1080.0f};
    Insets safeArea{};  // physical pixels reserved from each viewport edge
    CanvasScalePolicy scalePolicy = CanvasScalePolicy::ScaleWithScreenSize;
};

struct LayoutResult {
    bool recomputed = false;
    f32 scale = 1.0f;
    usize arrangedElements = 0;
    Rect rootRect{};
};

class LayoutEngine {
public:
    LayoutResult Update(Registry& registry, const LayoutContext& context);
    void Forget(const Registry& registry) { m_cache.erase(registry.InstanceId()); }

private:
    struct Cache {
        u64 revision = 0;
        LayoutContext context{};
        LayoutResult result{};
    };
    std::unordered_map<u64, Cache> m_cache;
};

}  // namespace Luma::UI

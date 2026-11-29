#pragma once

#include <functional>
#include <string_view>
#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Luma/UI/CanvasInstance.h"
#include "Luma/UI/Typography.h"

namespace Luma::UI {

struct CanvasRenderMetrics {
    usize visitedElements = 0;
    usize visibleElements = 0;
    usize quads = 0;
    usize batches = 0;
    usize missingResources = 0;
    usize glyphs = 0;
    usize missingGlyphs = 0;
};

class CanvasDrawList {
public:
    void Begin(f32 displayWidth, f32 displayHeight);
    void PushClip(Rect clip);
    void PopClip();
    void AddQuad(TextureHandle texture, const Rect& destination, const Rect& uv,
                 Color color, f32 opacity = 1.0f, f32 rotationDegrees = 0.0f,
                 Math::Vec2 pivot = {0.5f, 0.5f});
    void AddEllipse(const Rect& destination, Color color, f32 opacity = 1.0f,
                    u32 segments = 24);
    const UIDrawData& Build();

    usize QuadCount() const { return m_quadCount; }
    usize BatchCount() const { return m_commands.size(); }

private:
    Rect CurrentClip() const;
    void EnsureCommand(TextureHandle texture);

    std::vector<UIVertex> m_vertices;
    std::vector<u32> m_indices;
    std::vector<UIDrawCommand> m_commands;
    std::vector<Rect> m_clips;
    f32 m_displayWidth = 0.0f;
    f32 m_displayHeight = 0.0f;
    UIDrawData m_data{};
    usize m_quadCount = 0;
};

class CanvasRenderer {
public:
    using TextureResolver = std::function<TextureHandle(std::string_view asset)>;

    const UIDrawData& Build(const CanvasInstance& instance, f32 displayWidth,
                            f32 displayHeight, TextureResolver resolveTexture = {},
                            const FontProvider* fonts = nullptr);
    void Submit(Renderer& renderer) { renderer.DrawUI(m_drawList.Build()); }
    const CanvasRenderMetrics& Metrics() const { return m_metrics; }

private:
    void DrawElement(const Registry& registry, ElementHandle handle, f32 inheritedOpacity,
                     const TextureResolver& resolveTexture, const FontProvider* fonts);

    CanvasDrawList m_drawList;
    CanvasRenderMetrics m_metrics{};
    TextLayouter m_textLayouter;
};

}  // namespace Luma::UI

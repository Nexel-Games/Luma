#include "Luma/UI/CanvasRenderer.h"

#include <algorithm>
#include <cmath>

namespace Luma::UI {

u32 Color::Packed(f32 opacity) const {
    const f32 clamped = std::clamp(opacity, 0.0f, 1.0f);
    const u8 alpha = static_cast<u8>(std::round(static_cast<f32>(a) * clamped));
    return u32(r) | (u32(g) << 8) | (u32(b) << 16) | (u32(alpha) << 24);
}

void CanvasDrawList::Begin(f32 displayWidth, f32 displayHeight) {
    m_vertices.clear();
    m_indices.clear();
    m_commands.clear();
    m_clips.clear();
    m_quadCount = 0;
    m_displayWidth = displayWidth;
    m_displayHeight = displayHeight;
}

Rect CanvasDrawList::CurrentClip() const {
    return m_clips.empty() ? Rect{0, 0, m_displayWidth, m_displayHeight} : m_clips.back();
}

void CanvasDrawList::PushClip(Rect clip) {
    const Rect parent = CurrentClip();
    const f32 left = std::max(parent.x, clip.x);
    const f32 top = std::max(parent.y, clip.y);
    const f32 right = std::min(parent.Right(), clip.Right());
    const f32 bottom = std::min(parent.Bottom(), clip.Bottom());
    m_clips.push_back({left, top, std::max(0.0f, right - left),
                       std::max(0.0f, bottom - top)});
}

void CanvasDrawList::PopClip() {
    if (!m_clips.empty()) m_clips.pop_back();
}

void CanvasDrawList::EnsureCommand(TextureHandle texture) {
    const Rect clip = CurrentClip();
    const bool newBatch = m_commands.empty() || m_commands.back().texture != texture ||
        m_commands.back().clipX != clip.x || m_commands.back().clipY != clip.y ||
        m_commands.back().clipW != clip.width || m_commands.back().clipH != clip.height;
    if (!newBatch) return;
    m_commands.push_back({static_cast<u32>(m_indices.size()), 0, texture,
                          clip.x, clip.y, clip.width, clip.height});
}

void CanvasDrawList::AddQuad(TextureHandle texture, const Rect& destination, const Rect& uv,
                             Color color, f32 opacity, f32 rotationDegrees, Math::Vec2 pivot) {
    if (destination.width <= 0.0f || destination.height <= 0.0f || opacity <= 0.0f || color.a == 0)
        return;
    EnsureCommand(texture);
    const u32 base = static_cast<u32>(m_vertices.size());
    const u32 packed = color.Packed(opacity);
    const f32 pivotX = destination.x + destination.width * pivot.x;
    const f32 pivotY = destination.y + destination.height * pivot.y;
    const f32 radians = rotationDegrees * 3.14159265358979323846f / 180.0f;
    const f32 cosine = std::cos(radians);
    const f32 sine = std::sin(radians);
    auto vertex = [&](f32 x, f32 y, f32 u, f32 v) {
        const f32 localX = x - pivotX;
        const f32 localY = y - pivotY;
        m_vertices.push_back({pivotX + localX * cosine - localY * sine,
                              pivotY + localX * sine + localY * cosine, u, v, packed});
    };
    vertex(destination.x, destination.y, uv.x, uv.y);
    vertex(destination.Right(), destination.y, uv.Right(), uv.y);
    vertex(destination.Right(), destination.Bottom(), uv.Right(), uv.Bottom());
    vertex(destination.x, destination.Bottom(), uv.x, uv.Bottom());
    const u32 indices[] = {base, base + 1, base + 2, base + 2, base + 3, base};
    m_indices.insert(m_indices.end(), std::begin(indices), std::end(indices));
    m_commands.back().indexCount += 6;
    ++m_quadCount;
}

void CanvasDrawList::AddEllipse(const Rect& destination, Color color, f32 opacity, u32 segments) {
    if (destination.width <= 0.0f || destination.height <= 0.0f || opacity <= 0.0f || color.a == 0)
        return;
    segments = std::max(3u, segments);
    EnsureCommand(0);
    const u32 base = static_cast<u32>(m_vertices.size());
    const u32 packed = color.Packed(opacity);
    const f32 centerX = destination.x + destination.width * 0.5f;
    const f32 centerY = destination.y + destination.height * 0.5f;
    m_vertices.push_back({centerX, centerY, 0.5f, 0.5f, packed});
    for (u32 i = 0; i <= segments; ++i) {
        const f32 angle = static_cast<f32>(i) * 2.0f * 3.14159265358979323846f /
                          static_cast<f32>(segments);
        m_vertices.push_back({centerX + std::cos(angle) * destination.width * 0.5f,
                              centerY + std::sin(angle) * destination.height * 0.5f,
                              0.5f + std::cos(angle) * 0.5f,
                              0.5f + std::sin(angle) * 0.5f, packed});
    }
    for (u32 i = 0; i < segments; ++i) {
        m_indices.push_back(base);
        m_indices.push_back(base + i + 1);
        m_indices.push_back(base + i + 2);
    }
    m_commands.back().indexCount += segments * 3;
}

const UIDrawData& CanvasDrawList::Build() {
    m_data.vertices = m_vertices.data();
    m_data.vertexCount = static_cast<u32>(m_vertices.size());
    m_data.indices = m_indices.data();
    m_data.indexCount = static_cast<u32>(m_indices.size());
    m_data.commands = m_commands.data();
    m_data.commandCount = static_cast<u32>(m_commands.size());
    m_data.displayWidth = m_displayWidth;
    m_data.displayHeight = m_displayHeight;
    return m_data;
}

const UIDrawData& CanvasRenderer::Build(const CanvasInstance& instance, f32 displayWidth,
                                        f32 displayHeight, TextureResolver resolveTexture,
                                        const FontProvider* fonts) {
    m_drawList.Begin(displayWidth, displayHeight);
    m_metrics = {};
    if (instance.IsEnabled() && instance.IsVisible())
        DrawElement(instance.Elements(), instance.Elements().Root(), 1.0f, resolveTexture, fonts);
    m_metrics.quads = m_drawList.QuadCount();
    m_metrics.batches = m_drawList.BatchCount();
    return m_drawList.Build();
}

void CanvasRenderer::DrawElement(const Registry& registry, ElementHandle handle,
                                 f32 inheritedOpacity, const TextureResolver& resolveTexture,
                                 const FontProvider* fonts) {
    const Element* element = registry.Resolve(handle);
    if (!element) return;
    ++m_metrics.visitedElements;
    if (!element->enabled || !element->visible) return;
    ++m_metrics.visibleElements;
    const f32 opacity = inheritedOpacity * std::clamp(element->visual.opacity, 0.0f, 1.0f);
    TextureHandle texture = 0;
    if (element->visual.type == VisualType::Image && !element->visual.textureAsset.empty()) {
        texture = resolveTexture ? resolveTexture(element->visual.textureAsset) : 0;
        if (texture == 0) ++m_metrics.missingResources;
    }
    switch (element->visual.type) {
        case VisualType::Rectangle:
            m_drawList.AddQuad(0, element->computedRect, {0, 0, 1, 1}, element->visual.color,
                               opacity, element->rectTransform.rotationDegrees,
                               element->rectTransform.pivot);
            break;
        case VisualType::Image:
            m_drawList.AddQuad(texture, element->computedRect, element->visual.uv,
                               element->visual.color, opacity,
                               element->rectTransform.rotationDegrees,
                               element->rectTransform.pivot);
            break;
        case VisualType::ProgressBar: {
            m_drawList.AddQuad(0, element->computedRect, {0, 0, 1, 1},
                               element->visual.secondaryColor, opacity);
            Rect fill = element->computedRect;
            const f32 progress = std::clamp(element->visual.progress, 0.0f, 1.0f);
            switch (element->visual.fillDirection) {
                case FillDirection::LeftToRight: fill.width *= progress; break;
                case FillDirection::RightToLeft:
                    fill.x += fill.width * (1.0f - progress); fill.width *= progress; break;
                case FillDirection::TopToBottom: fill.height *= progress; break;
                case FillDirection::BottomToTop:
                    fill.y += fill.height * (1.0f - progress); fill.height *= progress; break;
            }
            m_drawList.AddQuad(0, fill, {0, 0, 1, 1}, element->visual.color, opacity);
            break;
        }
        case VisualType::Shape:
            if (element->visual.shape == ShapeType::Ellipse)
                m_drawList.AddEllipse(element->computedRect, element->visual.color, opacity);
            else
                m_drawList.AddQuad(0, element->computedRect, {0, 0, 1, 1},
                                   element->visual.color, opacity,
                                   element->rectTransform.rotationDegrees,
                                   element->rectTransform.pivot);
            break;
        case VisualType::None: break;
    }
    if (!element->text.content.empty()) {
        if (!fonts) {
            ++m_metrics.missingResources;
        } else {
            const TextLayoutResult& layout = m_textLayouter.Layout(element->text,
                                                                   element->computedRect, *fonts);
            m_metrics.glyphs += layout.glyphs.size();
            m_metrics.missingGlyphs += layout.missingGlyphs;
            m_drawList.PushClip(element->computedRect);
            if (!layout.glyphs.empty()) {
                const TextComponent& text = element->text;
                // Redraw the whole glyph run offset by (dx, dy) in a single color.
                auto drawGlyphRun = [&](f32 dx, f32 dy, Color color) {
                    for (const PositionedGlyph& g : layout.glyphs)
                        m_drawList.AddQuad(g.glyph.texture,
                            {g.x + dx, g.y + dy, g.glyph.width, g.glyph.height},
                            g.glyph.uv, color, opacity);
                };
                // Pass 1: background chip behind the measured glyph block.
                if (text.backgroundEnabled) {
                    f32 minX = layout.glyphs.front().x;
                    f32 minY = layout.glyphs.front().y;
                    f32 maxX = minX;
                    f32 maxY = minY;
                    for (const PositionedGlyph& g : layout.glyphs) {
                        minX = std::min(minX, g.x);
                        minY = std::min(minY, g.y);
                        maxX = std::max(maxX, g.x + g.glyph.width);
                        maxY = std::max(maxY, g.y + g.glyph.height);
                    }
                    const Insets& pad = text.backgroundPadding;
                    m_drawList.AddQuad(0,
                        {minX - pad.left, minY - pad.top,
                         (maxX - minX) + pad.left + pad.right,
                         (maxY - minY) + pad.top + pad.bottom},
                        {0, 0, 1, 1}, text.backgroundColor, opacity);
                }
                // Pass 2: drop shadow, optionally softened with a small offset ring.
                if (text.shadowEnabled) {
                    drawGlyphRun(text.shadowOffset.x, text.shadowOffset.y, text.shadowColor);
                    if (text.shadowSoftness > 0.0f) {
                        const f32 s = text.shadowSoftness;
                        const Math::Vec2 ring[4] = {{s, 0}, {-s, 0}, {0, s}, {0, -s}};
                        for (const Math::Vec2& o : ring)
                            drawGlyphRun(text.shadowOffset.x + o.x,
                                         text.shadowOffset.y + o.y, text.shadowColor);
                    }
                }
                // Pass 3: outline ring (8 offsets) at the clamped width.
                if (text.outlineEnabled && text.outlineWidth > 0.0f) {
                    const f32 w = std::clamp(text.outlineWidth, 0.0f, 4.0f);
                    const Math::Vec2 ring[8] = {{w, 0},  {-w, 0}, {0, w},  {0, -w},
                                                {w, w},  {w, -w}, {-w, w}, {-w, -w}};
                    for (const Math::Vec2& o : ring)
                        drawGlyphRun(o.x, o.y, text.outlineColor);
                }
                // Pass 4: fill.
                drawGlyphRun(0.0f, 0.0f, text.color);
            }
            m_drawList.PopClip();
        }
    }
    if (element->visual.clipChildren) m_drawList.PushClip(element->computedRect);
    for (ElementHandle child : element->children)
        DrawElement(registry, child, opacity, resolveTexture, fonts);
    if (element->visual.clipChildren) m_drawList.PopClip();
}

}  // namespace Luma::UI

#pragma once

#include <string_view>
#include <unordered_map>
#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Luma/UI/UITypes.h"

namespace Luma::UI {

struct GlyphMetrics {
    TextureHandle texture = 0;
    Rect uv{};
    f32 width = 0.0f;
    f32 height = 0.0f;
    f32 bearingX = 0.0f;
    f32 bearingY = 0.0f;
    f32 advance = 0.0f;
    bool valid = false;
};

class FontProvider {
public:
    virtual ~FontProvider() = default;
    virtual GlyphMetrics ResolveGlyph(std::string_view fontAsset, u32 codepoint,
                                      f32 pixelSize) const = 0;
    virtual f32 LineHeight(std::string_view fontAsset, f32 pixelSize) const = 0;
};

struct PositionedGlyph {
    GlyphMetrics glyph{};
    u32 codepoint = 0;
    f32 x = 0.0f;
    f32 y = 0.0f;
};

struct TextLayoutResult {
    std::vector<PositionedGlyph> glyphs;
    f32 width = 0.0f;
    f32 height = 0.0f;
    usize lineCount = 0;
    usize missingGlyphs = 0;
};

class TextLayouter {
public:
    const TextLayoutResult& Layout(const TextComponent& text, const Rect& bounds,
                                   const FontProvider& fonts);
    void Clear() { m_cache.clear(); }
    usize CacheHits() const { return m_cacheHits; }

private:
    std::unordered_map<std::string, TextLayoutResult> m_cache;
    usize m_cacheHits = 0;
};

}  // namespace Luma::UI

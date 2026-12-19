#include "Luma/Slate/Font.h"

#include <fstream>
#include <vector>

#include "Luma/Core/Log.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace Luma::Slate {
namespace {

// Decodes the UTF-8 codepoint at text[i] and advances i (invalid bytes are
// consumed one at a time and reported as U+FFFD).
u32 NextCodepoint(std::string_view text, usize& i) {
    const auto b0 = static_cast<unsigned char>(text[i++]);
    if (b0 < 0x80) return b0;
    int extra = (b0 & 0xE0) == 0xC0 ? 1 : (b0 & 0xF0) == 0xE0 ? 2 : (b0 & 0xF8) == 0xF0 ? 3 : -1;
    if (extra < 0) return 0xFFFD;
    u32 cp = b0 & (0x3F >> extra);
    for (; extra > 0; --extra) {
        if (i >= text.size() || (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (static_cast<unsigned char>(text[i++]) & 0x3F);
    }
    return cp;
}

}  // namespace

bool Font::LoadFromFile(Renderer& renderer, const std::string& ttfPath,
                        f32 pixelHeight, f32 renderScale) {
    std::ifstream file(ttfPath, std::ios::binary | std::ios::ate);
    if (!file) {
        LUMA_LOG_ERROR("Slate", "font not found: {}", ttfPath);
        return false;
    }
    std::streamsize size = file.tellg();
    file.seekg(0);
    std::vector<u8> ttf(static_cast<usize>(size));
    file.read(reinterpret_cast<char*>(ttf.data()), size);

    m_pixelHeight = pixelHeight;
    m_renderScale = renderScale > 0.0f ? renderScale : 1.0f;
    // Rasterize the atlas at physical density so hi-DPI stays crisp; everything
    // the caller sees (metrics, emitted quads) is divided back to logical units
    // by `invScale` below, so layout is resolution-independent.
    const f32 bakeHeight = pixelHeight * m_renderScale;
    const f32 invScale = 1.0f / m_renderScale;

    // Bake into the smallest square atlas that holds every glyph
    // (stbtt_BakeFontBitmap returns <= 0 when they don't all fit).
    std::vector<u8> alpha;
    std::vector<stbtt_bakedchar> baked(kCharCount);
    int result = 0;
    for (u32 side = 512; side <= 4096; side *= 2) {
        m_atlasWidth = m_atlasHeight = side;
        alpha.assign(static_cast<usize>(side) * side, 0);
        result = stbtt_BakeFontBitmap(ttf.data(), 0, bakeHeight, alpha.data(),
                                      static_cast<int>(side), static_cast<int>(side),
                                      kFirstChar, kCharCount, baked.data());
        if (result > 0) break;
    }
    if (result <= 0) {
        LUMA_LOG_ERROR("Slate", "failed to bake font atlas: {}", ttfPath);
        return false;
    }

    // Atlas coords (x0..y1) stay in physical atlas pixels for UV sampling;
    // pen metrics (xoff/yoff/xadvance) are converted to logical units.
    m_chars.resize(kCharCount);
    for (int i = 0; i < kCharCount; ++i) {
        m_chars[i] = BakedChar{baked[i].x0,          baked[i].y0,
                               baked[i].x1,          baked[i].y1,
                               baked[i].xoff * invScale,
                               baked[i].yoff * invScale,
                               baked[i].xadvance * invScale};
    }

    // Vertical metrics for baseline placement and line height (baked at physical
    // density, reported logical).
    stbtt_fontinfo info{};
    stbtt_InitFont(&info, ttf.data(),
                   stbtt_GetFontOffsetForIndex(ttf.data(), 0));
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    float scale = stbtt_ScaleForPixelHeight(&info, bakeHeight);
    m_ascent = ascent * scale * invScale;
    m_lineHeight = (ascent - descent + lineGap) * scale * invScale;

    // Expand single-channel coverage to RGBA8 (white, alpha = coverage).
    std::vector<u32> rgba(static_cast<usize>(m_atlasWidth) * m_atlasHeight);
    for (usize i = 0; i < rgba.size(); ++i) {
        u32 cov = alpha[i];
        rgba[i] = 0x00FFFFFFu | (cov << 24);
    }
    m_atlas = renderer.CreateTexture(m_atlasWidth, m_atlasHeight, rgba.data());
    LUMA_LOG_INFO("Slate", "font '{}' baked @ {}px logical x{} dpr (atlas {}x{})",
                  ttfPath, pixelHeight, m_renderScale, m_atlasWidth, m_atlasHeight);
    return m_atlas != 0;
}

Vec2 Font::Measure(std::string_view text) const {
    if (m_chars.empty()) return Vec2{0.0f, m_lineHeight};  // not loaded
    f32 width = 0.0f;
    for (usize i = 0; i < text.size();) {
        const int idx = static_cast<int>(NextCodepoint(text, i)) - kFirstChar;
        if (idx < 0 || idx >= kCharCount) continue;
        width += m_chars[static_cast<usize>(idx)].xadvance;
    }
    return Vec2{width, m_lineHeight};
}

void Font::Layout(
    Vec2 pos, std::string_view text,
    const std::function<void(const Rect&, const Rect&)>& emit) const {
    if (m_chars.empty()) return;  // not loaded: nothing to draw
    f32 penX = pos.x;
    f32 baseline = pos.y + m_ascent;
    const f32 invW = 1.0f / static_cast<f32>(m_atlasWidth);
    const f32 invH = 1.0f / static_cast<f32>(m_atlasHeight);
    // Glyph bitmaps are rasterized at physical density; their pixel extents map
    // back to logical dest-rect size by invScale. UVs stay in atlas space.
    const f32 invScale = 1.0f / m_renderScale;

    for (usize i = 0; i < text.size();) {
        const int idx = static_cast<int>(NextCodepoint(text, i)) - kFirstChar;
        if (idx < 0 || idx >= kCharCount) {
            continue;
        }
        const BakedChar& bc = m_chars[static_cast<usize>(idx)];
        f32 x0 = penX + bc.xoff;
        f32 y0 = baseline + bc.yoff;
        f32 w = static_cast<f32>(bc.x1 - bc.x0) * invScale;
        f32 h = static_cast<f32>(bc.y1 - bc.y0) * invScale;

        Rect dst{x0, y0, w, h};
        Rect uv{bc.x0 * invW, bc.y0 * invH, (bc.x1 - bc.x0) * invW,
                (bc.y1 - bc.y0) * invH};
        emit(dst, uv);
        penX += bc.xadvance;
    }
}

}  // namespace Luma::Slate

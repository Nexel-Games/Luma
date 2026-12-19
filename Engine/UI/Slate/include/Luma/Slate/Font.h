#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "Luma/RHI/Renderer.h"
#include "Luma/Slate/Types.h"

namespace Luma::Slate {

// A baked bitmap font. Rasterizes an ASCII atlas from a TrueType file via
// stb_truetype and uploads it as an RGBA8 texture (white with glyph coverage in
// alpha) through the RHI.
class Font {
public:
    // Loads `ttfPath` at logical `pixelHeight`, uploading the atlas via
    // `renderer`. `renderScale` is the physical/logical pixel ratio (device
    // pixel ratio): the glyph atlas is rasterized at `pixelHeight * renderScale`
    // so it stays crisp on hi-DPI displays, while every reported metric
    // (Measure, LineHeight, Ascent) and emitted geometry (Layout) is in LOGICAL
    // units. The UI is laid out in logical points and the backend upscales the
    // whole draw by `renderScale`, so layout is DPI-independent and text sharp.
    bool LoadFromFile(Renderer& renderer, const std::string& ttfPath,
                      f32 pixelHeight, f32 renderScale = 1.0f);

    bool Valid() const { return m_atlas != 0; }
    TextureHandle Atlas() const { return m_atlas; }
    f32 PixelHeight() const { return m_pixelHeight; }
    f32 LineHeight() const { return m_lineHeight; }
    f32 Ascent() const { return m_ascent; }

    // Total advance width and line height of a single-line string.
    Vec2 Measure(std::string_view text) const;

    // Emits (destRect, uvRect) for each glyph starting at top-left `pos`.
    // `emit` receives pixel-space dest rects and 0..1 atlas UV rects.
    void Layout(Vec2 pos, std::string_view text,
                const std::function<void(const Rect&, const Rect&)>& emit) const;

private:
    TextureHandle m_atlas = 0;
    u32 m_atlasWidth = 0;
    u32 m_atlasHeight = 0;
    f32 m_pixelHeight = 0.0f;   // logical point size requested
    f32 m_renderScale = 1.0f;   // atlas density = m_pixelHeight * m_renderScale
    f32 m_lineHeight = 0.0f;    // logical
    f32 m_ascent = 0.0f;        // logical

    // stbtt_bakedchar for Latin-1 32..255 (ASCII plus symbols such as the
    // degree sign), stored as raw floats/shorts. Text is UTF-8; codepoints
    // outside the range are skipped.
    static constexpr int kFirstChar = 32;
    static constexpr int kCharCount = 224;
    struct BakedChar {
        u16 x0, y0, x1, y1;
        f32 xoff, yoff, xadvance;
    };
    std::vector<BakedChar> m_chars;
};

}  // namespace Luma::Slate

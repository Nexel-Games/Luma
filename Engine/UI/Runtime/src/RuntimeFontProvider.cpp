#include "Luma/UI/RuntimeFontProvider.h"

#include <cmath>
#include <fstream>
#include <unordered_map>
#include <vector>

#include "Luma/Core/Log.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace Luma::UI {
namespace {
constexpr int kFirstGlyph = 32;
constexpr int kGlyphCount = 95; // printable Basic Latin

struct BakedFont {
    TextureHandle texture = 0;
    u32 width = 0;
    u32 height = 0;
    f32 lineHeight = 0.0f;
    f32 ascent = 0.0f;
    std::vector<stbtt_bakedchar> glyphs;
};
}

struct RuntimeFontProvider::Impl {
    Renderer& renderer;
    PathResolver resolvePath;
    mutable std::unordered_map<std::string, BakedFont> atlases;
    mutable std::unordered_map<std::string, bool> failed;

    std::string Key(std::string_view asset, f32 size) const {
        return std::string(asset) + "@" + std::to_string(std::max(1, static_cast<int>(std::round(size))));
    }

    const BakedFont* Get(std::string_view asset, f32 requestedSize) const {
        const int pixelSize = std::max(1, static_cast<int>(std::round(requestedSize)));
        const std::string key = Key(asset, requestedSize);
        if (auto found = atlases.find(key); found != atlases.end()) return &found->second;
        if (failed.contains(key)) return nullptr;
        const std::filesystem::path path = resolvePath ? resolvePath(asset)
                                                       : std::filesystem::path(asset);
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) {
            LUMA_LOG_ERROR("UI", "UI font unavailable: {}", path.string());
            failed[key] = true;
            return nullptr;
        }
        const std::streamsize byteCount = file.tellg();
        if (byteCount <= 0) { failed[key] = true; return nullptr; }
        file.seekg(0);
        std::vector<u8> bytes(static_cast<usize>(byteCount));
        if (!file.read(reinterpret_cast<char*>(bytes.data()), byteCount)) {
            failed[key] = true;
            return nullptr;
        }

        BakedFont baked;
        baked.glyphs.resize(kGlyphCount);
        std::vector<u8> alpha;
        int result = 0;
        for (u32 side = 256; side <= 2048; side *= 2) {
            baked.width = baked.height = side;
            alpha.assign(static_cast<usize>(side) * side, 0);
            result = stbtt_BakeFontBitmap(bytes.data(), 0, static_cast<f32>(pixelSize), alpha.data(),
                static_cast<int>(side), static_cast<int>(side), kFirstGlyph, kGlyphCount,
                baked.glyphs.data());
            if (result > 0) break;
        }
        stbtt_fontinfo info{};
        if (result <= 0 || !stbtt_InitFont(&info, bytes.data(),
                                           stbtt_GetFontOffsetForIndex(bytes.data(), 0))) {
            LUMA_LOG_ERROR("UI", "UI font bake failed: {} @ {}px", path.string(), pixelSize);
            failed[key] = true;
            return nullptr;
        }
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        const f32 scale = stbtt_ScaleForPixelHeight(&info, static_cast<f32>(pixelSize));
        baked.ascent = ascent * scale;
        baked.lineHeight = (ascent - descent + lineGap) * scale;
        std::vector<u32> rgba(alpha.size());
        for (usize i = 0; i < alpha.size(); ++i)
            rgba[i] = 0x00FFFFFFu | (static_cast<u32>(alpha[i]) << 24);
        baked.texture = renderer.CreateTexture(baked.width, baked.height, rgba.data());
        if (baked.texture == 0) {
            LUMA_LOG_ERROR("UI", "UI font atlas upload failed: {}", path.string());
            failed[key] = true;
            return nullptr;
        }
        return &atlases.emplace(key, std::move(baked)).first->second;
    }
};

RuntimeFontProvider::RuntimeFontProvider(Renderer& renderer, PathResolver resolvePath)
    : m_impl(std::make_unique<Impl>(Impl{renderer, std::move(resolvePath)})) {}

RuntimeFontProvider::~RuntimeFontProvider() {
    for (const auto& [key, atlas] : m_impl->atlases) {
        LUMA_UNUSED(key);
        if (atlas.texture) m_impl->renderer.DestroyTexture(atlas.texture);
    }
}

GlyphMetrics RuntimeFontProvider::ResolveGlyph(std::string_view fontAsset, u32 codepoint,
                                               f32 pixelSize) const {
    const BakedFont* font = m_impl->Get(fontAsset, pixelSize);
    if (!font) return {};
    if (codepoint < kFirstGlyph || codepoint >= kFirstGlyph + kGlyphCount) return {};
    const stbtt_bakedchar& glyph = font->glyphs[codepoint - kFirstGlyph];
    const f32 inverseWidth = 1.0f / static_cast<f32>(font->width);
    const f32 inverseHeight = 1.0f / static_cast<f32>(font->height);
    return {font->texture,
            {glyph.x0 * inverseWidth, glyph.y0 * inverseHeight,
             (glyph.x1 - glyph.x0) * inverseWidth, (glyph.y1 - glyph.y0) * inverseHeight},
            static_cast<f32>(glyph.x1 - glyph.x0), static_cast<f32>(glyph.y1 - glyph.y0),
            glyph.xoff, font->ascent + glyph.yoff, glyph.xadvance, true};
}

f32 RuntimeFontProvider::LineHeight(std::string_view fontAsset, f32 pixelSize) const {
    const BakedFont* font = m_impl->Get(fontAsset, pixelSize);
    return font ? font->lineHeight : 0.0f;
}

usize RuntimeFontProvider::AtlasCount() const { return m_impl->atlases.size(); }

}  // namespace Luma::UI

#include "Luma/UI/Typography.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace Luma::UI {
namespace {

std::vector<u32> DecodeUtf8(std::string_view text) {
    std::vector<u32> out;
    for (usize i = 0; i < text.size();) {
        const u8 lead = static_cast<u8>(text[i]);
        u32 codepoint = 0;
        usize count = 0;
        if (lead < 0x80) { codepoint = lead; count = 1; }
        else if ((lead & 0xE0) == 0xC0) { codepoint = lead & 0x1F; count = 2; }
        else if ((lead & 0xF0) == 0xE0) { codepoint = lead & 0x0F; count = 3; }
        else if ((lead & 0xF8) == 0xF0) { codepoint = lead & 0x07; count = 4; }
        else { out.push_back(0xFFFD); ++i; continue; }
        if (i + count > text.size()) { out.push_back(0xFFFD); break; }
        bool valid = true;
        for (usize j = 1; j < count; ++j) {
            const u8 continuation = static_cast<u8>(text[i + j]);
            if ((continuation & 0xC0) != 0x80) { valid = false; break; }
            codepoint = (codepoint << 6) | (continuation & 0x3F);
        }
        out.push_back(valid ? codepoint : 0xFFFD);
        i += valid ? count : 1;
    }
    return out;
}

GlyphMetrics ResolveWithFallback(const FontProvider& fonts, const TextComponent& text,
                                 u32 codepoint, usize& missing) {
    GlyphMetrics glyph = fonts.ResolveGlyph(text.fontAsset, codepoint, text.fontSize);
    if (glyph.valid) return glyph;
    ++missing;
    glyph = fonts.ResolveGlyph(text.fontAsset, 0xFFFD, text.fontSize);
    if (!glyph.valid) glyph = fonts.ResolveGlyph(text.fontAsset, '?', text.fontSize);
    return glyph;
}

bool IsBreak(u32 codepoint) {
    return codepoint == ' ' || codepoint == '\t' || codepoint == '\n' || codepoint == '\r';
}

}  // namespace

const TextLayoutResult& TextLayouter::Layout(const TextComponent& text, const Rect& bounds,
                                             const FontProvider& fonts) {
    std::ostringstream keyStream;
    keyStream << static_cast<const void*>(&fonts) << '|' << text.fontAsset << '|' << text.fontSize
              << '|' << text.lineSpacing << '|' << static_cast<int>(text.wrap) << '|'
              << static_cast<int>(text.horizontalAlignment) << '|'
              << static_cast<int>(text.verticalAlignment) << '|' << bounds.x << '|' << bounds.y
              << '|' << bounds.width << '|' << bounds.height << '|' << text.content;
    const std::string key = keyStream.str();
    if (auto found = m_cache.find(key); found != m_cache.end()) {
        ++m_cacheHits;
        return found->second;
    }

    TextLayoutResult result;
    const std::vector<u32> codepoints = DecodeUtf8(text.content);
    const f32 lineHeight = std::max(0.0f, fonts.LineHeight(text.fontAsset, text.fontSize)) *
                           std::max(0.0f, text.lineSpacing);
    struct Line { usize begin = 0, end = 0; f32 width = 0.0f; };
    std::vector<Line> lines;
    f32 cursorX = 0.0f;
    usize lineBegin = 0;
    auto finishLine = [&] {
        lines.push_back({lineBegin, result.glyphs.size(), cursorX});
        result.width = std::max(result.width, cursorX);
        cursorX = 0.0f;
        lineBegin = result.glyphs.size();
    };

    for (usize i = 0; i < codepoints.size(); ++i) {
        const u32 codepoint = codepoints[i];
        if (codepoint == '\r') continue;
        if (codepoint == '\n') { finishLine(); continue; }

        if (text.wrap == TextWrapMode::Word && codepoint == ' ' && cursorX > 0.0f) {
            usize ignoredMissing = 0;
            const f32 spaceWidth = ResolveWithFallback(fonts, text, codepoint, ignoredMissing).advance;
            f32 nextWordWidth = 0.0f;
            for (usize j = i + 1; j < codepoints.size() && !IsBreak(codepoints[j]); ++j)
                nextWordWidth += ResolveWithFallback(fonts, text, codepoints[j], ignoredMissing).advance;
            if (cursorX + spaceWidth + nextWordWidth > bounds.width) {
                finishLine();
                continue;
            }
        }

        if (text.wrap == TextWrapMode::Word && cursorX > 0.0f && !IsBreak(codepoint) &&
            (i == 0 || IsBreak(codepoints[i - 1]))) {
            f32 wordWidth = 0.0f;
            usize ignoredMissing = 0;
            for (usize j = i; j < codepoints.size() && !IsBreak(codepoints[j]); ++j)
                wordWidth += ResolveWithFallback(fonts, text, codepoints[j], ignoredMissing).advance;
            if (cursorX + wordWidth > bounds.width) finishLine();
        }

        GlyphMetrics glyph = ResolveWithFallback(fonts, text, codepoint, result.missingGlyphs);
        if (!glyph.valid) continue;
        if (text.wrap == TextWrapMode::Character && cursorX > 0.0f &&
            cursorX + glyph.advance > bounds.width) finishLine();
        const f32 lineY = static_cast<f32>(lines.size()) * lineHeight;
        if (glyph.width > 0.0f && glyph.height > 0.0f)
            result.glyphs.push_back({glyph, codepoint, cursorX + glyph.bearingX,
                                     lineY + glyph.bearingY});
        cursorX += glyph.advance;
    }
    finishLine();
    result.lineCount = lines.size();
    result.height = lineHeight * static_cast<f32>(result.lineCount);

    f32 verticalOffset = 0.0f;
    if (text.verticalAlignment == VerticalTextAlignment::Center)
        verticalOffset = (bounds.height - result.height) * 0.5f;
    else if (text.verticalAlignment == VerticalTextAlignment::Bottom)
        verticalOffset = bounds.height - result.height;
    verticalOffset = std::max(0.0f, verticalOffset);

    for (const Line& line : lines) {
        f32 horizontalOffset = 0.0f;
        if (text.horizontalAlignment == HorizontalTextAlignment::Center)
            horizontalOffset = (bounds.width - line.width) * 0.5f;
        else if (text.horizontalAlignment == HorizontalTextAlignment::Right)
            horizontalOffset = bounds.width - line.width;
        horizontalOffset = std::max(0.0f, horizontalOffset);
        for (usize i = line.begin; i < line.end; ++i) {
            result.glyphs[i].x += bounds.x + horizontalOffset;
            result.glyphs[i].y += bounds.y + verticalOffset;
        }
    }
    return m_cache.emplace(key, std::move(result)).first->second;
}

}  // namespace Luma::UI

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Luma/UI/Typography.h"
#include "Luma/UI/RuntimeFontProvider.h"

using Catch::Approx;
using namespace Luma;
using namespace Luma::UI;

namespace {
class TestFontProvider final : public FontProvider {
public:
    GlyphMetrics ResolveGlyph(std::string_view, u32 codepoint, f32 pixelSize) const override {
        if (codepoint == 0x2603) return {}; // snowman deliberately missing
        return {codepoint == 0xFFFD ? TextureHandle{77} : TextureHandle{55},
                {0, 0, 0.1f, 0.1f}, pixelSize * 0.5f, pixelSize,
                0, 0, pixelSize * 0.5f, true};
    }
    f32 LineHeight(std::string_view, f32 pixelSize) const override { return pixelSize * 1.25f; }
};

class FontTextureRenderer final : public Renderer {
public:
    void OnResize(u32, u32) override {}
    void SetClearColor(const ClearColor&) override {}
    bool BeginFrame() override { return true; }
    void EndFrame() override {}
    void DrawUI(const UIDrawData&) override {}
    TextureHandle CreateTexture(u32 width, u32 height, const void* pixels) override {
        CHECK(width > 0);
        CHECK(height > 0);
        CHECK(pixels != nullptr);
        ++created;
        return 100 + created;
    }
    void DestroyTexture(TextureHandle texture) override {
        CHECK(texture != 0);
        ++destroyed;
    }
    void CaptureFrame(const std::string&) override {}
    void WaitIdle() override {}
    u32 created = 0;
    u32 destroyed = 0;
};
}

TEST_CASE("Typography decodes UTF-8 and substitutes missing glyphs", "[ui][typography]") {
    TestFontProvider fonts;
    TextLayouter layouter;
    TextComponent text;
    text.content = "A\xE2\x98\x83Z"; // A, snowman, Z
    text.fontSize = 16;
    const auto& result = layouter.Layout(text, {0, 0, 200, 50}, fonts);
    REQUIRE(result.glyphs.size() == 3);
    CHECK(result.glyphs[0].codepoint == 'A');
    CHECK(result.glyphs[1].codepoint == 0x2603);
    CHECK(result.glyphs[1].glyph.texture == 77);
    CHECK(result.missingGlyphs == 1);
}

TEST_CASE("Word wrapping and alignment produce bounded lines", "[ui][typography]") {
    TestFontProvider fonts;
    TextLayouter layouter;
    TextComponent text;
    text.content = "hello world";
    text.fontSize = 20; // ten pixel advance
    text.wrap = TextWrapMode::Word;
    text.horizontalAlignment = HorizontalTextAlignment::Center;
    text.verticalAlignment = VerticalTextAlignment::Center;
    const auto& result = layouter.Layout(text, {10, 20, 55, 100}, fonts);
    CHECK(result.lineCount == 2);
    CHECK(result.width == Approx(50));
    CHECK(result.height == Approx(50));
    REQUIRE(result.glyphs.size() == 10); // wrapping space is not rendered
    CHECK(result.glyphs[0].x == Approx(12.5f));
    CHECK(result.glyphs[0].y == Approx(45.0f));
    CHECK(result.glyphs[5].y == Approx(70.0f));
}

TEST_CASE("Character wrapping respects explicit newlines and line spacing", "[ui][typography]") {
    TestFontProvider fonts;
    TextLayouter layouter;
    TextComponent text;
    text.content = "abcd\nef";
    text.fontSize = 16; // eight pixel advance, twenty pixel line height
    text.lineSpacing = 1.5f;
    text.wrap = TextWrapMode::Character;
    const auto& result = layouter.Layout(text, {0, 0, 20, 200}, fonts);
    CHECK(result.lineCount == 3); // ab / cd / ef
    CHECK(result.height == Approx(90));
    REQUIRE(result.glyphs.size() == 6);
    CHECK(result.glyphs[2].y == Approx(30));
    CHECK(result.glyphs[4].y == Approx(60));
}

TEST_CASE("Unchanged text layout is cached", "[ui][typography][cache]") {
    TestFontProvider fonts;
    TextLayouter layouter;
    TextComponent text;
    text.content = "cached";
    const auto* first = &layouter.Layout(text, {0, 0, 200, 50}, fonts);
    const auto* second = &layouter.Layout(text, {0, 0, 200, 50}, fonts);
    CHECK(first == second);
    CHECK(layouter.CacheHits() == 1);
    text.content = "changed";
    layouter.Layout(text, {0, 0, 200, 50}, fonts);
    CHECK(layouter.CacheHits() == 1);
}

TEST_CASE("Runtime font provider bakes and owns a real font atlas", "[ui][typography][font]") {
    FontTextureRenderer renderer;
    {
        RuntimeFontProvider fonts(renderer);
        const std::string path = std::string(LUMA_SOURCE_DIR) +
            "/Open_Sans/static/OpenSans_Condensed-Regular.ttf";
        const GlyphMetrics a = fonts.ResolveGlyph(path, 'A', 24);
        REQUIRE(a.valid);
        CHECK(a.texture != 0);
        CHECK(a.width > 0);
        CHECK(a.height > 0);
        CHECK(a.advance > 0);
        CHECK(fonts.LineHeight(path, 24) > 0);
        CHECK(fonts.AtlasCount() == 1);
        CHECK(fonts.ResolveGlyph(path, 0x2603, 24).valid == false);
        CHECK(renderer.created == 1); // same font/size reuses the atlas
    }
    CHECK(renderer.destroyed == 1);
}

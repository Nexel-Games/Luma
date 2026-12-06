#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <vector>

#include "VulkanTestFixture.h"
#include "Luma/UI/RuntimeFontProvider.h"

// The Content Browser creates one UI texture per thumbnail; a folder of a few
// hundred imported assets must not run the UI descriptor pool dry.
TEST_CASE("The UI pass hands out hundreds of textures", "[rendering][vulkan][ui]") {
    VulkanTestFixture f;
    const std::uint32_t pixel = 0xFF8040FFu;
    std::vector<Luma::TextureHandle> handles;
    for (int i = 0; i < 400; ++i) {
        const Luma::TextureHandle handle = f.renderer->CreateTexture(1, 1, &pixel);
        REQUIRE(handle != 0);
        handles.push_back(handle);
    }
    for (Luma::TextureHandle handle : handles) f.renderer->DestroyTexture(handle);
    // Freed sets are reused.
    for (int i = 0; i < 50; ++i) REQUIRE(f.renderer->CreateTexture(1, 1, &pixel) != 0);
    REQUIRE(f.ValidationErrors().empty());
}

TEST_CASE("Runtime UI font atlas uploads through Vulkan", "[rendering][vulkan][ui][typography]") {
    VulkanTestFixture f;
    {
        Luma::UI::RuntimeFontProvider fonts(*f.renderer);
        const std::string path = std::string(LUMA_SOURCE_DIR) +
            "/Open_Sans/static/OpenSans_Condensed-Regular.ttf";
        const auto glyph = fonts.ResolveGlyph(path, 'L', 24.0f);
        REQUIRE(glyph.valid);
        REQUIRE(glyph.texture != 0);
        REQUIRE(fonts.LineHeight(path, 24.0f) > 0.0f);
        REQUIRE(fonts.AtlasCount() == 1);
    }
    REQUIRE(f.ValidationErrors().empty());
}

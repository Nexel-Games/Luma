#pragma once

#include <filesystem>
#include <functional>
#include <memory>

#include "Luma/UI/Typography.h"

namespace Luma::UI {

// On-demand runtime font atlas cache. It owns every GPU atlas it creates and
// releases them through Renderer on destruction. The resolver converts a Canvas
// font asset reference into a readable TTF/OTF path; without one, the reference
// is treated as a filesystem path.
class RuntimeFontProvider final : public FontProvider {
public:
    using PathResolver = std::function<std::filesystem::path(std::string_view)>;

    explicit RuntimeFontProvider(Renderer& renderer, PathResolver resolvePath = {});
    ~RuntimeFontProvider() override;
    RuntimeFontProvider(const RuntimeFontProvider&) = delete;
    RuntimeFontProvider& operator=(const RuntimeFontProvider&) = delete;

    GlyphMetrics ResolveGlyph(std::string_view fontAsset, u32 codepoint,
                              f32 pixelSize) const override;
    f32 LineHeight(std::string_view fontAsset, f32 pixelSize) const override;
    usize AtlasCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}  // namespace Luma::UI

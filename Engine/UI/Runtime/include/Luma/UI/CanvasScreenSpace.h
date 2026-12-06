#pragma once

#include "Luma/UI/CanvasRenderer.h"
#include "Luma/UI/LayoutEngine.h"

namespace Luma::UI {

// Parameters for laying out a screen-space Canvas so it fills a target viewport.
// referenceResolution and scalePolicy come from the Canvas authoring/component
// configuration; viewportSize is the pixel size of the region it fills (the full
// window for a standalone game, or the editor's game-view rect).
struct ScreenSpaceCanvasParams {
    Math::Vec2 viewportSize{};
    Math::Vec2 referenceResolution{1920.0f, 1080.0f};
    CanvasScalePolicy scalePolicy = CanvasScalePolicy::ScaleWithScreenSize;
    Insets safeArea{};  // physical pixels reserved from each viewport edge
};

// Lays out `instance` as a screen-space canvas filling `params.viewportSize` and
// builds its draw data. The LayoutEngine applies the scale policy (fit-to-screen
// vs. constant pixels), so the resulting geometry is already in viewport-local
// pixels, i.e. the range [0, viewportSize]. Composite it with
// DrawList::AppendSurface(origin, 1.0f), or submit it directly through
// Renderer::DrawUI when it fills the whole window.
//
// `layout` and `renderer` are caller-owned so their per-instance caches persist
// across frames (one pair per live canvas). The returned reference is owned by
// `renderer` and stays valid until its next Build call.
const UIDrawData& BuildScreenSpaceCanvas(LayoutEngine& layout, CanvasRenderer& renderer,
                                         CanvasInstance& instance,
                                         const ScreenSpaceCanvasParams& params,
                                         const CanvasRenderer::TextureResolver& resolveTexture = {},
                                         const FontProvider* fonts = nullptr);

}  // namespace Luma::UI

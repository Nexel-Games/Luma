#include "Luma/UI/CanvasScreenSpace.h"

namespace Luma::UI {

const UIDrawData& BuildScreenSpaceCanvas(LayoutEngine& layout, CanvasRenderer& renderer,
                                         CanvasInstance& instance,
                                         const ScreenSpaceCanvasParams& params,
                                         const CanvasRenderer::TextureResolver& resolveTexture,
                                         const FontProvider* fonts) {
    LayoutContext context{};
    context.viewportSize = params.viewportSize;
    context.referenceResolution = params.referenceResolution;
    context.safeArea = params.safeArea;
    context.scalePolicy = params.scalePolicy;
    layout.Update(instance.Elements(), context);
    return renderer.Build(instance, params.viewportSize.x, params.viewportSize.y,
                          resolveTexture, fonts);
}

}  // namespace Luma::UI

#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Luma/Math/Math.h"
#include "Luma/RHI/Renderer.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/UI/CanvasRenderer.h"

namespace Luma::UI {
class CanvasAsset;
class CanvasInstance;
class LayoutEngine;
}  // namespace Luma::UI

namespace Luma {

// Runtime UI scene system.
//
// Registered through SceneSystems(), it owns the live screen-space Canvas
// Instances for each active play session and drives their lifecycle:
//   OnPlayBegin - instantiate every screen-space CanvasComponent flagged
//                 instantiateOnStart from the play copy (never authoring data).
//   Update      - advance authored canvas animation.
//   OnPlayEnd   - release the session's instances.
//
// Rendering stays in the application/render layer: RenderScreenSpace() builds
// each live canvas for a target viewport and submits it through Renderer::DrawUI,
// using caller-supplied texture/font resolvers (the system has no renderer).
//
// World-space canvases are not handled here yet; the editor previews those
// directly in its viewport.
class CanvasSceneSystem final : public ISceneSystem {
public:
    // Resolves a CanvasComponent's virtual asset path to a loaded, immutable
    // Canvas Asset (shared across instances). Returns null when it cannot load.
    using AssetLoader =
        std::function<std::shared_ptr<const UI::CanvasAsset>(std::string_view virtualPath)>;

    explicit CanvasSceneSystem(AssetLoader loader);
    ~CanvasSceneSystem() override;

    std::string_view Id() const override { return "UI.Canvas"; }

    void OnPlayBegin(Scene& scene) override;
    void Update(Scene& scene, f64 dt) override;
    void OnPlayEnd(Scene& scene) override;

    // Number of live screen-space canvases for the scene's active session.
    usize ActiveCanvasCount(Scene& scene) const;

    // Builds every live screen-space canvas for `scene` (sorted by sortOrder,
    // back to front) at `viewportSize` pixels and submits it through
    // Renderer::DrawUI. Call between Renderer::BeginFrame and EndFrame. Returns
    // the number of canvases drawn. No-op (returns 0) without an active session.
    usize RenderScreenSpace(Scene& scene, Renderer& renderer, Math::Vec2 viewportSize,
                            const UI::CanvasRenderer::TextureResolver& resolveTexture,
                            const UI::FontProvider* fonts);

private:
    struct LiveCanvas {
        Entity entity;
        CanvasRenderMode renderMode = CanvasRenderMode::ScreenSpaceOverlay;
        CanvasScaleMode scaleMode = CanvasScaleMode::ScaleWithScreenSize;
        i32 sortOrder = 0;
        Math::Vec2 referenceResolution{1920.0f, 1080.0f};
        std::shared_ptr<const UI::CanvasAsset> asset;
        std::unique_ptr<UI::CanvasInstance> instance;
        std::unique_ptr<UI::LayoutEngine> layout;
        std::unique_ptr<UI::CanvasRenderer> renderer;
    };
    struct Session {
        std::vector<LiveCanvas> canvases;  // sorted by sortOrder
        f64 time = 0.0;
    };

    Session* FindSession(Scene& scene);

    AssetLoader m_loader;
    std::unordered_map<Scene*, Session> m_sessions;
};

// The UI canvas system currently driving `scene` (set between OnPlayBegin and
// OnPlayEnd), or null. Lets the render layer reach the live canvases without a
// global "current scene". Main-thread only.
CanvasSceneSystem* ActiveCanvasSystem(Scene& scene);

}  // namespace Luma

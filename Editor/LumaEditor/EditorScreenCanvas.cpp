#include "EditorScreen.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#include "Luma/Scene/Components.h"
#include "Luma/UI/CanvasScreenSpace.h"

namespace Luma {

void EditorScreen::DrawWorldSpaceCanvases(Slate::Context& ui, const Slate::Rect& viewport) {
    if (viewport.w <= 0.0f || viewport.h <= 0.0f) return;
    auto canvases = ActiveScene().Registry().view<const CanvasComponent, const TransformComponent>();
    const Math::Mat4 viewProjection = Math::PerspectiveForViewport(
        m_viewportPanel.Settings().fovYRadians, viewport.w, viewport.h, m_nearZ, m_farZ) * m_view;

    for (const Entity entity : canvases) {
        const auto& canvas = canvases.get<const CanvasComponent>(entity);
        if (canvas.renderMode != CanvasRenderMode::WorldSpace || !canvas.visibleOnStart ||
            canvas.asset.empty() || ActiveScene().Registry().all_of<EditorHiddenComponent>(entity))
            continue;
        std::string assetPath = canvas.asset;
        if (assetPath.ends_with(".lcanvas")) assetPath.resize(assetPath.size() - 8);
        const auto file = m_assetPaths.ToFile(assetPath, {"lcanvas"});
        if (!file) continue;

        std::error_code ec;
        const auto modified = std::filesystem::last_write_time(*file, ec);
        if (ec) continue;
        const std::string key = file->generic_string();
        auto& cached = m_viewportCanvases[key];
        if (!cached.instance || cached.modified != modified) {
            auto asset = std::make_shared<UI::CanvasAsset>();
            std::string error;
            if (!UI::CanvasSerializer::LoadFromFile(*asset, *file, &error)) {
                m_viewportCanvases.erase(key);
                continue;
            }
            auto instance = UI::CanvasInstance::Create(asset, &error);
            if (!instance) {
                m_viewportCanvases.erase(key);
                continue;
            }
            cached.modified = modified;
            cached.asset = std::move(asset);
            cached.instance = std::move(instance);
        }

        const Math::Vec2 resolution = cached.asset->referenceResolution;
        cached.layout.Update(cached.instance->Elements(), {resolution, resolution});
        const UIDrawData& surface = cached.renderer.Build(
            *cached.instance, resolution.x, resolution.y,
            [this](std::string_view path) { return CanvasPreviewTexture(path); },
            m_canvasFonts.get());

        const auto& transform = canvases.get<const TransformComponent>(entity);
        const Math::Mat4 canvasToClip = viewProjection * transform.Matrix();
        if (canvasToClip.m[15] <= 0.0001f) continue;
        const f32 pixelsPerUnit = std::max(1.0f, canvas.pixelsPerUnit);
        auto project = [&](Slate::Vec2 point) {
            const f32 x = (point.x - resolution.x * 0.5f) / pixelsPerUnit;
            const f32 y = -(point.y - resolution.y * 0.5f) / pixelsPerUnit;
            const f32 clipX = canvasToClip.m[0] * x + canvasToClip.m[4] * y + canvasToClip.m[12];
            const f32 clipY = canvasToClip.m[1] * x + canvasToClip.m[5] * y + canvasToClip.m[13];
            const f32 clipW = canvasToClip.m[3] * x + canvasToClip.m[7] * y + canvasToClip.m[15];
            const f32 inverseW = std::fabs(clipW) > 0.0001f ? 1.0f / clipW : 0.0f;
            return Slate::Vec2{viewport.x + (clipX * inverseW * 0.5f + 0.5f) * viewport.w,
                               viewport.y + (clipY * inverseW * 0.5f + 0.5f) * viewport.h};
        };
        ui.drawList().AppendSurfaceTransformed(surface, project, viewport);
    }
}

void EditorScreen::DrawScreenSpaceCanvases(Slate::Context& ui, const Slate::Rect& viewport) {
    // Screen-space (Overlay/Camera) canvases are the running game's HUD, so they
    // render only in the game view (Play), never in the scene/edit viewport.
    // World-space canvases are 3D-positioned and keep their edit-time preview.
    if (!m_runner.PlayScene()) return;
    if (viewport.w <= 0.0f || viewport.h <= 0.0f) return;
    auto& registry = ActiveScene().Registry();
    auto canvases = registry.view<const CanvasComponent>();

    // Overlay and Camera canvases both fill the game-view rect; collect the
    // visible ones and draw them back-to-front by sortOrder (ties keep scene
    // order, so authoring order is stable).
    struct Entry {
        Entity entity;
        const CanvasComponent* canvas;
    };
    std::vector<Entry> entries;
    for (const Entity entity : canvases) {
        const auto& canvas = canvases.get<const CanvasComponent>(entity);
        if ((canvas.renderMode != CanvasRenderMode::ScreenSpaceOverlay &&
             canvas.renderMode != CanvasRenderMode::ScreenSpaceCamera) ||
            !canvas.visibleOnStart || canvas.asset.empty() ||
            registry.all_of<EditorHiddenComponent>(entity))
            continue;
        entries.push_back({entity, &canvas});
    }
    std::stable_sort(entries.begin(), entries.end(),
                     [](const Entry& a, const Entry& b) {
                         return a.canvas->sortOrder < b.canvas->sortOrder;
                     });

    for (const Entry& entry : entries) {
        const CanvasComponent& canvas = *entry.canvas;
        std::string assetPath = canvas.asset;
        if (assetPath.ends_with(".lcanvas")) assetPath.resize(assetPath.size() - 8);
        const auto file = m_assetPaths.ToFile(assetPath, {"lcanvas"});
        if (!file) continue;

        std::error_code ec;
        const auto modified = std::filesystem::last_write_time(*file, ec);
        if (ec) continue;
        const std::string key = file->generic_string();
        auto& cached = m_viewportCanvases[key];
        if (!cached.instance || cached.modified != modified) {
            auto asset = std::make_shared<UI::CanvasAsset>();
            std::string error;
            if (!UI::CanvasSerializer::LoadFromFile(*asset, *file, &error)) {
                m_viewportCanvases.erase(key);
                continue;
            }
            auto instance = UI::CanvasInstance::Create(asset, &error);
            if (!instance) {
                m_viewportCanvases.erase(key);
                continue;
            }
            cached.modified = modified;
            cached.asset = std::move(asset);
            cached.instance = std::move(instance);
        }

        UI::ScreenSpaceCanvasParams params;
        params.viewportSize = {viewport.w, viewport.h};
        params.referenceResolution = cached.asset->referenceResolution;
        // ConstantPhysicalSize falls back to pixel scaling until DPI is plumbed.
        params.scalePolicy = canvas.scaleMode == CanvasScaleMode::ConstantPixelSize
                                 ? UI::CanvasScalePolicy::ConstantPixelSize
                                 : UI::CanvasScalePolicy::ScaleWithScreenSize;
        const UIDrawData& surface = UI::BuildScreenSpaceCanvas(
            cached.layout, cached.renderer, *cached.instance, params,
            [this](std::string_view path) { return CanvasPreviewTexture(path); },
            m_canvasFonts.get());
        ui.drawList().AppendSurface(surface, {viewport.x, viewport.y}, 1.0f);
    }
}

}  // namespace Luma

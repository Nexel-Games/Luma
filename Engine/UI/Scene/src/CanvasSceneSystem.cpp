#include "Luma/UI/Scene/CanvasSceneSystem.h"

#include <algorithm>
#include <string>

#include "Luma/UI/CanvasAsset.h"
#include "Luma/UI/CanvasInstance.h"
#include "Luma/UI/CanvasScreenSpace.h"
#include "Luma/UI/LayoutEngine.h"

namespace Luma {
namespace {

// Main-thread registry of the system currently driving each play scene.
std::unordered_map<Scene*, CanvasSceneSystem*>& ActiveRegistry() {
    static std::unordered_map<Scene*, CanvasSceneSystem*> registry;
    return registry;
}

UI::CanvasScalePolicy ToScalePolicy(CanvasScaleMode mode) {
    // ConstantPhysicalSize falls back to pixel scaling until DPI is plumbed.
    return mode == CanvasScaleMode::ScaleWithScreenSize ? UI::CanvasScalePolicy::ScaleWithScreenSize
                                                        : UI::CanvasScalePolicy::ConstantPixelSize;
}

bool IsScreenSpace(CanvasRenderMode mode) {
    return mode == CanvasRenderMode::ScreenSpaceOverlay ||
           mode == CanvasRenderMode::ScreenSpaceCamera;
}

}  // namespace

CanvasSceneSystem::CanvasSceneSystem(AssetLoader loader) : m_loader(std::move(loader)) {}
CanvasSceneSystem::~CanvasSceneSystem() = default;

CanvasSceneSystem::Session* CanvasSceneSystem::FindSession(Scene& scene) {
    auto it = m_sessions.find(&scene);
    return it == m_sessions.end() ? nullptr : &it->second;
}

void CanvasSceneSystem::OnPlayBegin(Scene& scene) {
    Session session;
    auto view = scene.Registry().view<const CanvasComponent>();
    for (const Entity entity : view) {
        const CanvasComponent& canvas = view.get<const CanvasComponent>(entity);
        if (!IsScreenSpace(canvas.renderMode) || !canvas.instantiateOnStart ||
            canvas.asset.empty() || !m_loader)
            continue;
        auto asset = m_loader(canvas.asset);
        if (!asset) continue;
        auto instance = UI::CanvasInstance::Create(asset);
        if (!instance) continue;
        instance->SetVisible(canvas.visibleOnStart);

        LiveCanvas live;
        live.entity = entity;
        live.renderMode = canvas.renderMode;
        live.scaleMode = canvas.scaleMode;
        live.sortOrder = canvas.sortOrder;
        live.referenceResolution = asset->referenceResolution;
        live.asset = std::move(asset);
        live.instance = std::move(instance);
        live.layout = std::make_unique<UI::LayoutEngine>();
        live.renderer = std::make_unique<UI::CanvasRenderer>();
        session.canvases.push_back(std::move(live));
    }
    std::stable_sort(session.canvases.begin(), session.canvases.end(),
                     [](const LiveCanvas& a, const LiveCanvas& b) {
                         return a.sortOrder < b.sortOrder;
                     });
    m_sessions[&scene] = std::move(session);
    ActiveRegistry()[&scene] = this;
}

void CanvasSceneSystem::Update(Scene& scene, f64 dt) {
    Session* session = FindSession(scene);
    if (!session) return;
    session->time += dt;
    const f32 time = static_cast<f32>(session->time);
    for (LiveCanvas& live : session->canvases) {
        if (live.instance->IsEnabled() && live.instance->IsVisible())
            live.instance->SampleAnimation(time);
    }
}

void CanvasSceneSystem::OnPlayEnd(Scene& scene) {
    m_sessions.erase(&scene);
    auto& active = ActiveRegistry();
    if (auto it = active.find(&scene); it != active.end() && it->second == this)
        active.erase(it);
}

usize CanvasSceneSystem::ActiveCanvasCount(Scene& scene) const {
    auto it = m_sessions.find(&scene);
    return it == m_sessions.end() ? 0 : it->second.canvases.size();
}

usize CanvasSceneSystem::RenderScreenSpace(Scene& scene, Renderer& renderer,
                                           Math::Vec2 viewportSize,
                                           const UI::CanvasRenderer::TextureResolver& resolveTexture,
                                           const UI::FontProvider* fonts) {
    Session* session = FindSession(scene);
    if (!session || viewportSize.x <= 0.0f || viewportSize.y <= 0.0f) return 0;
    usize drawn = 0;
    for (LiveCanvas& live : session->canvases) {
        if (!live.instance->IsVisible() || !live.instance->IsEnabled()) continue;
        UI::ScreenSpaceCanvasParams params;
        params.viewportSize = viewportSize;
        params.referenceResolution = live.referenceResolution;
        params.scalePolicy = ToScalePolicy(live.scaleMode);
        const UIDrawData& surface = UI::BuildScreenSpaceCanvas(
            *live.layout, *live.renderer, *live.instance, params, resolveTexture, fonts);
        renderer.DrawUI(surface);
        ++drawn;
    }
    return drawn;
}

CanvasSceneSystem* ActiveCanvasSystem(Scene& scene) {
    auto& active = ActiveRegistry();
    auto it = active.find(&scene);
    return it == active.end() ? nullptr : it->second;
}

}  // namespace Luma

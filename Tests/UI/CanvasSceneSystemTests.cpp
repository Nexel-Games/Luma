#include <catch2/catch_test_macros.hpp>

#include <memory>

#include "Luma/RHI/Renderer.h"
#include "Luma/Scene/Components.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"
#include "Luma/UI/CanvasAsset.h"
#include "Luma/UI/Scene/CanvasSceneRegistration.h"
#include "Luma/UI/Scene/CanvasSceneSystem.h"

using namespace Luma;
using namespace Luma::UI;

namespace {

// A minimal HUD asset with one full-stretch rectangle, built in memory so the
// loader needs no files on disk.
std::shared_ptr<const CanvasAsset> MakeHud() {
    CanvasAsset asset = CanvasAsset::CreateDefault("Hud");
    CanvasElementDefinition rect;
    rect.id = {asset.assetId.high, 10};
    rect.parent = asset.rootId;
    rect.type = "Container";
    rect.name = "Panel";
    rect.rectTransform.anchorMin = {0.0f, 0.0f};
    rect.rectTransform.anchorMax = {1.0f, 1.0f};
    rect.visual.type = VisualType::Rectangle;
    rect.visual.color = {20, 20, 20, 200};
    asset.elements.push_back(rect);
    return std::make_shared<const CanvasAsset>(std::move(asset));
}

CanvasSceneSystem::AssetLoader HudLoader() {
    return [](std::string_view) { return MakeHud(); };
}

Entity AddCanvas(Scene& scene, const char* name, CanvasRenderMode mode, i32 sortOrder,
                 bool instantiateOnStart = true, const char* asset = "/UI/Hud") {
    const Entity entity = scene.CreateEntity(name);
    CanvasComponent canvas;
    canvas.renderMode = mode;
    canvas.sortOrder = sortOrder;
    canvas.instantiateOnStart = instantiateOnStart;
    canvas.visibleOnStart = true;
    canvas.asset = asset;
    scene.Registry().emplace<CanvasComponent>(entity, canvas);
    return entity;
}

// Counts DrawUI submissions and remembers the last display size.
class CountingRenderer final : public Renderer {
public:
    void OnResize(u32, u32) override {}
    void SetClearColor(const ClearColor&) override {}
    bool BeginFrame() override { return true; }
    void EndFrame() override {}
    void DrawUI(const UIDrawData& data) override {
        ++drawCalls;
        lastWidth = data.displayWidth;
        lastHeight = data.displayHeight;
    }
    TextureHandle CreateTexture(u32, u32, const void*) override { return 1; }
    void DestroyTexture(TextureHandle) override {}
    void CaptureFrame(const std::string&) override {}
    void WaitIdle() override {}

    int drawCalls = 0;
    f32 lastWidth = 0.0f;
    f32 lastHeight = 0.0f;
};

}  // namespace

TEST_CASE("Canvas system instantiates only screen-space, instantiate-on-start canvases",
          "[ui][canvas][scene]") {
    Scene scene;
    AddCanvas(scene, "Overlay", CanvasRenderMode::ScreenSpaceOverlay, /*sort=*/5);
    AddCanvas(scene, "Camera", CanvasRenderMode::ScreenSpaceCamera, /*sort=*/1);
    AddCanvas(scene, "World", CanvasRenderMode::WorldSpace, /*sort=*/0);           // excluded: world-space
    AddCanvas(scene, "Deferred", CanvasRenderMode::ScreenSpaceOverlay, 2, false);  // excluded: not on start
    AddCanvas(scene, "NoAsset", CanvasRenderMode::ScreenSpaceOverlay, 3, true, ""); // excluded: no asset

    CanvasSceneSystem system(HudLoader());
    REQUIRE(ActiveCanvasSystem(scene) == nullptr);

    system.OnPlayBegin(scene);
    CHECK(ActiveCanvasSystem(scene) == &system);
    CHECK(system.ActiveCanvasCount(scene) == 2);

    system.OnPlayEnd(scene);
    CHECK(ActiveCanvasSystem(scene) == nullptr);
    CHECK(system.ActiveCanvasCount(scene) == 0);
}

TEST_CASE("Canvas system submits one draw per live screen canvas sized to the viewport",
          "[ui][canvas][scene]") {
    Scene scene;
    AddCanvas(scene, "Overlay", CanvasRenderMode::ScreenSpaceOverlay, 5);
    AddCanvas(scene, "Camera", CanvasRenderMode::ScreenSpaceCamera, 1);

    CanvasSceneSystem system(HudLoader());
    system.OnPlayBegin(scene);

    CountingRenderer renderer;
    const usize drawn = system.RenderScreenSpace(scene, renderer, {1280.0f, 720.0f}, {}, nullptr);
    CHECK(drawn == 2);
    CHECK(renderer.drawCalls == 2);
    CHECK(renderer.lastWidth == 1280.0f);
    CHECK(renderer.lastHeight == 720.0f);

    system.OnPlayEnd(scene);
}

TEST_CASE("Canvas system drives the full play lifecycle through SceneRunner",
          "[ui][canvas][scene]") {
    Scene scene;
    AddCanvas(scene, "Hud", CanvasRenderMode::ScreenSpaceOverlay, 0);

    SceneSystemRegistry systems;
    RegistrationToken token = RegisterCanvasSystem(systems, HudLoader());
    REQUIRE(systems.Contains("UI.Canvas"));

    SceneRunner runner(systems);
    REQUIRE(runner.Begin(scene));
    Scene* play = runner.PlayScene();
    REQUIRE(play != nullptr);

    CanvasSceneSystem* ui = ActiveCanvasSystem(*play);
    REQUIRE(ui != nullptr);
    CHECK(ui->ActiveCanvasCount(*play) == 1);

    CountingRenderer renderer;
    CHECK(ui->RenderScreenSpace(*play, renderer, {800.0f, 600.0f}, {}, nullptr) == 1);
}

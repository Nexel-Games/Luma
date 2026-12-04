#pragma once

#include <unordered_map>

#include "Luma/LumeX/Runtime/LumeXService.h"
#include "Luma/Scene/Scene.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma::LumeX {

class LumeXSceneSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.LumeX"; }

    void OnPlayBegin(Scene& scene) override;
    void OnPlayEnd(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void Update(Scene& scene, f64 seconds) override;

    // Steps LumeX preview instances in Editor Authoring mode.
    void StepAuthoring(Scene& scene, f64 dt);
    void CollectRenderSprites(const Scene& scene, std::vector<RenderParticleSprite>& outSprites) const;
    static void CollectActiveSceneSprites(const Scene& scene,
                                          std::vector<RenderParticleSprite>& outSprites);

    LumeXService* ServiceFor(const Scene& scene);

private:
    std::unordered_map<const Scene*, LumeXService> m_services;
};

LumeXSceneSystem* ActiveLumeXSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterLumeXSystem(SceneSystemRegistry& registry);

}  // namespace Luma::LumeX

#pragma once

#include <unordered_map>

#include "Luma/Fluid/Ocean/FluidOceanService.h"
#include "Luma/Fluid/Runtime/FluidSimulationService.h"
#include "Luma/Scene/SceneSystems.h"

namespace Luma::Fluid {
class FluidSceneSystem final : public ISceneSystem {
public:
    std::string_view Id() const override { return "Engine.Fluid"; }
    void OnPlayBegin(Scene& scene) override;
    void OnPlayEnd(Scene& scene) override;
    void FixedUpdate(Scene& scene, f64 seconds) override;
    void Update(Scene&, f64) override {}
    void StepAuthoring(Scene& scene, f64 seconds);
    void SetComputeEnabled(Scene& scene, bool enabled);
    void CollectRenderParticles(const Scene& scene, std::vector<FluidRenderParticle>& out) const;
    void CollectDomainSnapshots(const Scene& scene, std::vector<FluidDomainSnapshot>& out) const;
    // The scene's ocean runtime (clock, spectrum, surface), or null.
    const FluidOceanService* Ocean(const Scene& scene) const;
    // The scene's water runtime (ocean + shallow-water regions), or null
    // before its first tick. Mutable for the renderer's read-back.
    FluidOceanService* Water(const Scene& scene);
private:
    std::unordered_map<const Scene*, FluidSimulationService> m_services;
    std::unordered_map<const Scene*, FluidOceanService> m_oceans;
};
FluidSceneSystem* ActiveFluidSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterFluidSystem(SceneSystemRegistry& registry);
}  // namespace Luma::Fluid

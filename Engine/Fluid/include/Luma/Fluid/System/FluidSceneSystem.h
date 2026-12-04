#pragma once

#include <unordered_map>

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
private:
    std::unordered_map<const Scene*, FluidSimulationService> m_services;
};
FluidSceneSystem* ActiveFluidSystem(Scene& scene);
[[nodiscard]] RegistrationToken RegisterFluidSystem(SceneSystemRegistry& registry);
}  // namespace Luma::Fluid

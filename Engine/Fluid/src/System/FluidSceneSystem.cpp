#include "Luma/Fluid/System/FluidSceneSystem.h"

namespace Luma::Fluid {
namespace { std::unordered_map<const Scene*, FluidSceneSystem*>& ActiveMap() { static std::unordered_map<const Scene*, FluidSceneSystem*> map; return map; } }
FluidSceneSystem* ActiveFluidSystem(Scene& scene) { auto it = ActiveMap().find(&scene); return it == ActiveMap().end() ? nullptr : it->second; }
RegistrationToken RegisterFluidSystem(SceneSystemRegistry& registry) { return registry.Register(std::make_unique<FluidSceneSystem>(), -5); }
void FluidSceneSystem::OnPlayBegin(Scene& scene) { ActiveMap()[&scene] = this; m_services[&scene].Synchronize(scene); }
void FluidSceneSystem::OnPlayEnd(Scene& scene) { m_services.erase(&scene); ActiveMap().erase(&scene); }
void FluidSceneSystem::FixedUpdate(Scene& scene, f64 seconds) { m_services[&scene].Tick(scene, static_cast<f32>(seconds)); }
void FluidSceneSystem::StepAuthoring(Scene& scene, f64 seconds) { m_services[&scene].Tick(scene, static_cast<f32>(seconds)); }
void FluidSceneSystem::SetComputeEnabled(Scene& scene, bool enabled) { m_services[&scene].SetComputeEnabled(enabled); }
void FluidSceneSystem::CollectRenderParticles(const Scene& scene, std::vector<FluidRenderParticle>& out) const { auto it = m_services.find(&scene); if (it != m_services.end()) it->second.CollectRenderParticles(scene, out); }
void FluidSceneSystem::CollectDomainSnapshots(const Scene& scene, std::vector<FluidDomainSnapshot>& out) const { auto it = m_services.find(&scene); if (it != m_services.end()) it->second.CollectDomainSnapshots(scene, out); }
}  // namespace Luma::Fluid

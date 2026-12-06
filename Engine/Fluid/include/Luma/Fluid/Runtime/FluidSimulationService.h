#pragma once

#include <unordered_map>
#include <vector>

#include "Luma/Fluid/FluidDomain.h"
#include "Luma/Fluid/IFluidSolver.h"
#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Scene/Scene.h"

namespace Luma::Fluid {

struct FluidRenderParticle {
    Math::Vec3 position;
    Math::Vec3 color;
    f32 radius = 0.05f;
};

struct FluidDomainSnapshot {
    const Math::Vec3* initialPositions = nullptr;
    u32 count = 0;
    u32 capacity = 0;
    u64 identity = 0;
    Math::Vec3 boundsMin{};
    Math::Vec3 boundsMax{};
    Math::Vec3 color{};
    std::string surfaceMaterial;
    f32 radius = 0.07f;
    f32 spacing = 0.14f;
    f32 smoothingRadius = 0.28f;
    f32 mass = 1.0f;
    f32 restDensity = 1000.0f;
    u32 iterations = 4;
    f32 fixedStep = 1.0f / 60.0f;
};

class FluidSimulationService {
public:
    void Synchronize(Scene& scene);
    void Tick(Scene& scene, f32 elapsedSeconds);
    void SetComputeEnabled(bool enabled) { m_computeEnabled = enabled; }
    void CollectRenderParticles(const Scene& scene, std::vector<FluidRenderParticle>& out) const;
    void CollectDomainSnapshots(const Scene& scene, std::vector<FluidDomainSnapshot>& out) const;
    void Reset();

private:
    struct RuntimeDomain {
        FluidDomain domain;
        FluidDomainComponent settings{};
        Math::Vec3 origin{};
        u64 identity = 0;
        f32 accumulatedSeconds = 0.0f;
        f32 emissionDebt = 0.0f;
    };
    void CreateDomain(Scene& scene, Entity entity, const Math::Vec3& position);
    void FillInitialLattice(RuntimeDomain& runtime, const Math::Vec3& origin,
                            const Math::Vec3& halfExtents);
    std::unordered_map<u32, RuntimeDomain> m_domains;
    bool m_computeEnabled = false;
};

}  // namespace Luma::Fluid

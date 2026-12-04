#include "Luma/Fluid/Runtime/FluidSimulationService.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <unordered_set>

#include "Luma/Fluid/Components/FluidComponents.h"
#include "Luma/Fluid/Solvers/CPUReferenceSolver.h"
#include "Luma/Scene/Components.h"

namespace Luma::Fluid {
namespace {
std::atomic<u64> nextDomainIdentity{1};
bool SameVec(Math::Vec3 a, Math::Vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool SameSettings(const FluidDomainComponent& a, const FluidDomainComponent& b) {
    return a.enabled == b.enabled && a.maxParticles == b.maxParticles &&
        SameVec(a.boundsHalfExtents, b.boundsHalfExtents) &&
        a.particleSpacing == b.particleSpacing && a.smoothingRadius == b.smoothingRadius &&
        a.particleRadius == b.particleRadius &&
        SameVec(a.initialFillHalfExtents, b.initialFillHalfExtents) &&
        a.initializeFilled == b.initializeFilled && a.visible == b.visible &&
        SameVec(a.debugColor, b.debugColor) && a.surfaceMaterial == b.surfaceMaterial;
}
}

void FluidSimulationService::CreateDomain(Scene& scene, Entity entity, const Math::Vec3& position) {
    auto* component = scene.Registry().try_get<FluidDomainComponent>(entity);
    if (!component || !component->enabled) return;
    component->maxParticles = std::clamp(component->maxParticles, 1024u, 16384u);
    RuntimeDomain runtime;
    runtime.origin = position;
    runtime.identity = nextDomainIdentity.fetch_add(1, std::memory_order_relaxed);
    FluidSimulationConfig config;
    config.maxParticles = component->maxParticles;
    config.particleSpacing = component->particleSpacing;
    config.smoothingRadius = component->smoothingRadius;
    config.particleRadius = component->particleRadius;
    config.Sanitize();
    component->particleSpacing = config.particleSpacing;
    component->smoothingRadius = config.smoothingRadius;
    component->particleRadius = config.particleRadius;
    runtime.settings = *component;
    runtime.domain.config = config;
    runtime.domain.bounds.center = position;
    runtime.domain.bounds.halfExtents = component->boundsHalfExtents;
    runtime.domain.material.baseColor = component->debugColor;
    runtime.domain.pool.Reset(config.maxParticles);
    runtime.domain.solver = std::make_unique<CPUReferenceSolver>();
    if (!runtime.domain.solver->Initialize(config, runtime.domain.material)) return;
    if (component->initializeFilled) FillInitialLattice(runtime, position, component->initialFillHalfExtents);
    component->activeParticles = runtime.domain.pool.activeCount;
    m_domains.emplace(static_cast<u32>(entity), std::move(runtime));
}

void FluidSimulationService::FillInitialLattice(RuntimeDomain& runtime, const Math::Vec3& origin,
                                                const Math::Vec3& halfExtents) {
    FluidDomain& domain = runtime.domain;
    const f32 spacing = domain.config.particleSpacing;
    const f32 mass = domain.config.EffectiveMass();
    const i32 nx = std::max(1, static_cast<i32>(std::floor(halfExtents.x * 2.0f / spacing)));
    const i32 ny = std::max(1, static_cast<i32>(std::floor(halfExtents.y * 2.0f / spacing)));
    const i32 nz = std::max(1, static_cast<i32>(std::floor(halfExtents.z * 2.0f / spacing)));
    const Math::Vec3 start = origin - Math::Vec3{halfExtents.x, halfExtents.y, halfExtents.z} +
                             Math::Vec3{spacing, spacing, spacing} * 0.5f;
    for (i32 z = 0; z < nz && domain.pool.activeCount < domain.pool.capacity; ++z)
        for (i32 y = 0; y < ny && domain.pool.activeCount < domain.pool.capacity; ++y)
            for (i32 x = 0; x < nx && domain.pool.activeCount < domain.pool.capacity; ++x)
                domain.pool.Add(start + Math::Vec3{static_cast<f32>(x) * spacing, static_cast<f32>(y) * spacing,
                                                     static_cast<f32>(z) * spacing}, {}, mass, 0, 0, domain.nextId++);
}

void FluidSimulationService::Synchronize(Scene& scene) {
    std::unordered_set<u32> alive;
    auto view = scene.Registry().view<FluidDomainComponent, TransformComponent>();
    for (Entity entity : view) {
        alive.insert(static_cast<u32>(entity));
        const auto& settings = view.get<FluidDomainComponent>(entity);
        const Math::Vec3 position = view.get<TransformComponent>(entity).position;
        auto it = m_domains.find(static_cast<u32>(entity));
        if (it != m_domains.end() &&
            (!SameSettings(it->second.settings, settings) || !SameVec(it->second.origin, position))) {
            m_domains.erase(it);
            it = m_domains.end();
        }
        if (it == m_domains.end()) CreateDomain(scene, entity, position);
    }
    std::erase_if(m_domains, [&alive](const auto& item) { return !alive.contains(item.first); });
}

void FluidSimulationService::Tick(Scene& scene, f32 elapsedSeconds) {
    Synchronize(scene);
    const f32 dt = std::clamp(elapsedSeconds, 0.0f, 0.1f);
    FluidComputeContext context{};
    context.allowCompute = false; // CPU reference is the explicit no-device fallback.
    for (auto& [entityId, runtime] : m_domains) {
        auto entity = static_cast<Entity>(entityId);
        auto* component = scene.Registry().try_get<FluidDomainComponent>(entity);
        if (!component || !component->enabled || !runtime.domain.solver) continue;
        if (m_computeEnabled) {
            component->activeParticles = runtime.domain.pool.activeCount;
            continue;
        }
        runtime.accumulatedSeconds = std::min(runtime.accumulatedSeconds + dt, 0.25f);
        const f32 step = runtime.domain.config.fixedTimeStep / runtime.domain.config.substeps;
        u32 count = 0;
        while (runtime.accumulatedSeconds >= step && count++ < 8) {
            runtime.domain.solver->ScheduleSubstep(runtime.domain, context, step);
            runtime.accumulatedSeconds -= step;
        }
        component->activeParticles = runtime.domain.pool.activeCount;
    }
}

void FluidSimulationService::CollectRenderParticles(const Scene& scene, std::vector<FluidRenderParticle>& out) const {
    for (const auto& [entityId, runtime] : m_domains) {
        const auto entity = static_cast<Entity>(entityId);
        const auto* component = scene.Registry().try_get<FluidDomainComponent>(entity);
        if (!component || !component->enabled || !component->visible) continue;
        const Math::Vec3 color = component->debugColor;
        for (u32 i = 0; i < runtime.domain.pool.activeCount; ++i) {
            if (!(runtime.domain.pool.flags[i] & FluidParticlePool::kFlagActive)) continue;
            out.push_back({runtime.domain.pool.position[i], color, component->particleRadius});
        }
    }
}

void FluidSimulationService::CollectDomainSnapshots(const Scene& scene, std::vector<FluidDomainSnapshot>& out) const {
    for (const auto& [entityId, runtime] : m_domains) {
        const auto entity = static_cast<Entity>(entityId);
        const auto* component = scene.Registry().try_get<FluidDomainComponent>(entity);
        if (!component || !component->enabled || !component->visible) continue;
        const FluidDomain& domain = runtime.domain;
        out.push_back({domain.pool.position.data(), domain.pool.activeCount, domain.pool.capacity,
                       runtime.identity,
                       domain.bounds.Min(), domain.bounds.Max(),
                       component->debugColor, component->surfaceMaterial, component->particleRadius,
                       domain.config.particleSpacing, domain.config.smoothingRadius,
                       domain.config.EffectiveMass(),
                       static_cast<const CPUReferenceSolver*>(domain.solver.get())->RestDensitySolved(),
                       domain.config.solverIterations, domain.config.fixedTimeStep});
    }
}

void FluidSimulationService::Reset() { m_domains.clear(); }
}  // namespace Luma::Fluid

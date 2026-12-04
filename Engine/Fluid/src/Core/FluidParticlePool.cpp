#include "Luma/Fluid/FluidParticlePool.h"

#include <utility>

namespace Luma::Fluid {

void FluidParticlePool::Reset(u32 cap) {
    capacity = cap;
    activeCount = 0;
    position.assign(cap, Math::Vec3{0.0f, 0.0f, 0.0f});
    prevPosition = position;
    predictedPosition = position;
    velocity.assign(cap, Math::Vec3{0.0f, 0.0f, 0.0f});
    density.assign(cap, 0.0f);
    lambda.assign(cap, 0.0f);
    invMass.assign(cap, 0.0f);
    id.assign(cap, 0u);
    materialId.assign(cap, 0u);
    domainId.assign(cap, 0u);
    flags.assign(cap, 0u);
    age.assign(cap, 0.0f);
    vorticity.assign(cap, 0.0f);
}

void FluidParticlePool::ClearParticles() {
    activeCount = 0;
}

i32 FluidParticlePool::Add(Math::Vec3 pos, Math::Vec3 vel, f32 mass, u16 matId, u16 domId,
                           u32 idValue) {
    if (activeCount >= capacity) return -1;
    const u32 i = activeCount;
    position[i] = pos;
    prevPosition[i] = pos;
    predictedPosition[i] = pos;
    velocity[i] = vel;
    density[i] = 0.0f;
    lambda[i] = 0.0f;
    invMass[i] = mass > 0.0f ? 1.0f / mass : 0.0f;
    id[i] = idValue;
    materialId[i] = matId;
    domainId[i] = domId;
    flags[i] = kFlagActive;
    age[i] = 0.0f;
    vorticity[i] = 0.0f;
    ++activeCount;
    return static_cast<i32>(i);
}

void FluidParticlePool::SwapErase(u32 index) {
    if (index >= activeCount) return;
    const u32 last = activeCount - 1;
    if (index != last) {
        position[index] = position[last];
        prevPosition[index] = prevPosition[last];
        predictedPosition[index] = predictedPosition[last];
        velocity[index] = velocity[last];
        density[index] = density[last];
        lambda[index] = lambda[last];
        invMass[index] = invMass[last];
        id[index] = id[last];
        materialId[index] = materialId[last];
        domainId[index] = domainId[last];
        flags[index] = flags[last];
        age[index] = age[last];
        vorticity[index] = vorticity[last];
    }
    --activeCount;
}

}  // namespace Luma::Fluid
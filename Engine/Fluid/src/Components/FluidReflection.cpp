#include "Luma/Fluid/Components/FluidReflection.h"
#include "Luma/Scene/ComponentReflection.h"

namespace Luma {
template <> const TypeInfo<Fluid::FluidDomainComponent>& GetTypeInfo<Fluid::FluidDomainComponent>() {
    static const TypeInfo<Fluid::FluidDomainComponent> info = [] { TypeBuilder<Fluid::FluidDomainComponent> b("FluidDomain");
        b.Property("enabled", &Fluid::FluidDomainComponent::enabled).Category("Simulation");
        b.Property("maxParticles", &Fluid::FluidDomainComponent::maxParticles).Category("Simulation").Range(1024, 16384);
        b.Property("boundsHalfExtents", &Fluid::FluidDomainComponent::boundsHalfExtents).Category("Bounds");
        b.Property("particleSpacing", &Fluid::FluidDomainComponent::particleSpacing).Category("Particles").Range(0.02, 1.0).Tooltip("Distance between initial particles; changing it resets the domain.");
        b.Property("smoothingRadius", &Fluid::FluidDomainComponent::smoothingRadius).Category("Particles").Range(0.02, 2.0).Tooltip("Neighbor radius for the fluid solver; changing it resets the domain.");
        b.Property("particleRadius", &Fluid::FluidDomainComponent::particleRadius).Category("Rendering").Range(0.01, 1.0).Tooltip("Rendered particle radius and collision radius; changing it resets the domain.");
        b.Property("initialFillHalfExtents", &Fluid::FluidDomainComponent::initialFillHalfExtents).Category("Initial State");
        b.Property("initializeFilled", &Fluid::FluidDomainComponent::initializeFilled).Category("Initial State");
        b.Property("visible", &Fluid::FluidDomainComponent::visible).Category("Rendering");
        b.Property("debugColor", &Fluid::FluidDomainComponent::debugColor).Category("Rendering").Color();
        b.Property("surfaceMaterial", &Fluid::FluidDomainComponent::surfaceMaterial).Category("Rendering").DisplayName("Water Material").Tooltip("Material graph asset used for fluid water optics.");
        b.Property("activeParticles", &Fluid::FluidDomainComponent::activeParticles).Category("Debugging").ReadOnly(); return b.Build(); }(); return info;
}
template <> const TypeInfo<Fluid::FluidEmitterComponent>& GetTypeInfo<Fluid::FluidEmitterComponent>() {
    static const TypeInfo<Fluid::FluidEmitterComponent> info = [] { TypeBuilder<Fluid::FluidEmitterComponent> b("FluidEmitter");
        b.Property("enabled", &Fluid::FluidEmitterComponent::enabled).Category("Emitter");
        b.Property("emissionRate", &Fluid::FluidEmitterComponent::emissionRate).Category("Emitter").Range(0.0, 100000.0);
        b.Property("initialVelocity", &Fluid::FluidEmitterComponent::initialVelocity).Category("Emitter");
        b.Property("radius", &Fluid::FluidEmitterComponent::radius).Category("Emitter").Range(0.01, 10.0); return b.Build(); }(); return info;
}
}  // namespace Luma

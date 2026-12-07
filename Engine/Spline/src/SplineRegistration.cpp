#include "Luma/Scene/ComponentReflection.h"
#include "Luma/Serialization/Reflection.h"
#include "Luma/Spline/Spline.h"

namespace Luma {

template <>
const TypeInfo<Spline::SplineComponent>& GetTypeInfo<Spline::SplineComponent>() {
    static const TypeInfo<Spline::SplineComponent> info = [] {
        TypeBuilder<Spline::SplineComponent> b("Spline");
        b.Property("points", &Spline::SplineComponent::points)
            .Category("Spline")
            .DisplayName("Points")
            .Tooltip("Control points relative to the actor. Click in the viewport to place them, drag them to edit.")
            .Hidden();  // edited by the Spline drawer and the viewport
        b.Property("closed", &Spline::SplineComponent::closed)
            .Category("Spline")
            .DisplayName("Closed Loop")
            .Tooltip("Join the last point back to the first (needs 3 points).");
        return b.Build();
    }();
    return info;
}

namespace Spline {

RegistrationSet RegisterSplineComponents(ComponentRegistry& components) {
    RegistrationSet set;
    ComponentDesc desc;
    desc.id = "Spline";
    desc.displayName = "Spline";
    desc.category = "Shapes";
    desc.tooltip = "A curve through points placed in the viewport (rivers, lakes, roads, paths).";
    desc.icon = "Spline";
    desc.owner = "Engine";
    set.Add(components.Register<SplineComponent>(std::move(desc)));
    return set;
}

}  // namespace Spline
}  // namespace Luma

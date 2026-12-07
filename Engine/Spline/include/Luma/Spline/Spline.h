#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"
#include "Luma/Scene/ComponentRegistry.h"

namespace Luma::Spline {

// A curve through control points placed by the user (click in the viewport
// or drag the points). Points are relative to the actor's position, so moving
// the actor moves the whole spline. The curve is a uniform
// Catmull-Rom spline that passes through every point; `closed` joins the last
// point back to the first (lakes, ponds, regions).
struct SplineComponent {
    std::vector<Math::Vec3> points;
    bool closed = false;
};

// World positions of the control points.
std::vector<Math::Vec3> SplineWorldPoints(const SplineComponent& spline, const Math::Vec3& origin);

// The curve as a world polyline: `perSegment` samples between consecutive
// points (the last point is included for an open spline; a closed one is not
// repeated). Empty with fewer than 2 points.
std::vector<Math::Vec3> SplineTessellate(const std::vector<Math::Vec3>& points, const Math::Vec3& origin,
                                         bool closed, u32 perSegment = 12);
inline std::vector<Math::Vec3> SplineTessellate(const SplineComponent& spline, const Math::Vec3& origin,
                                                u32 perSegment = 12) {
    return SplineTessellate(spline.points, origin, spline.closed, perSegment);
}

// Registers SplineComponent ("Spline") with the component registry.
RegistrationSet RegisterSplineComponents(ComponentRegistry& components);

}  // namespace Luma::Spline

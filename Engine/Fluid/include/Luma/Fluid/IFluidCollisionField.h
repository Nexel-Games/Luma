#pragma once

#include <vector>

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Fluid {

// Collision field contract shared by the CPU reference solver and the CRXSH
// adapter. Implementations must be cheap and side-effect free; the production
// adapter never performs a CPU raycast per GPU particle — the field is
// evaluated on the GPU from a compact collider buffer.
//
// Distance-based: positive distance = outside the solid, negative = inside.
// Implementations resolve the particle to the surface at exactly `radius`
// distance (particles are never placed inside solid surfaces).
struct FluidCollisionField {
    virtual ~FluidCollisionField() = default;

    // Signed distance from position to the nearest solid (0 when exactly on
    // the surface). Used by analytic primitive fields and terrain heightfields.
    virtual f32 SignedDistance(Math::Vec3 position) const = 0;

    // Projects `position` out of every solid by `radius`. Returns true when a
    // projection happened. `normal` and `surfaceVelocity` output the contact
    // data at the closest surface point (zero when no contact).
    virtual bool Resolve(Math::Vec3& position, f32 radius, Math::Vec3& normal,
                         Math::Vec3& surfaceVelocity) const = 0;

    // Friction/restitution blending applied at contact.
    virtual f32 Friction() const { return 0.05f; }
    virtual f32 Restitution() const { return 0.0f; }
};

// Analytic primitives implementing the field contract (used by the CPU
// reference solver, unit tests and small editor-preview domains).
class AnalyticFluidField final : public FluidCollisionField {
public:
    enum class Kind : u8 { Plane = 0, Box = 1, Sphere = 2 };

    void AddPlane(Math::Vec3 point, Math::Vec3 normal);
    void AddBox(Math::Vec3 center, Math::Vec3 halfExtents);
    void AddSphere(Math::Vec3 center, f32 radius);

    f32 SignedDistance(Math::Vec3 position) const override;
    bool Resolve(Math::Vec3& position, f32 radius, Math::Vec3& normal,
                 Math::Vec3& surfaceVelocity) const override;
    f32 Friction() const override;
    f32 Restitution() const override;

private:
    struct Surface {
        Kind kind = Kind::Plane;
        Math::Vec3 a{0.0f, 0.0f, 0.0f};  // point / center
        Math::Vec3 b{1.0f, 1.0f, 1.0f};  // normal / half extents
        f32 radius = 0.0f;
        Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    };
    std::vector<Surface> m_surfaces;
};

}  // namespace Luma::Fluid
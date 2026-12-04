#include "Luma/Fluid/IFluidCollisionField.h"

#include <algorithm>

namespace Luma::Fluid {

void AnalyticFluidField::AddPlane(Math::Vec3 point, Math::Vec3 normal) {
    Surface s;
    s.kind = Kind::Plane;
    s.a = point;
    s.b = Math::Normalize(normal);
    m_surfaces.push_back(s);
}

void AnalyticFluidField::AddBox(Math::Vec3 center, Math::Vec3 halfExtents) {
    Surface s;
    s.kind = Kind::Box;
    s.a = center;
    s.b = {std::max(1e-4f, std::abs(halfExtents.x)), std::max(1e-4f, std::abs(halfExtents.y)),
           std::max(1e-4f, std::abs(halfExtents.z))};
    m_surfaces.push_back(s);
}

void AnalyticFluidField::AddSphere(Math::Vec3 center, f32 radius) {
    Surface s;
    s.kind = Kind::Sphere;
    s.a = center;
    s.radius = std::max(1e-4f, radius);
    m_surfaces.push_back(s);
}

f32 AnalyticFluidField::SignedDistance(Math::Vec3 position) const {
    f32 best = 1e30f;
    for (const Surface& s : m_surfaces) {
        f32 d = 1e30f;
        switch (s.kind) {
            case Kind::Plane: {
                d = Math::Dot(position - s.a, s.b);
                break;
            }
            case Kind::Box: {
                const Math::Vec3 rel = position - s.a;
                const Math::Vec3 q = rel - s.b;
                const f32 outside = Math::Dot(Math::Vec3{std::max(q.x, 0.0f), std::max(q.y, 0.0f),
                                                         std::max(q.z, 0.0f)},
                                              {1.0f, 1.0f, 1.0f}) > 0.0f
                                          ? std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z)
                                          : 0.0f;
                const f32 inside = std::min(std::min(s.b.x - std::abs(rel.x),
                                                     s.b.y - std::abs(rel.y)),
                                            s.b.z - std::abs(rel.z));
                d = outside > 0.0f ? outside : -inside;
                break;
            }
            case Kind::Sphere: {
                d = std::sqrt(Math::Dot(position - s.a, position - s.a)) - s.radius;
                break;
            }
        }
        if (d < best) best = d;
    }
    return best;
}

bool AnalyticFluidField::Resolve(Math::Vec3& position, f32 radius, Math::Vec3& normal,
                                 Math::Vec3& surfaceVelocity) const {
    bool resolved = false;
    // Two passes so multi-surface crossing (e.g. thin walls) resolves sanely.
    for (int pass = 0; pass < 2; ++pass) {
        f32 best = 1e30f;
        const Surface* bestSurface = nullptr;
        for (const Surface& s : m_surfaces) {
            f32 d = 1e30f;
            Math::Vec3 n{0.0f, 1.0f, 0.0f};
            f32 depth = 0.0f;
            switch (s.kind) {
                case Kind::Plane: {
                    d = Math::Dot(position - s.a, s.b);
                    n = s.b;
                    depth = radius - d;
                    break;
                }
                case Kind::Box: {
                    const Math::Vec3 rel = position - s.a;
                    const f32 sx = s.b.x - std::abs(rel.x);
                    const f32 sy = s.b.y - std::abs(rel.y);
                    const f32 sz = s.b.z - std::abs(rel.z);
                    const f32 interior = std::min(std::min(sx, sy), sz);
                    if (interior <= radius) {
                        if (interior <= 0.0f) {
                            // Deep inside: push out along the closest face.
                            const Math::Vec3 q = rel - s.b;
                            const f32 ox = std::max(q.x, 0.0f);
                            const f32 oy = std::max(q.y, 0.0f);
                            const f32 oz = std::max(q.z, 0.0f);
                            d = -std::sqrt(ox * ox + oy * oy + oz * oz);
                            n = d < -1e-6f ? Math::Normalize(position - s.a)
                                           : Math::Vec3{0.0f, 1.0f, 0.0f};
                        } else {
                            d = -interior;
                            if (sx <= sy && sx <= sz) {
                                n = {rel.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f};
                            } else if (sy <= sz) {
                                n = {0.0f, rel.y >= 0.0f ? 1.0f : -1.0f, 0.0f};
                            } else {
                                n = {0.0f, 0.0f, rel.z >= 0.0f ? 1.0f : -1.0f};
                            }
                        }
                        depth = radius - d;
                    } else {
                        d = interior - radius;
                    }
                    break;
                }
                case Kind::Sphere: {
                    const Math::Vec3 rel = position - s.a;
                    const f32 dist = std::sqrt(Math::Dot(rel, rel));
                    d = dist - s.radius;
                    n = dist > 1e-6f ? rel * (1.0f / dist) : Math::Vec3{0.0f, 1.0f, 0.0f};
                    depth = radius - d;
                    break;
                }
            }
            if (depth > 0.0f && -d < best) {
                best = -d;
                bestSurface = &s;
                // Apply the projection immediately for the closest surface,
                // then re-evaluate the rest against the corrected position.
                position = position + n * depth;
                normal = n;
                surfaceVelocity = s.velocity;
                resolved = true;
            }
        }
        LUMA_UNUSED(bestSurface);
    }
    return resolved;
}

f32 AnalyticFluidField::Friction() const { return 0.05f; }
f32 AnalyticFluidField::Restitution() const { return 0.0f; }

}  // namespace Luma::Fluid

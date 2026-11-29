#include "Vulkan/Lighting/LtcAreaLight.h"

#include <algorithm>
#include <cmath>

namespace Luma::Ltc {

namespace {
constexpr f32 kPi = 3.14159265358979323846f;

// Irradiance contribution of one polygon edge (a,b unit vectors from P), as a
// vector; dot with N and divide by 2*pi for the clamped-cosine form factor.
Math::Vec3 IntegrateEdge(const Math::Vec3& a, const Math::Vec3& b) {
    f32 cosT = std::clamp(Math::Dot(a, b), -1.0f, 1.0f);
    f32 theta = std::acos(cosT);
    Math::Vec3 c = Math::Cross(a, b);
    // cross(a,b) has length sin(theta); scale to theta * unit(cross).
    f32 sinT = std::sqrt(std::max(1.0f - cosT * cosT, 0.0f));
    f32 scale = sinT > 1e-6f ? theta / sinT : 0.0f;
    return c * scale;
}
}  // namespace

f32 SphereDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& center,
                  f32 radius) {
    f32 r = std::max(radius, 0.0f);
    Math::Vec3 toL = center - P;
    f32 d2 = Math::Dot(toL, toL);
    if (d2 < 1e-12f) return 0.0f;
    f32 d = std::sqrt(d2);
    Math::Vec3 L = toL * (1.0f / d);
    f32 cosTheta = Math::Dot(N, L);
    // Terminator softening: a sphere of angular radius alpha stays partly visible
    // past the horizon. sin(alpha) = r/d. Reduces to max(cosTheta,0) at r=0.
    f32 sinAlpha = std::min(r / d, 0.9999f);
    f32 soft = (cosTheta + sinAlpha) / (1.0f + sinAlpha);
    soft = std::clamp(soft, 0.0f, 1.0f);
    return soft / d2;
}

f32 LineDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& p0,
                const Math::Vec3& p1, f32 radius) {
    Math::Vec3 seg = p1 - p0;
    f32 len2 = Math::Dot(seg, seg);
    if (len2 < 1e-12f) return SphereDiffuse(N, P, p0, radius);
    // Representative point: closest point on the segment to the shaded point.
    f32 t = std::clamp(Math::Dot(P - p0, seg) / len2, 0.0f, 1.0f);
    Math::Vec3 closest = p0 + seg * t;
    return SphereDiffuse(N, P, closest, radius);
}

f32 RectDiffuseFormFactor(const Math::Vec3& N, const Math::Vec3& P,
                          const Math::Vec3 quad[4]) {
    // Tangent frame with N as local +z.
    Math::Vec3 up = std::fabs(N.y) < 0.999f ? Math::Vec3(0, 1, 0) : Math::Vec3(1, 0, 0);
    Math::Vec3 T = Math::Normalize(Math::Cross(up, N));
    Math::Vec3 B = Math::Cross(N, T);
    auto toLocal = [&](const Math::Vec3& w) {
        return Math::Vec3(Math::Dot(w, T), Math::Dot(w, B), Math::Dot(w, N));
    };

    // Polygon vertices as vectors from P, in the tangent frame.
    Math::Vec3 poly[8];
    int n = 4;
    for (int i = 0; i < 4; ++i) poly[i] = toLocal(quad[i] - P);

    // Sutherland-Hodgman clip against the horizon plane (keep local z >= 0): the
    // below-hemisphere part of the light contributes nothing to an upward surface.
    Math::Vec3 clipped[8];
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const Math::Vec3& cur = poly[i];
        const Math::Vec3& nxt = poly[(i + 1) % n];
        bool curIn = cur.z >= 0.0f;
        bool nxtIn = nxt.z >= 0.0f;
        if (curIn) clipped[m++] = cur;
        if (curIn != nxtIn) {
            f32 t = cur.z / (cur.z - nxt.z);
            clipped[m++] = cur + (nxt - cur) * t;  // point on the horizon (z=0)
        }
    }
    if (m < 3) return 0.0f;  // fully below the horizon

    Math::Vec3 sum(0, 0, 0);
    for (int i = 0; i < m; ++i) {
        Math::Vec3 a = Math::Normalize(clipped[i]);
        Math::Vec3 b = Math::Normalize(clipped[(i + 1) % m]);
        sum = sum + IntegrateEdge(a, b);
    }
    // After horizon clipping the magnitude of the N-axis (local z) component is the
    // clamped-cosine form factor; abs makes it independent of vertex winding.
    return std::fabs(sum.z) / (2.0f * kPi);
}

}  // namespace Luma::Ltc

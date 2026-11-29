#pragma once

#include "Luma/Core/Types.h"
#include "Luma/Math/Math.h"

namespace Luma::Ltc {

// Area-light diffuse math (renderer-internal; pure, GPU-free, unit-tested).
// These are the degeneracy / parity references the GLSL shading mirrors
// (ltc_common.glsl adds the LUT-based specular term on top). All shapes
// collapse to the punctual result as their size -> 0, guaranteeing the
// default scene is unchanged when area size is zero.

// Diffuse irradiance factor from a uniform sphere light of `radius` centered at
// `center`, at surface point `P` with normal `N`. Equals max(dot(N,L),0)/dist^2
// at radius 0 (the punctual term). Negative radius is treated as 0.
f32 SphereDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& center, f32 radius);

// Diffuse factor from a tube/line emitter [p0,p1] of the given radius, via the
// representative-point approximation (the full line integral lives in GLSL).
// Reduces to SphereDiffuse at p0 when the segment has zero length.
f32 LineDiffuse(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3& p0,
                const Math::Vec3& p1, f32 radius);

// Clamped-cosine form factor of a quad (4 CCW verts, seen from P) onto normal N,
// normalized so a plane filling the upper hemisphere returns 1 and a quad entirely
// below the tangent plane returns 0. This is the diffuse term shared with GLSL.
f32 RectDiffuseFormFactor(const Math::Vec3& N, const Math::Vec3& P, const Math::Vec3 quad[4]);

}  // namespace Luma::Ltc

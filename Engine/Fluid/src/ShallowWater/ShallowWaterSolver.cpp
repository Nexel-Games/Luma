#include "Luma/Fluid/ShallowWater/ShallowWaterSolver.h"

#include <algorithm>
#include <cmath>

namespace Luma::Fluid {
namespace {

struct Cell {
    f32 h = 0.0f, hu = 0.0f, hv = 0.0f, z = 0.0f;
};

f32 Vel(f32 h, f32 m) { return h > ShallowWaterSolver::kVelocityDepth ? m / h : 0.0f; }

// Flux of (h, h un, h ut) through a face with normal n, HLL approximate
// Riemann solver.
Math::Vec3 Hll(f32 hL, f32 unL, f32 utL, f32 hR, f32 unR, f32 utR, f32 g) {
    if (hL <= ShallowWaterSolver::kDryDepth && hR <= ShallowWaterSolver::kDryDepth) return {0.0f, 0.0f, 0.0f};
    const f32 cL = std::sqrt(g * hL), cR = std::sqrt(g * hR);
    const f32 sL = std::min(unL - cL, unR - cR);
    const f32 sR = std::max(unL + cL, unR + cR);
    const Math::Vec3 FL{hL * unL, hL * unL * unL + 0.5f * g * hL * hL, hL * unL * utL};
    const Math::Vec3 FR{hR * unR, hR * unR * unR + 0.5f * g * hR * hR, hR * unR * utR};
    if (sL >= 0.0f) return FL;
    if (sR <= 0.0f) return FR;
    const Math::Vec3 UL{hL, hL * unL, hL * utL}, UR{hR, hR * unR, hR * utR};
    return (FL * sR - FR * sL + (UR - UL) * (sL * sR)) * (1.0f / (sR - sL));
}

// ---- Second order (MUSCL) ----
// Depth below which a cell's slopes are zero (first order at shorelines, so
// wet/dry fronts stay positive and a lake at rest stays at rest).
constexpr f32 kSlopeDepth = 1e-3f;

f32 Minmod(f32 a, f32 b) {
    if (a * b <= 0.0f) return 0.0f;
    return std::abs(a) < std::abs(b) ? a : b;
}

// Limited slopes of a cell along one axis (per cell width): depth, surface
// (eta = h + z) and the normal / tangential velocities.
struct Slope {
    f32 h = 0.0f, eta = 0.0f, un = 0.0f, ut = 0.0f;
};

// The state at one face of a cell (sign +1: the face towards +axis).
struct FaceState {
    f32 h = 0.0f, z = 0.0f, un = 0.0f, ut = 0.0f;
};

Slope Slopes(const Cell& m, const Cell& c, const Cell& p, bool xAxis) {
    Slope s;
    if (m.h <= kSlopeDepth || c.h <= kSlopeDepth || p.h <= kSlopeDepth) return s;
    auto un = [xAxis](const Cell& q) { return Vel(q.h, xAxis ? q.hu : q.hv); };
    auto ut = [xAxis](const Cell& q) { return Vel(q.h, xAxis ? q.hv : q.hu); };
    s.h = Minmod(c.h - m.h, p.h - c.h);
    s.eta = Minmod((c.h + c.z) - (m.h + m.z), (p.h + p.z) - (c.h + c.z));
    s.un = Minmod(un(c) - un(m), un(p) - un(c));
    s.ut = Minmod(ut(c) - ut(m), ut(p) - ut(c));
    return s;
}

FaceState AtFace(const Cell& c, const Slope& s, f32 sign, bool xAxis) {
    FaceState f;
    f.h = std::max(c.h + 0.5f * sign * s.h, 0.0f);
    const f32 eta = c.h + c.z + 0.5f * sign * s.eta;
    f.z = eta - f.h;
    f.un = Vel(c.h, xAxis ? c.hu : c.hv) + 0.5f * sign * s.un;
    f.ut = Vel(c.h, xAxis ? c.hv : c.hu) + 0.5f * sign * s.ut;
    return f;
}

// Flux through the face between L (a cell's + face) and R (the next cell's
// - face) with hydrostatic reconstruction; hLs / hRs are the reconstructed
// depths.
Math::Vec3 MusclFlux(const FaceState& L, const FaceState& R, f32 g, f32& hLs, f32& hRs) {
    const f32 zf = std::max(L.z, R.z);
    hLs = std::max(0.0f, L.h + L.z - zf);
    hRs = std::max(0.0f, R.h + R.z - zf);
    return Hll(hLs, L.un, L.ut, hRs, R.un, R.ut, g);
}

}  // namespace

void ShallowWaterSourceCells(const ShallowWaterGrid& g, const ShallowWaterSource& src, std::vector<u32>& cells,
                             bool* nearestFallback) {
    cells.clear();
    if (nearestFallback) *nearestFallback = false;
    const f32 dx = g.cellSize;
    f32 ax = src.axis.x, az = src.axis.y;
    const f32 len = std::sqrt(ax * ax + az * az);
    if (len < 1e-6f) { ax = 1.0f; az = 0.0f; } else { ax /= len; az /= len; }
    const f32 hx = std::max(src.halfExtents.x, 0.0f), hz = std::max(src.halfExtents.y, 0.0f);
    // World AABB of the oriented box.
    const f32 ex = std::abs(ax) * hx + std::abs(az) * hz, ez = std::abs(az) * hx + std::abs(ax) * hz;
    const i32 i0 = std::max(0, static_cast<i32>(std::floor((src.centre.x - ex - g.origin.x) / dx)));
    const i32 i1 = std::min(static_cast<i32>(g.nx) - 1, static_cast<i32>(std::ceil((src.centre.x + ex - g.origin.x) / dx)));
    const i32 j0 = std::max(0, static_cast<i32>(std::floor((src.centre.y - ez - g.origin.y) / dx)));
    const i32 j1 = std::min(static_cast<i32>(g.nz) - 1, static_cast<i32>(std::ceil((src.centre.y + ez - g.origin.y) / dx)));
    for (i32 j = j0; j <= j1; ++j)
        for (i32 i = i0; i <= i1; ++i) {
            const f32 px = g.origin.x + i * dx - src.centre.x, pz = g.origin.y + j * dx - src.centre.y;
            const f32 lx = px * ax + pz * az, lz = -px * az + pz * ax;
            if (std::abs(lx) <= hx && std::abs(lz) <= hz)
                cells.push_back(static_cast<u32>(g.Index(static_cast<u32>(i), static_cast<u32>(j))));
        }
    if (cells.empty()) {
        const i64 i = std::lround((src.centre.x - g.origin.x) / dx), j = std::lround((src.centre.y - g.origin.y) / dx);
        if (i < 0 || j < 0 || i >= static_cast<i64>(g.nx) || j >= static_cast<i64>(g.nz)) return;
        cells.push_back(static_cast<u32>(g.Index(static_cast<u32>(i), static_cast<u32>(j))));
        if (nearestFallback) *nearestFallback = true;
    }
}

void ShallowWaterSolver::Reset(const ShallowWaterGrid& grid, std::vector<f32> bed, std::vector<Math::Vec3> state) {
    m_grid = grid;
    m_bed = std::move(bed);
    m_bed.resize(grid.Cells(), 0.0f);
    m_state = std::move(state);
    m_state.resize(grid.Cells(), Math::Vec3{0.0f, 0.0f, 0.0f});
    m_next.assign(grid.Cells(), Math::Vec3{0.0f, 0.0f, 0.0f});
}

void ShallowWaterSolver::SetBed(std::vector<f32> bed) {
    m_bed = std::move(bed);
    m_bed.resize(m_grid.Cells(), 0.0f);
}

Math::Vec2 ShallowWaterSolver::Velocity(u32 i, u32 j) const {
    const Math::Vec3& s = m_state[m_grid.Index(i, j)];
    return {Vel(s.x, s.y), Vel(s.x, s.z)};
}

f32 ShallowWaterSolver::Volume() const {
    f64 sum = 0.0;
    for (const Math::Vec3& s : m_state) sum += s.x;
    return static_cast<f32>(sum * m_grid.cellSize * m_grid.cellSize);
}

f32 ShallowWaterSolver::MaxStableStep(const ShallowWaterParams& params) const {
    f32 speed = 0.0f;
    for (const Math::Vec3& s : m_state) {
        if (s.x <= kDryDepth) continue;
        const f32 c = std::sqrt(params.gravity * s.x);
        speed = std::max(speed, std::max(std::abs(Vel(s.x, s.y)), std::abs(Vel(s.x, s.z))) + c);
    }
    return kCourant * m_grid.cellSize / std::max(speed, 0.5f);
}

void ShallowWaterSolver::Evaluate(const std::vector<Math::Vec3>& in, std::vector<Math::Vec3>& out, f32 dt,
                                  const ShallowWaterParams& params) const {
    const ShallowWaterGrid& g = m_grid;
    const f32 grav = params.gravity, dx = g.cellSize, k = dt / dx;
    const i32 nx = static_cast<i32>(g.nx), nz = static_cast<i32>(g.nz);
    // Cell (i, j), or the ghost beyond an edge (the edge cell; a wall mirrors
    // the normal momentum, an open edge copies it).
    auto load = [&](i32 i, i32 j) {
        const i32 ci = std::clamp(i, 0, nx - 1), cj = std::clamp(j, 0, nz - 1);
        const usize idx = g.Index(static_cast<u32>(ci), static_cast<u32>(cj));
        Cell c{in[idx].x, in[idx].y, in[idx].z, m_bed[idx]};
        if (i != ci) {
            const u32 edge = i > ci ? kShallowEdgePosX : kShallowEdgeNegX;
            if (!(params.openEdges & edge)) c.hu = -c.hu;
        }
        if (j != cj) {
            const u32 edge = j > cj ? kShallowEdgePosZ : kShallowEdgeNegZ;
            if (!(params.openEdges & edge)) c.hv = -c.hv;
        }
        return c;
    };

    for (i32 j = 0; j < nz; ++j)
        for (i32 i = 0; i < nx; ++i) {
            const Cell c = load(i, j);
            Math::Vec3 du{0.0f, 0.0f, 0.0f};
            for (int axis = 0; axis < 2; ++axis) {
                const bool xAxis = axis == 0;
                const i32 di = xAxis ? 1 : 0, dj = xAxis ? 0 : 1;
                const Cell m2 = load(i - 2 * di, j - 2 * dj), m1 = load(i - di, j - dj);
                const Cell p1 = load(i + di, j + dj), p2 = load(i + 2 * di, j + 2 * dj);
                const Slope sm = Slopes(m2, m1, c, xAxis), sc = Slopes(m1, c, p1, xAxis), sp = Slopes(c, p1, p2, xAxis);
                const FaceState cPlus = AtFace(c, sc, 1.0f, xAxis), cMinus = AtFace(c, sc, -1.0f, xAxis);
                f32 hPlusS = 0.0f, hMinusS = 0.0f, unused = 0.0f;
                // + face: c | p1.   - face: m1 | c.
                const Math::Vec3 Fp = MusclFlux(cPlus, AtFace(p1, sp, -1.0f, xAxis), grav, hPlusS, unused);
                const Math::Vec3 Fm = MusclFlux(AtFace(m1, sm, 1.0f, xAxis), cMinus, grav, unused, hMinusS);
                // Hydrostatic corrections at both faces + the centred bed
                // source between them (second-order well-balanced, Audusse
                // et al. 2004).
                const f32 corrP = 0.5f * grav * (cPlus.h * cPlus.h - hPlusS * hPlusS);
                const f32 corrM = 0.5f * grav * (cMinus.h * cMinus.h - hMinusS * hMinusS);
                const f32 bedSource = grav * 0.5f * (cMinus.h + cPlus.h) * (cPlus.z - cMinus.z);
                const f32 mass = Fp.x - Fm.x;
                const f32 normal = (Fp.y + corrP) - (Fm.y + corrM) + bedSource;
                const f32 tangential = Fp.z - Fm.z;
                du.x -= k * mass;
                if (xAxis) {
                    du.y -= k * normal;
                    du.z -= k * tangential;
                } else {
                    du.z -= k * normal;
                    du.y -= k * tangential;
                }
            }
            Math::Vec3 o{std::max(c.h + du.x, 0.0f), c.hu + du.y, c.hv + du.z};
            if (o.x <= kVelocityDepth) {
                o.y = o.z = 0.0f;
            } else {
                // Manning friction, semi-implicit (cannot reverse the flow).
                const f32 speed = std::sqrt(o.y * o.y + o.z * o.z) / o.x;
                const f32 n2 = params.manning * params.manning;
                const f32 denom = 1.0f + dt * grav * n2 * speed / std::pow(o.x, 4.0f / 3.0f);
                o.y /= denom;
                o.z /= denom;
            }
            out[g.Index(static_cast<u32>(i), static_cast<u32>(j))] = o;
        }
}

void ShallowWaterSolver::Step(f32 dt, const ShallowWaterParams& params, const std::vector<ShallowWaterSource>& sources,
                              const std::vector<ShallowWaterMover>& movers) {
    const ShallowWaterGrid& g = m_grid;
    if (g.Cells() == 0 || dt <= 0.0f) return;
    const f32 dx = g.cellSize;
    // SSP-RK2 (Heun): U1 = U + dt L(U); U' = (U + U1 + dt L(U1)) / 2.
    m_stage.resize(g.Cells());
    Evaluate(m_state, m_stage, dt, params);
    Evaluate(m_stage, m_next, dt, params);
    for (usize c = 0; c < g.Cells(); ++c) {
        Math::Vec3& s = m_next[c];
        s = (m_state[c] + s) * 0.5f;
        if (s.x <= kVelocityDepth) s.y = s.z = 0.0f;
    }

    // Sources, drains and movers.
    std::vector<u32> covered;
    for (const ShallowWaterSource& src : sources) {
        ShallowWaterSourceCells(g, src, covered);
        if (covered.empty()) continue;
        const f32 cells = static_cast<f32>(covered.size());
        for (const u32 cell : covered) {
            Math::Vec3& s = m_next[cell];
            if (src.drain) {
                s = s * std::max(0.0f, 1.0f - src.rate * dt);
            } else {
                const f32 dh = src.rate * dt / (cells * dx * dx);
                s.x += dh;
                s.y += dh * src.velocity.x;
                s.z += dh * src.velocity.y;
            }
        }
    }
    for (const ShallowWaterMover& m : movers) {
        if (m.immersion <= 0.0f) continue;
        const f32 blend = std::min(1.0f, 6.0f * m.immersion * dt);
        for (u32 j = 0; j < g.nz; ++j)
            for (u32 i = 0; i < g.nx; ++i) {
                const f32 px = g.origin.x + i * dx - m.centre.x, pz = g.origin.y + j * dx - m.centre.y;
                if (px * px + pz * pz > m.radius * m.radius) continue;
                Math::Vec3& s = m_next[g.Index(i, j)];
                if (s.x <= kVelocityDepth) continue;
                s.y += (s.x * m.velocity.x - s.y) * blend;
                s.z += (s.x * m.velocity.y - s.z) * blend;
            }
    }
    for (Math::Vec3& s : m_next) {
        if (s.x <= kVelocityDepth) continue;
        const f32 speed = std::sqrt(s.y * s.y + s.z * s.z) / s.x;
        if (speed > params.maxSpeed) {
            const f32 scale = params.maxSpeed / speed;
            s.y *= scale;
            s.z *= scale;
        }
    }
    std::swap(m_state, m_next);
}

u32 ShallowWaterSolver::Advance(f32 seconds, const ShallowWaterParams& params,
                                const std::vector<ShallowWaterSource>& sources,
                                const std::vector<ShallowWaterMover>& movers, u32 maxSubsteps) {
    u32 steps = 0;
    while (seconds > 1e-7f && steps < maxSubsteps) {
        const f32 dt = std::min(seconds, MaxStableStep(params));
        Step(dt, params, sources, movers);
        seconds -= dt;
        ++steps;
    }
    return steps;
}

f32 ShallowWaterMaxWaveSpeed(const Math::Vec4* state, usize cells, f32 gravity) {
    f32 speed = 0.0f;
    for (usize i = 0; i < cells; ++i) {
        const Math::Vec4& s = state[i];
        if (s.x <= ShallowWaterSolver::kDryDepth) continue;
        const f32 u = Vel(s.x, s.y), v = Vel(s.x, s.z);
        speed = std::max(speed, std::max(std::abs(u), std::abs(v)) + std::sqrt(gravity * s.x));
    }
    return speed;
}

}  // namespace Luma::Fluid

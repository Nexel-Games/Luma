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

// Hydrostatic reconstruction at the face between L and R (normal L -> R):
// returns the face flux; hLs / hRs are the reconstructed depths.
Math::Vec3 FaceFlux(const Cell& L, f32 unL, f32 utL, const Cell& R, f32 unR, f32 utR, f32 g, f32& hLs, f32& hRs) {
    const f32 zf = std::max(L.z, R.z);
    hLs = std::max(0.0f, L.h + L.z - zf);
    hRs = std::max(0.0f, R.h + R.z - zf);
    return Hll(hLs, unL, utL, hRs, unR, utR, g);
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

void ShallowWaterSolver::Step(f32 dt, const ShallowWaterParams& params, const std::vector<ShallowWaterSource>& sources,
                              const std::vector<ShallowWaterMover>& movers) {
    const ShallowWaterGrid& g = m_grid;
    if (g.Cells() == 0 || dt <= 0.0f) return;
    const f32 grav = params.gravity, dx = g.cellSize, k = dt / dx;
    auto load = [&](i32 i, i32 j) {
        const Math::Vec3& s = m_state[g.Index(static_cast<u32>(i), static_cast<u32>(j))];
        return Cell{s.x, s.y, s.z, m_bed[g.Index(static_cast<u32>(i), static_cast<u32>(j))]};
    };
    // Neighbour (or ghost) of `self` at (i + di, j + dj).
    auto neighbour = [&](const Cell& self, i32 i, i32 j, i32 di, i32 dj) {
        const i32 ni = i + di, nj = j + dj;
        if (ni >= 0 && nj >= 0 && ni < static_cast<i32>(g.nx) && nj < static_cast<i32>(g.nz)) return load(ni, nj);
        const u32 edge = di > 0 ? kShallowEdgePosX : di < 0 ? kShallowEdgeNegX : dj > 0 ? kShallowEdgePosZ : kShallowEdgeNegZ;
        Cell ghost = self;
        if (!(params.openEdges & edge)) {  // wall: mirror the normal momentum
            if (di != 0) ghost.hu = -ghost.hu;
            else ghost.hv = -ghost.hv;
        }
        return ghost;
    };

    for (u32 j = 0; j < g.nz; ++j)
        for (u32 i = 0; i < g.nx; ++i) {
            const i32 ii = static_cast<i32>(i), jj = static_cast<i32>(j);
            const Cell c = load(ii, jj);
            const f32 u = Vel(c.h, c.hu), v = Vel(c.h, c.hv);
            const f32 half = 0.5f * grav * c.h * c.h;
            Math::Vec3 du{0.0f, 0.0f, 0.0f};
            f32 hLs = 0.0f, hRs = 0.0f;
            {  // x faces: normal u, tangential v; flux (mass, x-mom, z-mom)
                const Cell e = neighbour(c, ii, jj, 1, 0), w = neighbour(c, ii, jj, -1, 0);
                const Math::Vec3 Fe = FaceFlux(c, u, v, e, Vel(e.h, e.hu), Vel(e.h, e.hv), grav, hLs, hRs);
                const f32 corrE = half - 0.5f * grav * hLs * hLs;
                const Math::Vec3 Fw = FaceFlux(w, Vel(w.h, w.hu), Vel(w.h, w.hv), c, u, v, grav, hLs, hRs);
                const f32 corrW = half - 0.5f * grav * hRs * hRs;
                du.x -= k * (Fe.x - Fw.x);
                du.y -= k * ((Fe.y + corrE) - (Fw.y + corrW));
                du.z -= k * (Fe.z - Fw.z);
            }
            {  // z faces: normal v, tangential u; flux (mass, z-mom, x-mom)
                const Cell n = neighbour(c, ii, jj, 0, 1), s = neighbour(c, ii, jj, 0, -1);
                const Math::Vec3 Fn = FaceFlux(c, v, u, n, Vel(n.h, n.hv), Vel(n.h, n.hu), grav, hLs, hRs);
                const f32 corrN = half - 0.5f * grav * hLs * hLs;
                const Math::Vec3 Fs = FaceFlux(s, Vel(s.h, s.hv), Vel(s.h, s.hu), c, v, u, grav, hLs, hRs);
                const f32 corrS = half - 0.5f * grav * hRs * hRs;
                du.x -= k * (Fn.x - Fs.x);
                du.z -= k * ((Fn.y + corrN) - (Fs.y + corrS));
                du.y -= k * (Fn.z - Fs.z);
            }
            Math::Vec3 out{std::max(c.h + du.x, 0.0f), c.hu + du.y, c.hv + du.z};
            if (out.x <= kVelocityDepth) {
                out.y = out.z = 0.0f;
            } else {
                // Manning friction, semi-implicit (cannot reverse the flow).
                const f32 speed = std::sqrt(out.y * out.y + out.z * out.z) / out.x;
                const f32 n2 = params.manning * params.manning;
                const f32 denom = 1.0f + dt * grav * n2 * speed / std::pow(out.x, 4.0f / 3.0f);
                out.y /= denom;
                out.z /= denom;
            }
            m_next[g.Index(i, j)] = out;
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

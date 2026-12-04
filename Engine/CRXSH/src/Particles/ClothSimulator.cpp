#include <Luma/CRXSH/Particles/ClothSimulator.hpp>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace Luma::CRXSH::Particles {

namespace {

// Allocation-free spatial hash for cloth self-collision broadphase.
//
// Replaces the per-call std::unordered_map<uint64_t, std::vector<uint32_t>>
// grids (one heap allocation per bucket, rebuilt on every solver iteration,
// which dominated high-resolution cloth cost). Buckets are an open-addressed
// table keyed by the exact cell hash (full-key compare, so distinct cells never
// merge — same neighbour sets as before) with items chained through flat,
// reused arrays. A per-slot generation stamp means a rebuild is O(items), not
// O(table). As thread_local scratch it reuses its buffers across every call and
// every cloth on the thread, so steady-state stepping does no heap work here.
class CellHash {
public:
    static constexpr uint32_t kNil = 0xFFFFFFFFu;

    // Prepare for up to `maxEntries` inserts. Does not shrink.
    void begin(uint32_t maxEntries) {
        uint32_t cap = 16;
        while (cap < maxEntries * 2u) cap <<= 1u;
        if (m_key.size() < cap) {
            m_key.assign(cap, 0);
            m_stamp.assign(cap, 0);
            m_head.assign(cap, kNil);
            m_gen = 0;  // stamps were just zeroed
        }
        m_mask = static_cast<uint32_t>(m_key.size()) - 1u;
        if (m_next.size() < maxEntries) {
            m_next.resize(maxEntries);
            m_item.resize(maxEntries);
        }
        if (++m_gen == 0u) {  // generation wrapped: reset stamps once
            std::fill(m_stamp.begin(), m_stamp.end(), 0u);
            m_gen = 1u;
        }
        m_count = 0;
    }

    void insert(uint64_t cellKey, uint32_t itemIndex) {
        const uint32_t b = Probe(cellKey);
        if (m_stamp[b] != m_gen) {
            m_stamp[b] = m_gen;
            m_key[b] = cellKey;
            m_head[b] = kNil;
        }
        const uint32_t e = m_count++;
        if (e >= m_next.size()) {  // multi-cell items (triangles/edges) exceed the estimate
            const size_t grown = m_next.size() < 16 ? 16 : m_next.size() * 2;
            m_next.resize(grown);
            m_item.resize(grown);
        }
        m_item[e] = itemIndex;
        m_next[e] = m_head[b];
        m_head[b] = e;
    }

    // Calls f(itemIndex) for every item in the cell (none if absent).
    template <class F>
    void ForCell(uint64_t cellKey, F&& f) const {
        const uint32_t b = Probe(cellKey);
        if (m_stamp[b] != m_gen) return;
        for (uint32_t e = m_head[b]; e != kNil; e = m_next[e]) f(m_item[e]);
    }

    // Calls f(itemIndex) for each item in the occupied slot `slot`.
    template <class F>
    void ForSlotItems(uint32_t slot, F&& f) const {
        for (uint32_t e = m_head[slot]; e != kNil; e = m_next[e]) f(m_item[e]);
    }

    uint32_t TableSize() const { return static_cast<uint32_t>(m_key.size()); }
    bool SlotOccupied(uint32_t slot) const { return m_stamp[slot] == m_gen; }

private:
    uint32_t Probe(uint64_t cellKey) const {
        uint32_t b = static_cast<uint32_t>((cellKey * 0x9E3779B97F4A7C15ull) >> 32) & m_mask;
        while (m_stamp[b] == m_gen && m_key[b] != cellKey) b = (b + 1u) & m_mask;
        return b;
    }

    std::vector<uint64_t> m_key;
    std::vector<uint32_t> m_stamp;
    std::vector<uint32_t> m_head;
    std::vector<uint32_t> m_next;
    std::vector<uint32_t> m_item;
    uint32_t m_mask = 0;
    uint32_t m_gen = 0;
    uint32_t m_count = 0;
};

}  // namespace

ClothSimulator::ClothSimulator(const ClothDesc& desc) {
    reset(desc);
}

void ClothSimulator::reset(const ClothDesc& desc) {
    m_desc = desc;
    m_groundCollision = desc.groundCollision;
    m_groundY = desc.groundY;
    m_solverIterations = std::max(1u, desc.solverIterations);
    generateMesh();
}

void ClothSimulator::generateMesh() {
    m_particles.clear();
    m_distanceConstraints.clear();
    m_bendingConstraints.clear();
    m_indices.clear();

    const uint32_t nx = std::max(2u, m_desc.resolutionX);
    const uint32_t nz = std::max(2u, m_desc.resolutionZ);
    const uint32_t totalParticles = nx * nz;
    m_particles.resize(totalParticles);

    const Real dx = m_desc.width / static_cast<Real>(nx - 1);
    const Real dz = m_desc.height / static_cast<Real>(nz - 1);
    const Real particleMass = m_desc.totalMass / static_cast<Real>(totalParticles);
    const Real particleInvMass = Real(1.0) / particleMass;

    // 1. Create particles in XZ plane hanging down or flat
    for (uint32_t j = 0; j < nz; ++j) {
        for (uint32_t i = 0; i < nx; ++i) {
            const uint32_t idx = j * nx + i;
            Particle& p = m_particles[idx];

            // Local coordinates centered around origin
            const Real localX = (static_cast<Real>(i) - static_cast<Real>(nx - 1) * 0.5f) * dx;
            const Real ripple = (!m_desc.pinTopEdge && !m_desc.pinCornersOnly)
                                    ? Real(0.015) * std::sin(static_cast<Real>(i) * Real(0.7) + static_cast<Real>(j) * Real(1.1))
                                    : Real(0.0);
            if (m_desc.orientation == ClothOrientation::HorizontalXZ) {
                const Real localZ = (static_cast<Real>(j) - static_cast<Real>(nz - 1) * 0.5f) * dz;
                p.position = m_desc.origin + Math::Vec3{localX, ripple, localZ};
                p.normal = Math::Vec3::up();
            } else {
                const Real localY = -static_cast<Real>(j) * dz;
                p.position = m_desc.origin + Math::Vec3{localX, localY, ripple};
                p.normal = Math::Vec3{0.0f, 0.0f, 1.0f};
            }
            p.prevPosition = p.position;
            p.velocity = Math::Vec3::zero();
            p.invMass = particleInvMass;

            // Pinning rules
            if (m_desc.pinCornersOnly) {
                if ((i == 0 || i == nx - 1) && j == 0) {
                    p.invMass = 0.0f;
                }
            } else if (m_desc.pinTopEdge) {
                if (j == 0) {
                    p.invMass = 0.0f;
                }
            }
        }
    }

    auto getIdx = [nx](uint32_t i, uint32_t j) { return j * nx + i; };

    // 2. Structural distance constraints (Horizontal & Vertical)
    for (uint32_t j = 0; j < nz; ++j) {
        for (uint32_t i = 0; i < nx; ++i) {
            const uint32_t current = getIdx(i, j);

            // Horizontal neighbor (i + 1, j)
            if (i + 1 < nx) {
                const uint32_t right = getIdx(i + 1, j);
                Real rest = (m_particles[current].position - m_particles[right].position).length();
                m_distanceConstraints.push_back({current, right, rest, m_desc.structuralCompliance, 0.0f});
            }

            // Vertical neighbor (i, j + 1)
            if (j + 1 < nz) {
                const uint32_t down = getIdx(i, j + 1);
                Real rest = (m_particles[current].position - m_particles[down].position).length();
                m_distanceConstraints.push_back({current, down, rest, m_desc.structuralCompliance, 0.0f});
            }
        }
    }

    // 3. Shear distance constraints (Diagonals)
    for (uint32_t j = 0; j < nz - 1; ++j) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            const uint32_t p00 = getIdx(i, j);
            const uint32_t p10 = getIdx(i + 1, j);
            const uint32_t p01 = getIdx(i, j + 1);
            const uint32_t p11 = getIdx(i + 1, j + 1);

            Real rest1 = (m_particles[p00].position - m_particles[p11].position).length();
            m_distanceConstraints.push_back({p00, p11, rest1, m_desc.shearCompliance, 0.0f});

            Real rest2 = (m_particles[p10].position - m_particles[p01].position).length();
            m_distanceConstraints.push_back({p10, p01, rest2, m_desc.shearCompliance, 0.0f});
        }
    }

    // 4. Bending constraints (2-hops over horizontal and vertical)
    for (uint32_t j = 0; j < nz; ++j) {
        for (uint32_t i = 0; i < nx; ++i) {
            const uint32_t current = getIdx(i, j);

            if (i + 2 < nx) {
                const uint32_t p2 = getIdx(i + 2, j);
                Real rest = (m_particles[current].position - m_particles[p2].position).length();
                m_bendingConstraints.push_back({current, getIdx(i + 1, j), p2, rest, m_desc.bendingCompliance, 0.0f});
            }

            if (j + 2 < nz) {
                const uint32_t p2 = getIdx(i, j + 2);
                Real rest = (m_particles[current].position - m_particles[p2].position).length();
                m_bendingConstraints.push_back({current, getIdx(i, j + 1), p2, rest, m_desc.bendingCompliance, 0.0f});
            }
        }
    }

    // 5. Triangle indices for rendering and aerodynamic surface calculations
    for (uint32_t j = 0; j < nz - 1; ++j) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            const uint32_t p00 = getIdx(i, j);
            const uint32_t p10 = getIdx(i + 1, j);
            const uint32_t p01 = getIdx(i, j + 1);
            const uint32_t p11 = getIdx(i + 1, j + 1);

            // Triangle 1
            m_indices.push_back(p00);
            m_indices.push_back(p01);
            m_indices.push_back(p10);

            // Triangle 2
            m_indices.push_back(p10);
            m_indices.push_back(p01);
            m_indices.push_back(p11);
        }
    }

    updateNormals();
}

void ClothSimulator::pinParticle(uint32_t index, bool pinned) {
    if (index < m_particles.size()) {
        m_particles[index].invMass = pinned ? 0.0f : (Real(1.0) / (m_desc.totalMass / static_cast<Real>(m_particles.size())));
    }
}

bool ClothSimulator::isParticlePinned(uint32_t index) const {
    if (index < m_particles.size()) {
        return m_particles[index].isPinned();
    }
    return false;
}

void ClothSimulator::updateNormals() {
    for (auto& p : m_particles) {
        p.normal = Math::Vec3::zero();
    }

    const size_t triCount = m_indices.size() / 3;
    for (size_t t = 0; t < triCount; ++t) {
        const uint32_t i0 = m_indices[t * 3 + 0];
        const uint32_t i1 = m_indices[t * 3 + 1];
        const uint32_t i2 = m_indices[t * 3 + 2];

        const Math::Vec3& v0 = m_particles[i0].position;
        const Math::Vec3& v1 = m_particles[i1].position;
        const Math::Vec3& v2 = m_particles[i2].position;

        const Math::Vec3 triNormal = (v1 - v0).cross(v2 - v0);
        m_particles[i0].normal += triNormal;
        m_particles[i1].normal += triNormal;
        m_particles[i2].normal += triNormal;
    }

    for (auto& p : m_particles) {
        p.normal = p.normal.safeNormalize(Math::Vec3{0.0f, 0.0f, 1.0f});
    }
}

void ClothSimulator::step(Real dt, const Math::Vec3& gravity, const WindField* wind, Real currentTime) {
    if (dt <= Math::Epsilon) return;

    updateNormals();

    // 1. Aerodynamic wind and ambient air drag forces distributed across triangles
    std::vector<Math::Vec3> aeroForces(m_particles.size(), Math::Vec3::zero());
    if (wind || m_desc.airDrag > Math::Epsilon) {
        const size_t triCount = m_indices.size() / 3;
        for (size_t t = 0; t < triCount; ++t) {
            const uint32_t i0 = m_indices[t * 3 + 0];
            const uint32_t i1 = m_indices[t * 3 + 1];
            const uint32_t i2 = m_indices[t * 3 + 2];

            const Math::Vec3& p0 = m_particles[i0].position;
            const Math::Vec3& p1 = m_particles[i1].position;
            const Math::Vec3& p2 = m_particles[i2].position;

            const Math::Vec3 triCentroid = (p0 + p1 + p2) * (Real(1.0) / 3.0f);
            const Math::Vec3 triVel = (m_particles[i0].velocity + m_particles[i1].velocity + m_particles[i2].velocity) * (Real(1.0) / 3.0f);

            const Math::Vec3 cross = (p1 - p0).cross(p2 - p0);
            const Real triArea = cross.length() * 0.5f;
            const Math::Vec3 triNormal = cross.safeNormalize(Math::Vec3{0.0f, 0.0f, 1.0f});

            Math::Vec3 fAero = Math::Vec3::zero();
            if (wind) {
                const Math::Vec3 windVel = wind->sample(triCentroid, currentTime);
                fAero += WindField::computeAerodynamicForce(triVel, windVel, triNormal, triArea);
            }
            if (m_desc.airDrag > Math::Epsilon) {
                // Normal air resistance makes falling cloth billow and fold naturally
                const Real normalVel = triVel.dot(triNormal);
                const Real dragMag = -m_desc.airDrag * normalVel * std::abs(normalVel) * triArea;
                fAero += triNormal * dragMag;
            }

            const Math::Vec3 share = fAero * (Real(1.0) / 3.0f);
            aeroForces[i0] += share;
            aeroForces[i1] += share;
            aeroForces[i2] += share;
        }
    }

    // 2. Substepped XPBD integration + constraint + self-collision solve
    // Substepping keeps per-step displacement smaller than cloth thickness, preventing tunneling.
    constexpr uint32_t subSteps = 4;
    const Real subDt = dt / static_cast<Real>(subSteps);
    const uint32_t itersPerSub = std::max(2u, (m_solverIterations + subSteps - 1) / subSteps);
    const Real perFrameDamp = std::clamp(Real(1.0) - m_desc.damping, Real(0.0), Real(1.0));
    const Real dampingFactor = std::pow(perFrameDamp, Real(1.0) / static_cast<Real>(subSteps));

    for (uint32_t sub = 0; sub < subSteps; ++sub) {
        for (size_t i = 0; i < m_particles.size(); ++i) {
            Particle& p = m_particles[i];
            if (p.isPinned()) continue;

            // Apply gravity and clamped aerodynamic forces (prevents wind blow-away)
            Math::Vec3 aeroAccel = aeroForces[i] * p.invMass;
            constexpr Real maxAeroAccel = 35.0f;
            const Real aeroLenSq = aeroAccel.lengthSquared();
            if (aeroLenSq > maxAeroAccel * maxAeroAccel) {
                aeroAccel = aeroAccel * (maxAeroAccel / std::sqrt(aeroLenSq));
            }
            const Math::Vec3 totalAccel = gravity + aeroAccel;
            p.velocity += totalAccel * subDt;

            // Save previous position
            p.prevPosition = p.position;
            // Position predictor
            p.position += p.velocity * subDt;
        }

        // Reset Lagrange multipliers for sub-step
        for (auto& c : m_distanceConstraints) c.lambda = 0.0f;
        for (auto& b : m_bendingConstraints) b.lambda = 0.0f;

        // Iterative XPBD constraint solve
        for (uint32_t iter = 0; iter < itersPerSub; ++iter) {
            for (auto& c : m_distanceConstraints) {
                c.solve(m_particles, subDt);
            }
            for (auto& b : m_bendingConstraints) {
                b.solve(m_particles, subDt);
            }
            if (m_desc.selfCollision) {
                solveSelfCollisions();
            }
            solveCollisions();
        }

        // Update velocity and apply damping
        for (auto& p : m_particles) {
            if (p.isPinned()) {
                p.velocity = Math::Vec3::zero();
                continue;
            }

            p.velocity = ((p.position - p.prevPosition) / subDt) * dampingFactor;
        }
    }

    updateNormals();
}

void ClothSimulator::solveCollisions() {
    constexpr Real clothThickness = 0.02f;
    const Real tangentialKeep = std::clamp(Real(1.0) - m_desc.friction, Real(0.0), Real(1.0));

    auto applyFriction = [tangentialKeep](Particle& p, const Math::Vec3& normal) {
        const Math::Vec3 disp = p.position - p.prevPosition;
        const Math::Vec3 normalDisp = normal * disp.dot(normal);
        const Math::Vec3 tangentDisp = disp - normalDisp;
        // Dampen tangential slip to prevent cloth from sliding flat like ice
        p.position = p.prevPosition + normalDisp + tangentDisp * tangentialKeep;
    };

    for (auto& p : m_particles) {
        if (p.isPinned()) continue;

        // Ground plane collision
        if (m_groundCollision && p.position.y < (m_groundY + clothThickness)) {
            p.position.y = m_groundY + clothThickness;
            applyFriction(p, Math::Vec3::up());
        }

        // Sphere colliders
        for (const auto& sphere : m_sphereColliders) {
            const Math::Vec3 diff = p.position - sphere.center;
            const Real dist = diff.length();
            const Real targetRadius = sphere.radius + clothThickness;
            if (dist < targetRadius && dist > Math::Epsilon) {
                const Math::Vec3 n = diff / dist;
                p.position = sphere.center + n * targetRadius;
                applyFriction(p, n);
            }
        }

        // Box colliders
        for (const auto& box : m_boxColliders) {
            const Math::Vec3 local = p.position - box.center;
            const Math::Vec3 extents = box.halfExtents + Math::Vec3{clothThickness};

            if (std::abs(local.x) < extents.x &&
                std::abs(local.y) < extents.y &&
                std::abs(local.z) < extents.z)
            {
                // Push out along minimum penetration axis
                const Real dx = extents.x - std::abs(local.x);
                const Real dy = extents.y - std::abs(local.y);
                const Real dz = extents.z - std::abs(local.z);

                Math::Vec3 n = Math::Vec3::up();
                if (dx < dy && dx < dz) {
                    const Real s = (local.x > 0 ? Real(1.0) : Real(-1.0));
                    p.position.x = box.center.x + s * extents.x;
                    n = Math::Vec3{s, 0.0f, 0.0f};
                } else if (dy < dz) {
                    const Real s = (local.y > 0 ? Real(1.0) : Real(-1.0));
                    p.position.y = box.center.y + s * extents.y;
                    n = Math::Vec3{0.0f, s, 0.0f};
                } else {
                    const Real s = (local.z > 0 ? Real(1.0) : Real(-1.0));
                    p.position.z = box.center.z + s * extents.z;
                    n = Math::Vec3{0.0f, 0.0f, s};
                }
                applyFriction(p, n);
            }
        }
    }
}

void ClothSimulator::solveSelfCollisions() {
    const uint32_t nx = std::max(2u, m_desc.resolutionX);
    const uint32_t nz = std::max(2u, m_desc.resolutionZ);
    const Real dx = m_desc.width / static_cast<Real>(nx - 1);
    const Real dz = m_desc.height / static_cast<Real>(nz - 1);
    const Real minSpacing = std::min(dx, dz);
    const Real vtThickness = std::min(m_desc.selfCollisionThickness, minSpacing * Real(0.45));
    const Real ppThickness = std::max(vtThickness, minSpacing * Real(0.70));
    if (vtThickness <= Math::Epsilon || m_particles.empty()) return;

    auto hashCell = [](int32_t cx, int32_t cy, int32_t cz) -> uint64_t {
        uint64_t h = static_cast<uint64_t>(cx) * 73856093ULL;
        h ^= static_cast<uint64_t>(cy) * 19349663ULL;
        h ^= static_cast<uint64_t>(cz) * 83492791ULL;
        return h;
    };

    const uint32_t count = static_cast<uint32_t>(m_particles.size());

    // 1. Particle-particle repulsion (covers 2-hop folding at ~0.7 * spacing)
    {
        const Real ppSq = ppThickness * ppThickness;
        const Real cellSize = ppThickness * Real(2.0);
        const Real invCell = Real(1.0) / cellSize;

        static thread_local CellHash grid;
        grid.begin(count);
        for (uint32_t idx = 0; idx < count; ++idx) {
            const auto& pos = m_particles[idx].position;
            grid.insert(hashCell(
                static_cast<int32_t>(std::floor(pos.x * invCell)),
                static_cast<int32_t>(std::floor(pos.y * invCell)),
                static_cast<int32_t>(std::floor(pos.z * invCell))), idx);
        }

        for (uint32_t a = 0; a < count; ++a) {
            Particle& pA = m_particles[a];
            const int32_t ax = static_cast<int32_t>(a % nx);
            const int32_t az = static_cast<int32_t>(a / nx);

            const int32_t cx = static_cast<int32_t>(std::floor(pA.position.x * invCell));
            const int32_t cy = static_cast<int32_t>(std::floor(pA.position.y * invCell));
            const int32_t cz = static_cast<int32_t>(std::floor(pA.position.z * invCell));

            for (int32_t oz = -1; oz <= 1; ++oz) {
                for (int32_t oy = -1; oy <= 1; ++oy) {
                    for (int32_t ox = -1; ox <= 1; ++ox) {
                        grid.ForCell(hashCell(cx + ox, cy + oy, cz + oz), [&](uint32_t b) {
                            if (b <= a) return;
                            const int32_t bx = static_cast<int32_t>(b % nx);
                            const int32_t bz = static_cast<int32_t>(b / nx);
                            if (std::abs(ax - bx) <= 1 && std::abs(az - bz) <= 1) return;

                            Particle& pB = m_particles[b];
                            const Real wSum = pA.invMass + pB.invMass;
                            if (wSum <= Math::Epsilon) return;

                            const Math::Vec3 delta = pA.position - pB.position;
                            const Real distSq = delta.lengthSquared();
                            if (distSq >= ppSq || distSq <= Math::Epsilon) return;

                            const Real dist = std::sqrt(distSq);
                            const Real push = (ppThickness - dist) / wSum;
                            const Math::Vec3 dir = delta / dist;

                            pA.position += dir * (push * pA.invMass);
                            pB.position -= dir * (push * pB.invMass);
                        });
                    }
                }
            }
        }
    }

    // 2. Vertex-triangle proximity repulsion (prevents vertices from tunneling through triangle faces)
    {
        auto closestPointOnTri = [](const Math::Vec3& p,
                                    const Math::Vec3& a, const Math::Vec3& b, const Math::Vec3& c,
                                    Real& outU, Real& outV, Real& outW) -> Math::Vec3 {
            const Math::Vec3 ab = b - a;
            const Math::Vec3 ac = c - a;
            const Math::Vec3 ap = p - a;
            const Real d1 = ab.dot(ap);
            const Real d2 = ac.dot(ap);
            if (d1 <= Real(0.0) && d2 <= Real(0.0)) {
                outU = 1.0f; outV = 0.0f; outW = 0.0f;
                return a;
            }
            const Math::Vec3 bp = p - b;
            const Real d3 = ab.dot(bp);
            const Real d4 = ac.dot(bp);
            if (d3 >= Real(0.0) && d4 <= d3) {
                outU = 0.0f; outV = 1.0f; outW = 0.0f;
                return b;
            }
            const Real vc = d1 * d4 - d3 * d2;
            if (vc <= Real(0.0) && d1 >= Real(0.0) && d3 <= Real(0.0)) {
                const Real v = d1 / (d1 - d3);
                outU = Real(1.0) - v; outV = v; outW = 0.0f;
                return a + ab * v;
            }
            const Math::Vec3 cp = p - c;
            const Real d5 = ab.dot(cp);
            const Real d6 = ac.dot(cp);
            if (d6 >= Real(0.0) && d5 <= d6) {
                outU = 0.0f; outV = 0.0f; outW = 1.0f;
                return c;
            }
            const Real vb = d5 * d2 - d1 * d6;
            if (vb <= Real(0.0) && d2 >= Real(0.0) && d6 <= Real(0.0)) {
                const Real w = d2 / (d2 - d6);
                outU = Real(1.0) - w; outV = 0.0f; outW = w;
                return a + ac * w;
            }
            const Real va = d3 * d6 - d5 * d4;
            if (va <= Real(0.0) && (d4 - d3) >= Real(0.0) && (d5 - d6) >= Real(0.0)) {
                const Real w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
                outU = 0.0f; outV = Real(1.0) - w; outW = w;
                return b + (c - b) * w;
            }
            const Real denom = Real(1.0) / (va + vb + vc);
            const Real v = vb * denom;
            const Real w = vc * denom;
            outU = Real(1.0) - v - w; outV = v; outW = w;
            return a + ab * v + ac * w;
        };

        const Real vtSq = vtThickness * vtThickness;
        const Real cellSize = std::max(minSpacing * Real(1.25), vtThickness * Real(2.0));
        const Real invCell = Real(1.0) / cellSize;

        static thread_local CellHash triGrid;
        const uint32_t triCount = static_cast<uint32_t>(m_indices.size() / 3);
        triGrid.begin(triCount * 4u);

        for (uint32_t t = 0; t < triCount; ++t) {
            const Math::Vec3& p0 = m_particles[m_indices[t * 3 + 0]].position;
            const Math::Vec3& p1 = m_particles[m_indices[t * 3 + 1]].position;
            const Math::Vec3& p2 = m_particles[m_indices[t * 3 + 2]].position;

            const Math::Vec3 minB = p0.min(p1).min(p2) - Math::Vec3{vtThickness};
            const Math::Vec3 maxB = p0.max(p1).max(p2) + Math::Vec3{vtThickness};

            const int32_t x0 = static_cast<int32_t>(std::floor(minB.x * invCell));
            const int32_t y0 = static_cast<int32_t>(std::floor(minB.y * invCell));
            const int32_t z0 = static_cast<int32_t>(std::floor(minB.z * invCell));
            const int32_t x1 = static_cast<int32_t>(std::floor(maxB.x * invCell));
            const int32_t y1 = static_cast<int32_t>(std::floor(maxB.y * invCell));
            const int32_t z1 = static_cast<int32_t>(std::floor(maxB.z * invCell));

            for (int32_t cz = z0; cz <= z1; ++cz) {
                for (int32_t cy = y0; cy <= y1; ++cy) {
                    for (int32_t cx = x0; cx <= x1; ++cx) {
                        triGrid.insert(hashCell(cx, cy, cz), t);
                    }
                }
            }
        }

        auto is1Ring = [nx](uint32_t a, uint32_t b) {
            const int32_t ax = static_cast<int32_t>(a % nx);
            const int32_t az = static_cast<int32_t>(a / nx);
            const int32_t bx = static_cast<int32_t>(b % nx);
            const int32_t bz = static_cast<int32_t>(b / nx);
            return std::abs(ax - bx) <= 1 && std::abs(az - bz) <= 1;
        };

        for (uint32_t pIdx = 0; pIdx < count; ++pIdx) {
            Particle& p = m_particles[pIdx];
            const int32_t cx = static_cast<int32_t>(std::floor(p.position.x * invCell));
            const int32_t cy = static_cast<int32_t>(std::floor(p.position.y * invCell));
            const int32_t cz = static_cast<int32_t>(std::floor(p.position.z * invCell));

            triGrid.ForCell(hashCell(cx, cy, cz), [&](uint32_t t) {
                const uint32_t i0 = m_indices[t * 3 + 0];
                const uint32_t i1 = m_indices[t * 3 + 1];
                const uint32_t i2 = m_indices[t * 3 + 2];

                if (is1Ring(pIdx, i0) || is1Ring(pIdx, i1) || is1Ring(pIdx, i2)) return;

                Particle& v0 = m_particles[i0];
                Particle& v1 = m_particles[i1];
                Particle& v2 = m_particles[i2];

                Real u = 0.0f, v = 0.0f, w = 0.0f;
                const Math::Vec3 q = closestPointOnTri(p.position, v0.position, v1.position, v2.position, u, v, w);
                const Math::Vec3 delta = p.position - q;
                const Real distSq = delta.lengthSquared();
                if (distSq >= vtSq || distSq <= Math::Epsilon) return;

                const Real dist = std::sqrt(distSq);
                const Real wDenom = p.invMass + u * u * v0.invMass + v * v * v1.invMass + w * w * v2.invMass;
                if (wDenom <= Math::Epsilon) return;

                const Real lambda = (vtThickness - dist) / wDenom;
                const Math::Vec3 dir = delta / dist;

                p.position += dir * (p.invMass * lambda);
                v0.position -= dir * (u * v0.invMass * lambda);
                v1.position -= dir * (v * v1.invMass * lambda);
                v2.position -= dir * (w * v2.invMass * lambda);
            });
        }
    }

    // 3. Edge-edge proximity repulsion (prevents crossing edges from scissoring through each other)
    {
        auto closestPointsOnSegments = [](const Math::Vec3& p1, const Math::Vec3& q1,
                                          const Math::Vec3& p2, const Math::Vec3& q2,
                                          Real& outS, Real& outT) {
            const Math::Vec3 d1 = q1 - p1;
            const Math::Vec3 d2 = q2 - p2;
            const Math::Vec3 r = p1 - p2;
            const Real a = d1.dot(d1);
            const Real e = d2.dot(d2);
            const Real f = d2.dot(r);

            if (a <= Math::Epsilon && e <= Math::Epsilon) {
                outS = 0.0f; outT = 0.0f;
                return;
            }
            if (a <= Math::Epsilon) {
                outS = 0.0f;
                outT = std::clamp(f / e, Real(0.0), Real(1.0));
            } else {
                const Real c = d1.dot(r);
                if (e <= Math::Epsilon) {
                    outT = 0.0f;
                    outS = std::clamp(-c / a, Real(0.0), Real(1.0));
                } else {
                    const Real b = d1.dot(d2);
                    const Real denom = a * e - b * b;
                    if (denom != Real(0.0)) {
                        outS = std::clamp((b * f - c * e) / denom, Real(0.0), Real(1.0));
                    } else {
                        outS = 0.0f;
                    }
                    outT = (b * outS + f) / e;
                    if (outT < Real(0.0)) {
                        outT = 0.0f;
                        outS = std::clamp(-c / a, Real(0.0), Real(1.0));
                    } else if (outT > Real(1.0)) {
                        outT = 1.0f;
                        outS = std::clamp((b - c) / a, Real(0.0), Real(1.0));
                    }
                }
            }
        };

        const uint32_t structuralCount = std::min(
            static_cast<uint32_t>((nx - 1) * nz + nx * (nz - 1)),
            static_cast<uint32_t>(m_distanceConstraints.size()));
        const Real eeThickness = vtThickness;
        const Real eeSq = eeThickness * eeThickness;
        const Real cellSize = std::max(minSpacing * Real(1.25), eeThickness * Real(2.0));
        const Real invCell = Real(1.0) / cellSize;

        static thread_local CellHash edgeGrid;
        edgeGrid.begin(structuralCount * 4u);

        for (uint32_t e = 0; e < structuralCount; ++e) {
            const auto& dc = m_distanceConstraints[e];
            const Math::Vec3& a = m_particles[dc.particleA].position;
            const Math::Vec3& b = m_particles[dc.particleB].position;
            const Math::Vec3 minB = a.min(b) - Math::Vec3{eeThickness};
            const Math::Vec3 maxB = a.max(b) + Math::Vec3{eeThickness};

            const int32_t x0 = static_cast<int32_t>(std::floor(minB.x * invCell));
            const int32_t y0 = static_cast<int32_t>(std::floor(minB.y * invCell));
            const int32_t z0 = static_cast<int32_t>(std::floor(minB.z * invCell));
            const int32_t x1 = static_cast<int32_t>(std::floor(maxB.x * invCell));
            const int32_t y1 = static_cast<int32_t>(std::floor(maxB.y * invCell));
            const int32_t z1 = static_cast<int32_t>(std::floor(maxB.z * invCell));

            for (int32_t cz = z0; cz <= z1; ++cz) {
                for (int32_t cy = y0; cy <= y1; ++cy) {
                    for (int32_t cx = x0; cx <= x1; ++cx) {
                        edgeGrid.insert(hashCell(cx, cy, cz), e);
                    }
                }
            }
        }

        auto is1Ring = [nx](uint32_t a, uint32_t b) {
            const int32_t ax = static_cast<int32_t>(a % nx);
            const int32_t az = static_cast<int32_t>(a / nx);
            const int32_t bx = static_cast<int32_t>(b % nx);
            const int32_t bz = static_cast<int32_t>(b / nx);
            return std::abs(ax - bx) <= 1 && std::abs(az - bz) <= 1;
        };

        static thread_local std::vector<uint32_t> bucket;
        for (uint32_t slot = 0; slot < edgeGrid.TableSize(); ++slot) {
            if (!edgeGrid.SlotOccupied(slot)) continue;
            bucket.clear();
            edgeGrid.ForSlotItems(slot, [&](uint32_t e) { bucket.push_back(e); });
            const size_t n = bucket.size();
            for (size_t i = 0; i < n; ++i) {
                const uint32_t e1 = bucket[i];
                const auto& c1 = m_distanceConstraints[e1];
                for (size_t j = i + 1; j < n; ++j) {
                    const uint32_t e2 = bucket[j];
                    const auto& c2 = m_distanceConstraints[e2];

                    if (is1Ring(c1.particleA, c2.particleA) || is1Ring(c1.particleA, c2.particleB) ||
                        is1Ring(c1.particleB, c2.particleA) || is1Ring(c1.particleB, c2.particleB)) {
                        continue;
                    }

                    Particle& a1 = m_particles[c1.particleA];
                    Particle& b1 = m_particles[c1.particleB];
                    Particle& a2 = m_particles[c2.particleA];
                    Particle& b2 = m_particles[c2.particleB];

                    Real s = 0.0f, t = 0.0f;
                    closestPointsOnSegments(a1.position, b1.position, a2.position, b2.position, s, t);
                    const Math::Vec3 p1 = a1.position + (b1.position - a1.position) * s;
                    const Math::Vec3 p2 = a2.position + (b2.position - a2.position) * t;
                    const Math::Vec3 delta = p1 - p2;
                    const Real distSq = delta.lengthSquared();
                    if (distSq >= eeSq || distSq <= Math::Epsilon) continue;

                    const Real dist = std::sqrt(distSq);
                    const Real w1a = (Real(1.0) - s) * (Real(1.0) - s) * a1.invMass;
                    const Real w1b = s * s * b1.invMass;
                    const Real w2a = (Real(1.0) - t) * (Real(1.0) - t) * a2.invMass;
                    const Real w2b = t * t * b2.invMass;
                    const Real wDenom = w1a + w1b + w2a + w2b;
                    if (wDenom <= Math::Epsilon) continue;

                    const Real lambda = (eeThickness - dist) / wDenom;
                    const Math::Vec3 dir = delta / dist;

                    a1.position += dir * ((Real(1.0) - s) * a1.invMass * lambda);
                    b1.position += dir * (s * b1.invMass * lambda);
                    a2.position -= dir * ((Real(1.0) - t) * a2.invMass * lambda);
                    b2.position -= dir * (t * b2.invMass * lambda);
                }
            }
        }
    }
}

void ClothSimulator::setBendingCompliance(Real compliance) noexcept {
    m_desc.bendingCompliance = std::max(Real(0.0), compliance);
    for (auto& b : m_bendingConstraints) {
        b.compliance = m_desc.bendingCompliance;
    }
}

void ClothSimulator::setStructuralCompliance(Real compliance) noexcept {
    m_desc.structuralCompliance = std::max(Real(0.0), compliance);
    // Update structural constraints (first pass in generateMesh)
    const uint32_t nx = std::max(2u, m_desc.resolutionX);
    const uint32_t nz = std::max(2u, m_desc.resolutionZ);
    const size_t structuralCount = static_cast<size_t>((nx - 1) * nz + nx * (nz - 1));
    const size_t limit = std::min(structuralCount, m_distanceConstraints.size());
    for (size_t i = 0; i < limit; ++i) {
        m_distanceConstraints[i].compliance = m_desc.structuralCompliance;
    }
}

Math::Vec3 ClothSimulator::computeCenterOfMass() const noexcept {
    if (m_particles.empty()) return Math::Vec3::zero();
    Math::Vec3 com = Math::Vec3::zero();
    for (const auto& p : m_particles) {
        com += p.position;
    }
    return com * (Real(1.0) / static_cast<Real>(m_particles.size()));
}

Math::AABB ClothSimulator::computeAABB() const noexcept {
    if (m_particles.empty()) return Math::AABB{Math::Vec3::zero(), Math::Vec3::zero()};
    Math::Vec3 minP = m_particles[0].position;
    Math::Vec3 maxP = minP;
    for (const auto& p : m_particles) {
        minP = minP.min(p.position);
        maxP = maxP.max(p.position);
    }
    return Math::AABB{minP, maxP};
}

void ClothSimulator::extractRenderMesh(
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    outPositions.resize(m_particles.size());
    outNormals.resize(m_particles.size());
    for (size_t i = 0; i < m_particles.size(); ++i) {
        outPositions[i] = m_particles[i].position;
        outNormals[i] = m_particles[i].normal;
    }
    outIndices = m_indices;
}

} // namespace Luma::CRXSH::Particles

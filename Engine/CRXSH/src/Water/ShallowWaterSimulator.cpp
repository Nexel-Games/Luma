#include <Luma/CRXSH/Water/ShallowWaterSimulator.hpp>
#include <algorithm>

namespace Luma::CRXSH::Water {

ShallowWaterSimulator::ShallowWaterSimulator(const ShallowWaterDesc& desc) {
    reset(desc);
}

void ShallowWaterSimulator::reset(const ShallowWaterDesc& desc) {
    m_desc = desc;
    const uint32_t nx = std::max(4u, m_desc.resolutionX);
    const uint32_t nz = std::max(4u, m_desc.resolutionZ);
    m_desc.resolutionX = nx;
    m_desc.resolutionZ = nz;

    m_dx = m_desc.domainSizeX / static_cast<Real>(nx - 1);
    m_dz = m_desc.domainSizeZ / static_cast<Real>(nz - 1);

    const size_t totalCells = static_cast<size_t>(nx) * nz;
    m_height.assign(totalCells, m_desc.baseWaterHeight);
    m_velocity.assign(totalCells, 0.0f);
    m_normals.assign(totalCells, Math::Vec3::up());

    // Build index buffer for rendering
    m_indices.clear();
    auto getIdx = [nx](uint32_t i, uint32_t j) { return j * nx + i; };

    for (uint32_t j = 0; j < nz - 1; ++j) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            uint32_t p00 = getIdx(i, j);
            uint32_t p10 = getIdx(i + 1, j);
            uint32_t p01 = getIdx(i, j + 1);
            uint32_t p11 = getIdx(i + 1, j + 1);

            m_indices.push_back(p00);
            m_indices.push_back(p01);
            m_indices.push_back(p10);

            m_indices.push_back(p10);
            m_indices.push_back(p01);
            m_indices.push_back(p11);
        }
    }
}

void ShallowWaterSimulator::worldToGrid(const Math::Vec3& worldPos, int32_t& outI, int32_t& outJ) const noexcept {
    const Real minX = m_desc.origin.x - m_desc.domainSizeX * 0.5f;
    const Real minZ = m_desc.origin.z - m_desc.domainSizeZ * 0.5f;

    outI = static_cast<int32_t>(std::round((worldPos.x - minX) / m_dx));
    outJ = static_cast<int32_t>(std::round((worldPos.z - minZ) / m_dz));
}

void ShallowWaterSimulator::injectImpulse(const Math::Vec3& worldPos, Real radius, Real strength) {
    if (radius <= Math::Epsilon) return;

    int32_t centerI, centerJ;
    worldToGrid(worldPos, centerI, centerJ);

    const int32_t gridRadius = static_cast<int32_t>(std::ceil(radius / std::min(m_dx, m_dz)));
    const Real twoSigmaSq = Real(2.0) * (radius * 0.5f) * (radius * 0.5f);

    const int32_t nx = static_cast<int32_t>(m_desc.resolutionX);
    const int32_t nz = static_cast<int32_t>(m_desc.resolutionZ);

    for (int32_t dj = -gridRadius; dj <= gridRadius; ++dj) {
        int32_t j = centerJ + dj;
        if (j < 1 || j >= nz - 1) continue;

        for (int32_t di = -gridRadius; di <= gridRadius; ++di) {
            int32_t i = centerI + di;
            if (i < 1 || i >= nx - 1) continue;

            Real rx = di * m_dx;
            Real rz = dj * m_dz;
            Real distSq = rx * rx + rz * rz;
            if (distSq <= radius * radius) {
                Real factor = std::exp(-distSq / twoSigmaSq);
                m_velocity[getIndex(i, j)] += strength * factor;
            }
        }
    }
}

void ShallowWaterSimulator::injectWake(const Math::Vec3& worldPos, const Math::Vec3& velocity, Real radius, Real strength) {
    Real speed = velocity.length();
    if (speed < 0.1f) return;

    // Wake is proportional to speed and pushes water out along movement direction
    injectImpulse(worldPos, radius, strength * speed * 0.3f);
}

void ShallowWaterSimulator::step(Real dt) {
    if (dt <= Math::Epsilon) return;

    const uint32_t nx = m_desc.resolutionX;
    const uint32_t nz = m_desc.resolutionZ;
    const Real c = m_desc.waveSpeed;

    // Substepping for CFL condition: dt_sub <= dx / (c * sqrt(2))
    const Real maxDtSub = (std::min(m_dx, m_dz) * Real(0.45)) / c;
    const uint32_t substeps = std::max(1u, static_cast<uint32_t>(std::ceil(dt / maxDtSub)));
    const Real subDt = dt / static_cast<Real>(substeps);

    const Real invDx2 = Real(1.0) / (m_dx * m_dx);
    const Real invDz2 = Real(1.0) / (m_dz * m_dz);
    const Real c2 = c * c;
    const Real dampingMul = std::clamp(Real(1.0) - m_desc.damping * subDt, Real(0.0), Real(1.0));

    for (uint32_t stepIdx = 0; stepIdx < substeps; ++stepIdx) {
        // Update velocity via 2D wave Laplacian
        for (uint32_t j = 1; j < nz - 1; ++j) {
            for (uint32_t i = 1; i < nx - 1; ++i) {
                const size_t idx = getIndex(i, j);
                const Real hCenter = m_height[idx];

                const Real d2x = (m_height[getIndex(i + 1, j)] + m_height[getIndex(i - 1, j)] - Real(2.0) * hCenter) * invDx2;
                const Real d2z = (m_height[getIndex(i, j + 1)] + m_height[getIndex(i, j - 1)] - Real(2.0) * hCenter) * invDz2;
                const Real laplacian = d2x + d2z;

                m_velocity[idx] = (m_velocity[idx] + c2 * subDt * laplacian) * dampingMul;
            }
        }

        // Update height
        for (uint32_t j = 1; j < nz - 1; ++j) {
            for (uint32_t i = 1; i < nx - 1; ++i) {
                const size_t idx = getIndex(i, j);
                m_height[idx] += subDt * m_velocity[idx];
            }
        }

        // Absorbing / reflective boundary clamping at borders
        for (uint32_t i = 0; i < nx; ++i) {
            m_height[getIndex(i, 0)] = m_desc.baseWaterHeight;
            m_height[getIndex(i, nz - 1)] = m_desc.baseWaterHeight;
            m_velocity[getIndex(i, 0)] = 0.0f;
            m_velocity[getIndex(i, nz - 1)] = 0.0f;
        }
        for (uint32_t j = 0; j < nz; ++j) {
            m_height[getIndex(0, j)] = m_desc.baseWaterHeight;
            m_height[getIndex(nx - 1, j)] = m_desc.baseWaterHeight;
            m_velocity[getIndex(0, j)] = 0.0f;
            m_velocity[getIndex(nx - 1, j)] = 0.0f;
        }
    }

    // Recompute surface normals
    const Real twoDx = Real(2.0) * m_dx;
    const Real twoDz = Real(2.0) * m_dz;

    for (uint32_t j = 1; j < nz - 1; ++j) {
        for (uint32_t i = 1; i < nx - 1; ++i) {
            const Real dhDx = (m_height[getIndex(i + 1, j)] - m_height[getIndex(i - 1, j)]) / twoDx;
            const Real dhDz = (m_height[getIndex(i, j + 1)] - m_height[getIndex(i, j - 1)]) / twoDz;

            m_normals[getIndex(i, j)] = Math::Vec3{-dhDx, 1.0f, -dhDz}.safeNormalize(Math::Vec3::up());
        }
    }
}

Real ShallowWaterSimulator::sampleHeight(const Math::Vec3& worldPos, Real time) const noexcept {
    (void)time;
    const Real minX = m_desc.origin.x - m_desc.domainSizeX * 0.5f;
    const Real minZ = m_desc.origin.z - m_desc.domainSizeZ * 0.5f;

    const Real gridX = (worldPos.x - minX) / m_dx;
    const Real gridZ = (worldPos.z - minZ) / m_dz;

    const int32_t nx = static_cast<int32_t>(m_desc.resolutionX);
    const int32_t nz = static_cast<int32_t>(m_desc.resolutionZ);

    if (gridX < 0.0f || gridX >= static_cast<Real>(nx - 1) ||
        gridZ < 0.0f || gridZ >= static_cast<Real>(nz - 1)) {
        return m_desc.baseWaterHeight;
    }

    const int32_t i0 = static_cast<int32_t>(std::floor(gridX));
    const int32_t j0 = static_cast<int32_t>(std::floor(gridZ));
    const int32_t i1 = std::min(i0 + 1, nx - 1);
    const int32_t j1 = std::min(j0 + 1, nz - 1);

    const Real tx = gridX - static_cast<Real>(i0);
    const Real tz = gridZ - static_cast<Real>(j0);

    const Real h00 = m_height[getIndex(i0, j0)];
    const Real h10 = m_height[getIndex(i1, j0)];
    const Real h01 = m_height[getIndex(i0, j1)];
    const Real h11 = m_height[getIndex(i1, j1)];

    return (Real(1.0) - tx) * ((Real(1.0) - tz) * h00 + tz * h01) +
           tx * ((Real(1.0) - tz) * h10 + tz * h11);
}

Math::Vec3 ShallowWaterSimulator::sampleNormal(const Math::Vec3& worldPos, Real time) const noexcept {
    (void)time;
    int32_t i, j;
    worldToGrid(worldPos, i, j);
    i = std::clamp(i, 0, static_cast<int32_t>(m_desc.resolutionX - 1));
    j = std::clamp(j, 0, static_cast<int32_t>(m_desc.resolutionZ - 1));

    return m_normals[getIndex(i, j)];
}

Math::Vec3 ShallowWaterSimulator::sampleVelocity(const Math::Vec3& worldPos, Real time) const noexcept {
    (void)time;
    int32_t i, j;
    worldToGrid(worldPos, i, j);
    i = std::clamp(i, 0, static_cast<int32_t>(m_desc.resolutionX - 1));
    j = std::clamp(j, 0, static_cast<int32_t>(m_desc.resolutionZ - 1));

    return Math::Vec3{0.0f, m_velocity[getIndex(i, j)], 0.0f};
}

Real ShallowWaterSimulator::getAverageWaveEnergy() const noexcept {
    Real energy = 0.0f;
    for (size_t i = 0; i < m_height.size(); ++i) {
        Real dh = m_height[i] - m_desc.baseWaterHeight;
        Real v = m_velocity[i];
        energy += (dh * dh + v * v);
    }
    return energy / static_cast<Real>(m_height.size());
}

void ShallowWaterSimulator::extractRenderMesh(
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    const uint32_t nx = m_desc.resolutionX;
    const uint32_t nz = m_desc.resolutionZ;
    const size_t total = static_cast<size_t>(nx) * nz;

    outPositions.resize(total);
    outNormals.resize(total);

    const Real minX = m_desc.origin.x - m_desc.domainSizeX * 0.5f;
    const Real minZ = m_desc.origin.z - m_desc.domainSizeZ * 0.5f;

    for (uint32_t j = 0; j < nz; ++j) {
        Real z = minZ + static_cast<Real>(j) * m_dz;
        for (uint32_t i = 0; i < nx; ++i) {
            Real x = minX + static_cast<Real>(i) * m_dx;
            const size_t idx = getIndex(i, j);

            outPositions[idx] = Math::Vec3{x, m_height[idx], z};
            outNormals[idx] = m_normals[idx];
        }
    }

    outIndices = m_indices;
}

} // namespace Luma::CRXSH::Water

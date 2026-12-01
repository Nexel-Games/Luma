#include <Luma/CRXSH/Water/GerstnerWaveField.hpp>
#include <algorithm>

namespace Luma::CRXSH::Water {

GerstnerWaveField::GerstnerWaveField(const GerstnerFieldDesc& desc) {
    setDesc(desc);
}

void GerstnerWaveField::setDesc(const GerstnerFieldDesc& desc) {
    m_desc = desc;
    recomputeInternalWaves();
}

void GerstnerWaveField::recomputeInternalWaves() {
    m_internalWaves.clear();
    const Real g = m_desc.gravity > Math::Epsilon ? m_desc.gravity : Real(9.81);

    for (const auto& w : m_desc.waves) {
        if (w.wavelength <= Math::Epsilon || w.amplitude <= Math::Epsilon) continue;

        InternalWave iw;
        Real len = std::sqrt(w.direction.x * w.direction.x + w.direction.y * w.direction.y);
        if (len > Math::Epsilon) {
            iw.dir = Math::Vec2{w.direction.x / len, w.direction.y / len};
        } else {
            iw.dir = Math::Vec2{1.0f, 0.0f};
        }

        iw.amplitude = w.amplitude;
        iw.k = Real(2.0 * Math::Pi) / w.wavelength;

        if (w.speed > Math::Epsilon) {
            iw.omega = w.speed * iw.k;
        } else {
            iw.omega = std::sqrt(g * iw.k);
        }

        Real q = std::clamp(w.steepness, Real(0.0), Real(1.0));
        iw.qA = (q / (iw.k * static_cast<Real>(std::max<size_t>(1, m_desc.waves.size())))) * iw.amplitude;
        // Keep within physical non-looping limit
        if (iw.qA * iw.k > Real(0.8)) {
            iw.qA = Real(0.8) / iw.k;
        }

        m_internalWaves.push_back(iw);
    }
}

GerstnerWaveField GerstnerWaveField::createCalmLake(Real baseHeight) {
    GerstnerFieldDesc desc;
    desc.baseWaterHeight = baseHeight;
    desc.waves = {
        {Math::Vec2{1.0f, 0.2f}, 0.15f, 6.0f, 0.3f, 0.0f},
        {Math::Vec2{-0.3f, 0.9f}, 0.10f, 3.5f, 0.25f, 0.0f},
        {Math::Vec2{0.5f, -0.8f}, 0.08f, 2.0f, 0.2f, 0.0f}
    };
    return GerstnerWaveField(desc);
}

GerstnerWaveField GerstnerWaveField::createChoppyOcean(Real baseHeight) {
    GerstnerFieldDesc desc;
    desc.baseWaterHeight = baseHeight;
    desc.waves = {
        {Math::Vec2{1.0f, 0.1f}, 0.6f, 16.0f, 0.65f, 0.0f},
        {Math::Vec2{0.7f, 0.7f}, 0.4f, 10.0f, 0.55f, 0.0f},
        {Math::Vec2{-0.2f, 1.0f}, 0.25f, 5.0f, 0.5f, 0.0f},
        {Math::Vec2{0.4f, -0.9f}, 0.15f, 3.0f, 0.4f, 0.0f}
    };
    return GerstnerWaveField(desc);
}

GerstnerWaveField GerstnerWaveField::createStorm(Real baseHeight) {
    GerstnerFieldDesc desc;
    desc.baseWaterHeight = baseHeight;
    desc.waves = {
        {Math::Vec2{0.9f, 0.3f}, 1.6f, 30.0f, 0.75f, 0.0f},
        {Math::Vec2{0.6f, 0.8f}, 1.1f, 18.0f, 0.70f, 0.0f},
        {Math::Vec2{-0.4f, 0.9f}, 0.7f, 11.0f, 0.60f, 0.0f},
        {Math::Vec2{0.8f, -0.5f}, 0.4f, 6.0f, 0.50f, 0.0f}
    };
    return GerstnerWaveField(desc);
}

Real GerstnerWaveField::sampleHeight(const Math::Vec3& worldPos, Real time) const noexcept {
    Real height = m_desc.baseWaterHeight;
    for (const auto& w : m_internalWaves) {
        Real phase = w.k * (w.dir.x * worldPos.x + w.dir.y * worldPos.z) - w.omega * time;
        height += w.amplitude * std::sin(phase);
    }
    return height;
}

Math::Vec3 GerstnerWaveField::sampleNormal(const Math::Vec3& worldPos, Real time) const noexcept {
    Real nx = 0.0f;
    Real nz = 0.0f;
    Real ny = 1.0f;

    for (const auto& w : m_internalWaves) {
        Real phase = w.k * (w.dir.x * worldPos.x + w.dir.y * worldPos.z) - w.omega * time;
        Real cosP = std::cos(phase);
        Real sinP = std::sin(phase);

        nx -= w.k * w.amplitude * w.dir.x * cosP;
        nz -= w.k * w.amplitude * w.dir.y * cosP;
        ny -= w.k * w.qA * sinP;
    }

    return Math::Vec3{nx, ny, nz}.safeNormalize(Math::Vec3::up());
}

Math::Vec3 GerstnerWaveField::sampleVelocity(const Math::Vec3& worldPos, Real time) const noexcept {
    Real vx = 0.0f;
    Real vy = 0.0f;
    Real vz = 0.0f;

    for (const auto& w : m_internalWaves) {
        Real phase = w.k * (w.dir.x * worldPos.x + w.dir.y * worldPos.z) - w.omega * time;
        Real cosP = std::cos(phase);
        Real sinP = std::sin(phase);

        vx += w.omega * w.qA * w.dir.x * sinP;
        vz += w.omega * w.qA * w.dir.y * sinP;
        vy += -w.omega * w.amplitude * cosP;
    }

    return Math::Vec3{vx, vy, vz};
}

Math::Vec3 GerstnerWaveField::sampleDisplacedPoint(const Math::Vec3& worldPos, Real time) const noexcept {
    Real dx = 0.0f;
    Real dz = 0.0f;
    Real y = m_desc.baseWaterHeight;

    for (const auto& w : m_internalWaves) {
        Real phase = w.k * (w.dir.x * worldPos.x + w.dir.y * worldPos.z) - w.omega * time;
        Real cosP = std::cos(phase);
        Real sinP = std::sin(phase);

        dx += w.qA * w.dir.x * cosP;
        dz += w.qA * w.dir.y * cosP;
        y += w.amplitude * sinP;
    }

    return Math::Vec3{worldPos.x + dx, y, worldPos.z + dz};
}

void GerstnerWaveField::generateOceanMesh(
    Real minX, Real minZ, Real maxX, Real maxZ,
    uint32_t resolutionX, uint32_t resolutionZ,
    Real time,
    std::vector<Math::Vec3>& outPositions,
    std::vector<Math::Vec3>& outNormals,
    std::vector<uint32_t>& outIndices) const
{
    const uint32_t nx = std::max(2u, resolutionX);
    const uint32_t nz = std::max(2u, resolutionZ);
    const uint32_t vertexCount = nx * nz;

    outPositions.resize(vertexCount);
    outNormals.resize(vertexCount);
    outIndices.clear();

    const Real dx = (maxX - minX) / static_cast<Real>(nx - 1);
    const Real dz = (maxZ - minZ) / static_cast<Real>(nz - 1);

    for (uint32_t j = 0; j < nz; ++j) {
        Real z = minZ + static_cast<Real>(j) * dz;
        for (uint32_t i = 0; i < nx; ++i) {
            Real x = minX + static_cast<Real>(i) * dx;
            const uint32_t idx = j * nx + i;

            Math::Vec3 undisplaced{x, 0.0f, z};
            outPositions[idx] = sampleDisplacedPoint(undisplaced, time);
            outNormals[idx] = sampleNormal(undisplaced, time);
        }
    }

    auto getIdx = [nx](uint32_t i, uint32_t j) { return j * nx + i; };

    for (uint32_t j = 0; j < nz - 1; ++j) {
        for (uint32_t i = 0; i < nx - 1; ++i) {
            uint32_t p00 = getIdx(i, j);
            uint32_t p10 = getIdx(i + 1, j);
            uint32_t p01 = getIdx(i, j + 1);
            uint32_t p11 = getIdx(i + 1, j + 1);

            outIndices.push_back(p00);
            outIndices.push_back(p01);
            outIndices.push_back(p10);

            outIndices.push_back(p10);
            outIndices.push_back(p01);
            outIndices.push_back(p11);
        }
    }
}

} // namespace Luma::CRXSH::Water

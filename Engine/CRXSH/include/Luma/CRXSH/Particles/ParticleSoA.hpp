#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <Luma/CRXSH/Particles/XPBDConstraints.hpp>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <limits>

namespace Luma::CRXSH::Particles {

/// Structure-of-Arrays (SoA) layout for particle systems to maximize cache throughput
/// and enable vectorization for thousands of particles.
class LUMA_API ParticleSoA {
public:
    std::vector<Real> posX;
    std::vector<Real> posY;
    std::vector<Real> posZ;

    std::vector<Real> prevX;
    std::vector<Real> prevY;
    std::vector<Real> prevZ;

    std::vector<Real> velX;
    std::vector<Real> velY;
    std::vector<Real> velZ;

    std::vector<Real> invMass;

    void resize(size_t count) {
        posX.resize(count, 0.0f);
        posY.resize(count, 0.0f);
        posZ.resize(count, 0.0f);

        prevX.resize(count, 0.0f);
        prevY.resize(count, 0.0f);
        prevZ.resize(count, 0.0f);

        velX.resize(count, 0.0f);
        velY.resize(count, 0.0f);
        velZ.resize(count, 0.0f);

        invMass.resize(count, 1.0f);
    }

    [[nodiscard]] size_t size() const noexcept { return posX.size(); }
    [[nodiscard]] bool empty() const noexcept { return posX.empty(); }

    void fromAoS(const std::vector<Particle>& particles) {
        const size_t count = particles.size();
        resize(count);
        for (size_t i = 0; i < count; ++i) {
            posX[i] = particles[i].position.x;
            posY[i] = particles[i].position.y;
            posZ[i] = particles[i].position.z;

            prevX[i] = particles[i].prevPosition.x;
            prevY[i] = particles[i].prevPosition.y;
            prevZ[i] = particles[i].prevPosition.z;

            velX[i] = particles[i].velocity.x;
            velY[i] = particles[i].velocity.y;
            velZ[i] = particles[i].velocity.z;

            invMass[i] = particles[i].invMass;
        }
    }

    void toAoS(std::vector<Particle>& outParticles) const {
        const size_t count = posX.size();
        outParticles.resize(count);
        for (size_t i = 0; i < count; ++i) {
            outParticles[i].position = {posX[i], posY[i], posZ[i]};
            outParticles[i].prevPosition = {prevX[i], prevY[i], prevZ[i]};
            outParticles[i].velocity = {velX[i], velY[i], velZ[i]};
            outParticles[i].invMass = invMass[i];
        }
    }

    /// Contiguous Euler / Verlet integration over particles
    void integrate(Real dt, Real gravityY, Real damping = 0.999f) noexcept {
        const size_t count = posX.size();
        for (size_t i = 0; i < count; ++i) {
            if (invMass[i] == 0.0f) continue;

            velY[i] += gravityY * dt;
            velX[i] *= damping;
            velY[i] *= damping;
            velZ[i] *= damping;

            prevX[i] = posX[i];
            prevY[i] = posY[i];
            prevZ[i] = posZ[i];

            posX[i] += velX[i] * dt;
            posY[i] += velY[i] * dt;
            posZ[i] += velZ[i] * dt;
        }
    }

    /// Fast contiguous bounding box calculation
    void computeAABB(Math::Vec3& outMin, Math::Vec3& outMax) const noexcept {
        if (posX.empty()) {
            outMin = outMax = Math::Vec3::zero();
            return;
        }

        Real minX = std::numeric_limits<Real>::max();
        Real minY = std::numeric_limits<Real>::max();
        Real minZ = std::numeric_limits<Real>::max();
        Real maxX = std::numeric_limits<Real>::lowest();
        Real maxY = std::numeric_limits<Real>::lowest();
        Real maxZ = std::numeric_limits<Real>::lowest();

        const size_t count = posX.size();
        for (size_t i = 0; i < count; ++i) {
            minX = std::min(minX, posX[i]);
            minY = std::min(minY, posY[i]);
            minZ = std::min(minZ, posZ[i]);

            maxX = std::max(maxX, posX[i]);
            maxY = std::max(maxY, posY[i]);
            maxZ = std::max(maxZ, posZ[i]);
        }

        outMin = {minX, minY, minZ};
        outMax = {maxX, maxY, maxZ};
    }
};

} // namespace Luma::CRXSH::Particles

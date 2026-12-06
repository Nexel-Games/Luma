#pragma once

#include <Luma/CRXSH/Math/Constants.hpp>
#include <Luma/CRXSH/Math/Vec3.hpp>
#include <vector>
#include <cmath>
#include <algorithm>

namespace Luma::CRXSH::Particles {

struct Particle {
    Math::Vec3 position{0.0f, 0.0f, 0.0f};
    Math::Vec3 prevPosition{0.0f, 0.0f, 0.0f};
    Math::Vec3 velocity{0.0f, 0.0f, 0.0f};
    Math::Vec3 normal{0.0f, 1.0f, 0.0f};
    Real invMass{1.0f}; // 0 = pinned / infinite mass

    [[nodiscard]] bool isPinned() const noexcept { return invMass <= Math::Epsilon; }
};

struct XPBDDistanceConstraint {
    uint32_t particleA{0};
    uint32_t particleB{0};
    Real restLength{1.0f};
    Real compliance{0.0f}; // alpha: 0 = rigid/incompressible, >0 = elastic
    Real lambda{0.0f};     // Accumulated Lagrange multiplier

    void solve(std::vector<Particle>& particles, Real dt) noexcept {
        Particle& pA = particles[particleA];
        Particle& pB = particles[particleB];

        const Real wA = pA.invMass;
        const Real wB = pB.invMass;
        const Real totalW = wA + wB;
        if (totalW <= Math::Epsilon) return;

        const Math::Vec3 delta = pA.position - pB.position;
        const Real dist = delta.length();
        if (dist <= Math::Epsilon) return;

        const Real C = dist - restLength;
        const Real alphaTilde = compliance / (dt * dt);

        const Real deltaLambda = (-C - alphaTilde * lambda) / (totalW + alphaTilde);
        lambda += deltaLambda;

        const Math::Vec3 dir = delta / dist;
        const Math::Vec3 corr = dir * deltaLambda;

        pA.position += corr * wA;
        pB.position -= corr * wB;
    }
};

struct XPBDBendingConstraint {
    uint32_t particleA{0};
    uint32_t particleB{0};
    uint32_t particleC{0};
    Real restDistance{0.0f}; // Distance between endpoints A and C over hinge B
    Real compliance{0.001f};
    Real lambda{0.0f};

    void solve(std::vector<Particle>& particles, Real dt) noexcept {
        Particle& pA = particles[particleA];
        Particle& pC = particles[particleC];

        const Real wA = pA.invMass;
        const Real wC = pC.invMass;
        const Real totalW = wA + wC;
        if (totalW <= Math::Epsilon) return;

        const Math::Vec3 delta = pA.position - pC.position;
        const Real dist = delta.length();
        if (dist <= Math::Epsilon) return;

        const Real C = dist - restDistance;
        const Real alphaTilde = compliance / (dt * dt);

        const Real deltaLambda = (-C - alphaTilde * lambda) / (totalW + alphaTilde);
        lambda += deltaLambda;

        const Math::Vec3 dir = delta / dist;
        const Math::Vec3 corr = dir * deltaLambda;

        pA.position += corr * wA;
        pC.position -= corr * wC;
    }
};

} // namespace Luma::CRXSH::Particles
